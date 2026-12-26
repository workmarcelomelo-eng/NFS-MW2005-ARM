"""lift/state_pass.py on small hand-assembled functions: x87 depth and flags at calls and returns."""
import os
import sys
from types import SimpleNamespace as NS

import capstone

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "lift"))
import state_pass as sp  # noqa: E402

MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
MD.detail = True


def program(**functions):
    """{name: {block address: hex bytes}} -> facts by entry address (the lowest block)."""
    sums = {}
    for blocks in functions.values():
        fb = {a: NS(start=a, raw=bytes.fromhex(h)) for a, h in blocks.items()}
        f = NS(address=min(fb), blocks=fb, jump_targets=set())
        sums[f.address] = sp.summarize(f, lambda b: MD.disasm(b.raw, b.start))
    return sp.analyze(sums)


def call(at, target):
    return "e8" + ((target - at - 5) & 0xFFFFFFFF).to_bytes(4, "little").hex()


FLD, FSTP, FADDP, RET = "d900", "d918", "dec1", "c3"     # fld [eax]; fstp [eax]; faddp st(1); ret


def test_balanced_function_is_local():
    f = program(a={0x1000: FLD + FLD + FADDP + FSTP + RET})[0][0x1000]
    assert f.lw and f.delta == 0 and f.below == 0


def test_returned_value_and_its_use():
    facts, _ = program(a={0x1000: FLD + RET}, b={0x2000: call(0x2000, 0x1000) + FSTP + RET})
    assert facts[0x1000].delta == 1
    assert facts[0x2000].lw and facts[0x2000].call_delta == {0x2000: 1} and facts[0x2000].delta == 0


def test_argument_in_st0():
    # a consumes ST0; b pushes it, then calls
    facts, _ = program(a={0x1000: FSTP + RET}, b={0x2000: FLD + call(0x2002, 0x1000) + RET})
    assert facts[0x1000].below == 1 and facts[0x1000].delta == -1
    assert facts[0x2000].below == 0 and facts[0x2000].delta == 0


def test_indirect_call_result_is_inferred_from_the_next_use():
    facts, _ = program(a={0x1000: "ff12" + FSTP + RET}, b={0x2000: "ff12" + FLD + FSTP + RET})   # call [edx]
    assert facts[0x1000].call_delta == {0x1000: 1} and facts[0x1000].delta == 0
    assert facts[0x2000].call_delta == {0x2000: 0} and facts[0x2000].delta == 0


def test_untouched_result_of_an_unknown_call_stays_unknown():
    facts, _ = program(a={0x1000: "ff12" + RET}, b={0x2000: call(0x2000, 0x1000) + FSTP + RET})
    assert facts[0x1000].lw and facts[0x1000].delta is None
    assert facts[0x2000].call_delta == {0x2000: 1}


def test_different_depths_at_a_join_are_not_proved():
    # je over a push
    f = program(a={0x1000: "7402", 0x1002: FLD, 0x1004: RET})[0][0x1000]
    assert not f.lw and "two depths" in f.why


def test_values_across_an_unknown_call_are_not_proved():
    f = program(a={0x1000: FLD + "ff12" + FSTP + RET})[0][0x1000]
    assert not f.lw


def test_result_used_on_one_path_only_is_not_proved():
    f = program(a={0x1000: "ff12" + "7402", 0x1004: FSTP, 0x1006: RET})[0][0x1000]
    assert not f.lw


def test_loop_keeps_its_depth():
    # fld; L: fld; faddp; dec ecx; jne L; fstp; ret
    f = program(a={0x1000: FLD, 0x1002: FLD + FADDP + "49" + "75f9", 0x1009: FSTP + RET})[0][0x1000]
    assert f.lw and f.depth == {0x1000: 0, 0x1002: 1, 0x1009: 1}


def test_recursion_settles():
    f = program(a={0x1000: "7406", 0x1002: call(0x1002, 0x1000) + "90", 0x1008: RET})[0][0x1000]
    assert f.lw


TEST_EAX, JE0, CMP = "85c0", "7400", "39c8"


def test_ordinary_calls_need_no_flags():
    facts, _ = program(a={0x1000: TEST_EAX + RET},
                       b={0x2000: CMP + call(0x2002, 0x1000) + TEST_EAX + JE0, 0x200B: RET})
    assert facts[0x1000].flags_in == 0 and facts[0x1000].flags_out == 0
    assert facts[0x2000].call_flags == {0x2002: 0}


