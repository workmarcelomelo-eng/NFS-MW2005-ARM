"""fcom/fucom/fcompp/fucompp leave EFLAGS alone; only the fcomi family sets them.

speed.exe 0x81CE1A: `cmp ebx, -1; fucompp; jne ...`. The jne reads the flags of
the cmp, but the lifter used to replace the flag state with the FPU compare, so
"all channels" (-1) was treated as one channel (-1) and wrote voice obj+0x118.

Run: python3 tests/lift/test_fcom_eflags.py [path-to-pcrecomp]
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PCRECOMP = (sys.argv[1] if len(sys.argv) > 1 else
            os.environ.get("PCRECOMP", os.path.join(HERE, "..", "..", "third_party", "pcrecomp")))
sys.path.insert(0, os.path.join(PCRECOMP, "tools", "lift"))

import capstone  # noqa: E402

from lift32 import Lifter  # noqa: E402

CMP_EBX_M1 = bytes.fromhex("83fbff")      # cmp ebx, -1
JNE = bytes.fromhex("0f95c3")             # setne bl (same condition as jne)
FCOMPP = bytes.fromhex("dED9")            # fcompp
FUCOMPP = bytes.fromhex("daE9")           # fucompp
FCOM_M32 = bytes.fromhex("d815" "68098900")  # fcom dword ptr [0x890968]


def lift_seq(seq):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    lifter = Lifter()
    addr = 0x00401000
    out = ""
    for raw in seq:
        insn = next(iter(md.disasm(raw, addr)))
        out = " ".join(lifter.lift_instruction(insn))
        addr += len(raw)
    return out


def main():
    failures = []
    for name, fp in (("fcompp", FCOMPP), ("fucompp", FUCOMPP), ("fcom m32", FCOM_M32)):
        c = lift_seq([CMP_EBX_M1, fp, JNE])
        if "_fpu_cmp" in c.split("goto")[0].split("if")[-1] or "CMP_NE" not in c:
            failures.append(f"cmp+{name}+setne must use the cmp flags, got: {c}")
    for line in failures:
        print("FAIL", line)
    if failures:
        sys.exit(1)
    print("fcom eflags: ok (fcompp, fucompp, fcom keep the cmp flags)")


if __name__ == "__main__":
    main()
