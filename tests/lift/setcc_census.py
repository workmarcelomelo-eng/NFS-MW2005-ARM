#!/usr/bin/env python3
"""Census of flag consumers (setcc, cmovcc, sbb/adc, jcc) in speed.exe against gen/.

Every catalogued basic block is decoded with capstone from the analysis copy,
and each setcc/cmovcc/sbb/adc/jcc address is looked up in the
`/* 0xADDR: mnemonic */` comments of the lifted C. An address with no comment
was dropped by the lifter. The result is written as JSON.

Usage: python3 tests/lift/setcc_census.py <analysis.exe> <catalog.json> <gen-dir> <out.json>
  analysis.exe  ~/mw-work/speed.analysis.exe (written by run_lift.sh step 1)
  catalog.json  ~/mw-work/catalog.json       (run_lift.sh step 3)
  gen-dir       gen/                         (run_lift.sh step 4)
Needs: python3, pefile, capstone.
"""
import collections
import glob
import json
import re
import sys

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32


def load_sections(exe):
    pe = pefile.PE(exe, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    data = open(exe, "rb").read()
    secs = []
    for s in pe.sections:
        va = base + s.VirtualAddress
        size = max(s.Misc_VirtualSize, s.SizeOfRawData)
        secs.append((va, va + size, s.PointerToRawData, s.SizeOfRawData))

    def read(va, n):
        for lo, hi, raw, rawsz in secs:
            if lo <= va < hi:
                off = va - lo
                return data[raw + off: raw + min(off + n, rawsz)]
        return b""
    return read


def family(mnemonic):
    if mnemonic.startswith("set"):
        return "set"
    if mnemonic.startswith("cmov"):
        return "cmov"
    if mnemonic in ("sbb", "adc"):
        return "sbb/adc"
    return "jcc"


def main():
    exe, cat_path, gen, out = sys.argv[1:5]
    read = load_sections(exe)
    cs = Cs(CS_ARCH_X86, CS_MODE_32)
    cat = json.load(open(cat_path))

    bin_sites = {}
    seen = set()
    for f in cat["functions"]:
        for start, end, _succ, _ex in f["blocks"]:
            if start in seen:
                continue
            seen.add(start)
            for ins in cs.disasm(read(start, end - start + 16), start):
                if ins.address >= end:
                    break
                m = ins.mnemonic
                if m.startswith(("set", "cmov", "sbb", "adc")) or (m.startswith("j") and m != "jmp"):
                    bin_sites[ins.address] = m

    comment = re.compile(r"/\* 0x([0-9A-Fa-f]{8}): ([a-z0-9]+)")
    gen_addrs = set()
    for fn in glob.glob(gen + "/recomp_[0-9]*.c"):
        with open(fn, "r", errors="replace") as fh:
            for line in fh:
                if "/* 0x" in line:
                    for a, _m in comment.findall(line):
                        gen_addrs.add(int(a, 16))

    count = collections.Counter(family(m) for m in bin_sites.values())
    missing = {a: m for a, m in bin_sites.items() if a not in gen_addrs}
    lost = collections.Counter(family(m) for m in missing.values())
    print("binary flag consumers (catalogued blocks):", dict(count))
    print("missing from gen C:", dict(lost))
    for a, m in sorted(missing.items())[:20]:
        print(f"  {a:08X} {m}")
    with open(out, "w") as fh:
        json.dump({"counts": dict(count), "missing": {f"{a:08X}": m for a, m in missing.items()}}, fh)
    sys.exit(1 if missing else 0)


if __name__ == "__main__":
    main()
