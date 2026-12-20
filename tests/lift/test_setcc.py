"""setcc lifting: every condition code writes a 0/1 byte to its destination.

Each of the 16 setcc condition codes is lifted with the real lift32.Lifter,
once after a compare and once after a test, to a register (`setcc bl`) and to
memory (`setcc byte ptr [eax]`). The C must contain a value expression of the
form `(...) ? 1 : 0`, a store to the destination, and no RECOMP_UNIMPL.

Run: python3 tests/lift/test_setcc.py [path-to-pcrecomp]
     (default: third_party/pcrecomp in this repository)
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PCRECOMP = (sys.argv[1] if len(sys.argv) > 1 else
            os.environ.get("PCRECOMP", os.path.join(HERE, "..", "..", "third_party", "pcrecomp")))
sys.path.insert(0, os.path.join(PCRECOMP, "tools", "lift"))

import capstone  # noqa: E402

from lift32 import Lifter  # noqa: E402

CONDITIONS = ["o", "no", "b", "ae", "e", "ne", "be", "a",
              "s", "ns", "p", "np", "l", "ge", "le", "g"]

# Flag setters: cmp eax, ecx and test eax, ecx.
SETTERS = {"cmp": bytes.fromhex("39c8"), "test": bytes.fromhex("85c8")}

# setcc <cc> with a register destination (bl) and a memory destination ([eax]).
FORMS = {"reg": lambda i: bytes.fromhex(f"0f9{i:x}c3"),
         "mem": lambda i: bytes.fromhex(f"0f9{i:x}00")}


def lift_after(setter_bytes, insn_bytes):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    lifter = Lifter()
    out = []
    addr = 0x00401000
    for raw in (setter_bytes, insn_bytes):
        insn = next(iter(md.disasm(raw, addr)))
        out.append((insn, " ".join(lifter.lift_instruction(insn))))
        addr += len(raw)
    return out[-1]


def main():
    failures = []
    count = 0
    for setter, setter_bytes in SETTERS.items():
        for i, cc in enumerate(CONDITIONS):
            for form, make in FORMS.items():
                enc = make(i)
                insn, c = lift_after(setter_bytes, enc)
                count += 1
                want = f"set{cc}"
                if insn.mnemonic != want:
                    failures.append(f"{setter}+{enc.hex()}: capstone says {insn.mnemonic!r}, not {want!r}")
                    continue
                if "RECOMP_UNIMPL" in c or "RECOMP_TODO" in c:
                    failures.append(f"{setter}+{want} {form}: not lifted: {c}")
                    continue
                if "? 1 : 0" not in c:
                    failures.append(f"{setter}+{want} {form}: no 0/1 value: {c}")
                    continue
                if form == "reg" and "SET_LO8(ebx, " not in c:
                    failures.append(f"{setter}+{want} reg: no write to bl: {c}")
                if form == "mem" and "MEM8(eax) = " not in c:
                    failures.append(f"{setter}+{want} mem: no store to [eax]: {c}")

    for line in failures:
        print("FAIL", line)
    if failures:
        sys.exit(1)
    print(f"setcc forms: ok ({count} encodings: {len(CONDITIONS)} conditions x 2 setters x 2 destinations)")


if __name__ == "__main__":
    main()