def test_flags_returned_by_a_callee():
    facts, _ = program(a={0x1000: TEST_EAX + RET}, b={0x2000: call(0x2000, 0x1000) + JE0, 0x2007: RET})
    assert facts[0x1000].flags_out & sp.OTHER and facts[0x2000].call_flags[0x2000] & sp.OTHER


def test_flags_passed_to_a_callee_and_through_it():
    # a: je; b calls a with flags; c only moves, so the flags of d reach a through c
    facts, _ = program(a={0x1000: JE0, 0x1002: RET}, c={0x3000: "89c8" + call(0x3002, 0x1000) + RET})
    assert facts[0x1000].flags_in == sp.OTHER and facts[0x3000].flags_in == sp.OTHER


def test_inc_keeps_the_carry():
    # callee: inc eax; ret -- caller reads CF after the call
    facts, _ = program(a={0x1000: "40" + RET}, b={0x2000: call(0x2000, 0x1000) + "7200", 0x2007: RET})
    assert facts[0x1000].flags_out == sp.CF and facts[0x1000].flags_in == sp.CF


def test_shift_by_cl_may_keep_the_flags():
    facts, _ = program(a={0x1000: "d3e0" + JE0, 0x1004: RET})
    assert facts[0x1000].flags_in == sp.OTHER


def test_flags_after_an_indirect_call_bind_every_function():
    facts, ind = program(a={0x1000: "ff12" + JE0, 0x1004: RET}, b={0x2000: TEST_EAX + RET})
    assert ind == sp.OTHER and facts[0x2000].flags_out & sp.OTHER


def test_callee_that_returns_at_two_depths_is_never_guessed():
    # The CRT's exp core: one path returns a value, the other none. Its callers, and theirs, stay on the shared stack.
    facts, _ = program(a={0x1000: TEST_EAX + JE0.replace("00", "02"), 0x1004: FLD, 0x1006: RET},
                       b={0x2000: call(0x2000, 0x1000) + FSTP + RET},
                       c={0x3000: call(0x3000, 0x2000) + FLD + FSTP + RET})
    assert not facts[0x1000].lw and not facts[0x2000].lw and not facts[0x3000].lw


def facts_of(**kw):
    f = sp.Facts()
    for k, v in kw.items():
        setattr(f, k, v)
    return f


def rewritten(line, facts, of=lambda t: None, inlined={}, direct=lambda t: True):
    return sp.rewrite(line, facts, of, inlined, direct)


def test_rewrite_entry_and_labels():
    f = facts_of(lw=True, below=2, flags_in=sp.CF, depth={0x1000: 0, 0x1010: 1})
    assert rewritten("    RECOMP_ENTER(0x00001000u);\nL_00001010:", f) == "    NFS_ENTER(1, 2, 1);\nL_00001010: NFS_DEPTH(1);"
    assert rewritten("    RECOMP_ENTER(0x00001000u);\nL_00001010:", facts_of()) == "    NFS_ENTER(0, 0, 0);\nL_00001010:"


def test_rewrite_call_drops_flags_nobody_reads():
    line = "    RECOMP_CALL(sub_00002000); /* 0x00001000: call 0x2000 */\n    RECOMP_FLAGS_IN();"
    f = facts_of(lw=True, call_delta={0x1000: 1}, call_flags={0x1000: 0})
    assert rewritten(line, f) == "    NFS_CALL(0, 1, sub_00002000); /* 0x00001000: call 0x2000 */"
    f.call_flags = {0x1000: sp.OTHER}
    assert rewritten(line, f, of=lambda t: facts_of(flags_in=sp.CF)) == \
        "    NFS_CALL(1, 1, sub_00002000); /* 0x00001000: call 0x2000 */\n    RECOMP_FLAGS_IN();"


def test_rewrite_inlined_indirect_and_tail_calls():
    f = facts_of(lw=True, call_delta={0x1000: -1})
    assert rewritten("    RECOMP_CALL(sub_00002000); /* 0x00001000: call 0x2000 */", f, inlined={0x2000: "X();"}) == \
        "    X(); /* 0x00001000: call 0x2000 */"
    assert rewritten("    RECOMP_ICALL(MEM32(ecx + 0xE4)); /* 0x00001000: call dword ptr [ecx] */", f) == \
        "    NFS_ICALL(-1, MEM32(ecx + 0xE4)); /* 0x00001000: call dword ptr [ecx] */"
    tail = "    RECOMP_ITAIL(0x00002000u); return; /* 0x00001000: jmp 0x2000 */"
    assert "NFS_TAIL(0, sub_00002000);" in rewritten(tail, f)
    assert rewritten(tail, f, direct=lambda t: False) == tail


