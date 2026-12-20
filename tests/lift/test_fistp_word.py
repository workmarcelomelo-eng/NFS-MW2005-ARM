"""fistp/fist word must store 0x8000 when the value does not fit, so they go through fp_to_int16.

speed.exe 0x4E179C: `fistp word ptr [esp+0x18]`, then `cmp cx, 0x8000` picks the clamped sample. The lifter used a
plain (int16_t) cast, which wraps: loud engine samples became clicks.

Run: python3 tests/lift/test_fistp_word.py [path-to-pcrecomp]
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PCRECOMP = (sys.argv[1] if len(sys.argv) > 1 else
            os.environ.get("PCRECOMP", os.path.join(HERE, "..", "..", "third_party", "pcrecomp")))
sys.path.insert(0, os.path.join(PCRECOMP, "tools", "lift"))

import capstone  # noqa: E402

from lift32 import Lifter  # noqa: E402


def lift(raw):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    return " ".join(Lifter().lift_instruction(next(iter(md.disasm(raw, 0x004E179C)))))


def main():
    failures = []
    for name, raw in (("fistp word", "df5c2418"), ("fist word", "df542418")):
        c = lift(bytes.fromhex(raw))
        if "fp_to_int16(" not in c or "MEM16(" not in c:
            failures.append(f"{name} must use fp_to_int16, got: {c}")
    c = lift(bytes.fromhex("db5c2418"))
    if "fp_to_int16(" in c or "MEM32(" not in c:
        failures.append(f"fistp dword must stay 32-bit, got: {c}")
    for line in failures:
        print("FAIL", line)
    if failures:
        sys.exit(1)
    print("fistp word: ok (fp_to_int16)")


if __name__ == "__main__":
    main()