def test_rewrite_return_keeps_flags_only_when_read():
    line = "    RECOMP_FLAGS_OUT(); esp += 4; RECOMP_RETURN(); /* 0x00001000: ret */"
    assert rewritten(line, facts_of()) == "    esp += 4; RECOMP_RETURN(); /* 0x00001000: ret */"
    assert rewritten(line, facts_of(flags_out=sp.CF)) == line


CMP_BLOCK = """void sub_00001000(void) {
    /* cmp ebx, 0x20u */ /* 0x00001000: cmp ebx, 0x20 */
    _flag_a = (uint32_t)(ebx); _flag_b = (uint32_t)(0x20u);
    if (CMP_L(_flag_a, _flag_b)) goto L_00002000; /* 0x00001003: jl 0x2000 */
}"""


def test_scale_constant_changes_only_the_named_compare():
    out = sp.scale_constants(CMP_BLOCK, {0x1000: "0x20 nfs_x"})
    assert out.startswith("extern uint32_t nfs_x;\nvoid sub_00001000")
    assert "_flag_b = (uint32_t)((0x20u * nfs_x >> 4));" in out
    assert sp.scale_constants(CMP_BLOCK, {}) == CMP_BLOCK


def test_scale_constant_refuses_code_it_does_not_recognise():
    for bad in ({0x1000: "0x17 nfs_x"}, {0x1003: "0x20 nfs_x"}):
        try:
            sp.scale_constants(CMP_BLOCK, bad)
        except ValueError:
            continue
        raise AssertionError("accepted")


def test_insert_calls_adds_one_line_and_nothing_else():
    code = "void sub_00001000(void) {\nL_00001000: NFS_DEPTH(0);\n    eax = MEM32(esi); /* 0x00001000: mov eax, dword ptr [esi] */\n}"
    out = sp.insert_calls(code, {0x1000: "nfs_ahead_x(esi, MEM32(esp + 0x10))"})
    lines = out.split("\n")
    assert lines[2] == "    nfs_ahead_x(esi, MEM32(esp + 0x10));"
    assert "\n".join(lines[:2] + lines[3:]) == code
    assert sp.insert_calls(code, {}) == code


def test_insert_calls_refuses_what_it_does_not_recognise():
    code = "    eax = 1; /* 0x00001000: mov eax, 1 */\n    _flag_k = FK_ADD; /* 0x00001005: add eax, 1 */"
    for bad in ({0x1001: "nfs_ahead_x(esi)"}, {0x1005: "nfs_ahead_x(esi)"}, {0x1000: "eax = 2"}, {0x1000: "nfs_ahead_x(eax = 2)"}):
        try:
            sp.insert_calls(code, bad)
        except ValueError:
            continue
        raise AssertionError("accepted")


def direct(text):
    return sp.direct_addresses(text)


def test_direct_addresses_of_the_stack_and_of_pointers():
    assert direct("eax = MEM32(esp + 0x1CC);") == "eax = NFS_M32(NFS_SP(0x1CC));"
    assert direct("MEM8(esp) = 0;") == "NFS_M8(NFS_SP(0)) = 0;"
    assert direct("eax = MEM32(ebp + (-0x4)) + MEM16(ecx + 8);") == "eax = NFS_M32(NFS_AT(ebp, -0x4)) + NFS_M16(NFS_AT(ecx, 8));"
    assert direct("*(float*)ADDR(esi + ebx * 4 + 0x10) = _v;") == "*(float*)NFS_AT(esi + ebx * 4, 0x10) = _v;"
    assert direct("eax = MEM32(esp + ecx * 4 + 0x10);") == "eax = NFS_M32(NFS_AT(esp + ecx * 4, 0x10));"
    assert direct("eax = MEM32(eax);") == "eax = NFS_M32(NFS_AT(eax, 0));"


def test_direct_addresses_leaves_what_may_wrap():
    """A table's address with an index that can be negative wraps at 4 GB: 32-bit arithmetic, as before."""
    for s in ("MEM32(eax * 4 + 0x90CDB8)", "MEM32(eax + 0x90CDB8)", "MEM32(0x90CDB8)", "MEM32(eax * 4 + 8)", "MEM32(eax + 0x10000)",
              "MEM32(FS_BASE + (0))", "ADDR(eax - _b + 4)", "rdm32(esi + 0x4)"):
        assert direct(s) == s


def test_direct_addresses_stack_pointer_writes():
    assert direct("esp = esp - 0x1BCu; /* sub esp, 0x1bc */") == "NFS_SP_MOVE(-0x1BCu); /* sub esp, 0x1bc */"
    assert direct("esp += 4; RECOMP_RETURN();") == "NFS_SP_MOVE(4); RECOMP_RETURN();"
    assert direct("esp = esp + 8; x") == "NFS_SP_MOVE(8); x"
    assert direct("esp = ebp; ebp = POP32_VAL(esp);") == "NFS_SP_SET(ebp); ebp = POP32_VAL(esp);"
    assert direct("esp = esp + 0xFFFFFD30u;") == "NFS_SP_SET(esp + 0xFFFFFD30u);"
    assert direct("esp = MEM32(ebp + (-0x18));") == "NFS_SP_SET(NFS_M32(NFS_AT(ebp, -0x18)));"
    assert direct("esp -= 0xFFFFF9C1u;") == "NFS_SP_SET(esp - 0xFFFFF9C1u);"
    assert direct("MEM32(esp + 4) = esp;") == "NFS_M32(NFS_SP(4)) = esp;"


EAX, ECX, EDX, EBX, ESP, ESI, EDI, EBP = (1 << i for i in range(8))


def dirty(body):
    """The register masks the pass writes for `body`, in order of appearance."""
    out = sp.dirty_registers("    NFS_ENTER(0, 0, 0);\n" + body)
    return [int(a or b or c, 0) for a, b, c in sp.re.findall(
        r"NFS_I?CALL\(\d+, (?:-?\d+, )?(0x\w+)|NFS_TAIL\(\d+, (0x\w+)|NFS_(?:RETURN|BACKEDGE)\((0x\w+)", out)]


def test_dirty_only_what_was_written_since_the_last_exchange():
    assert dirty("eax = ebx;\nRECOMP_RETURN();") == [EAX | ESP]
    assert dirty("ecx = esi;\nNFS_CALL(0, 0, sub_1);\nRECOMP_RETURN();") == [ECX | ESP, ESP]
    assert dirty("edi = 1;\nNFS_ICALL(0, NFS_M32(NFS_AT(eax, 4)));\nebp = eax;\nNFS_TAIL(0, sub_1); RECOMP_RETURN();") == [
        EDI | ESP, EBP | ESP, EBP | ESP]


def test_dirty_follows_every_path():
    loop = "goto L_00000002;\nL_00000001:\nebx = 1;\nL_00000002:\nRECOMP_BACKEDGE();\nif (x) goto L_00000001;\nRECOMP_RETURN();"
    assert dirty(loop) == [EBX | ESP, EBX | ESP]
    assert dirty("esi = 1;\nif (x) goto L_00000001;\nNFS_CALL(0, 0, sub_1);\nL_00000001:\nRECOMP_RETURN();") == [ESI | ESP, ESI | ESP]
    assert dirty("edx = 1;\nRECOMP_RETURN();\nL_00000001:\nRECOMP_RETURN();") == [EDX | ESP, ESP]
    assert dirty("if (x) { ecx = 1; NFS_SP_MOVE(4); RECOMP_RETURN(); }\nRECOMP_RETURN();") == [ECX | ESP, ECX | ESP]


def test_dirty_sees_every_way_to_write():
    for text, regs in (("SET_LO8(edx, 1);", EDX), ("ecx--;", ECX), ("edi += (_df * 4);", EDI), ("ebx ^= 1;", EBX), ("ebx >>= 1;", EBX),
                       ("NFS_FTOL();", EAX | EDX), ("POP32(esp, esi);", ESI), ("POPAD();", 255), ("unknown_thing(3);", 255),
                       ("RECOMP_HOOK(0x1u);", 255), ("if (eax == 1) { x = 1; }", 0), ("NFS_M32(NFS_AT(ecx, 4)) = edx; /* mov ecx = 1 */", 0),
                       ("if (ecx <= 1 && edx >= 2 && esi != 3) x = 1;", 0)):
        assert dirty(text + "\nRECOMP_RETURN();") == [regs | ESP], text
