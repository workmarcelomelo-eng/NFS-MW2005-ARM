"""What each lifted function really needs of the x87 stack and of the flags at its edges.

The lifter keeps the x87 stack and the arithmetic flags in memory shared by all functions. Most functions need
neither across a call. This pass proves it per function, from the x86 instructions, so that run_lift.py can emit
calls and returns that move only what is needed:

* x87 depth. Compiler output has one stack depth at every instruction. When that holds, the function keeps its
  stack in locals (NFS_ENTER with lw = 1) and touches the shared stack only for values that cross a call or a
  return. A function where it cannot be proved stays on the shared stack (`Facts.lw` False).
* flags. The callee reads the caller's flags, or the caller reads the callee's, only in a few hand-written CRT
  routines. Liveness over all functions finds which.

Input: disasm32.Function-like objects (run_lift.rebuild). Nothing here depends on the game.
"""
import re

CF, OTHER = 1, 2          # flag groups: the carry, and SF ZF OF PF AF
MAX_DEPTH = 8

_ST = re.compile(r"st\((\d)\)")
_TARGET = re.compile(r"0x[0-9a-f]+")
_PUSH0 = {"fldz", "fld1", "fldpi", "fldl2e", "fldl2t", "fldln2", "fldlg2", "fild", "fdecstp"}
_UNARY = {"fsqrt", "fabs", "fchs", "fsin", "fcos", "frndint", "fxam", "ftst", "f2xm1"}
_NONE = {"fnstsw", "fstsw", "fnstcw", "fstcw", "fldcw", "fnclex", "fclex", "fninit", "finit", "fwait", "wait",
         "ffree", "ffreep", "fnsave", "fsave", "frstor", "fnstenv", "fstenv", "fldenv", "fxsave", "fxrstor"}
_BINARY = ("fadd", "fsub", "fsubr", "fmul", "fdiv", "fdivr", "fiadd", "fisub", "fisubr", "fimul", "fidiv", "fidivr")


def x87_effect(mnemonic, op_str):
    """(depth change, entries that must exist) of one x87 instruction as lift32 emits it; None: not x87."""
    m = mnemonic
    if m in _NONE:
        return (0, 0)
    if m[0] != "f" or m in ("femms",):
        return None
    st = [int(i) for i in _ST.findall(op_str)]
    if "st" in op_str and not st:
        st = [0]
    top = max(st) + 1 if st else 1
    if m in _PUSH0:
        return (1, 0)
    if m == "fld":
        return (1, top if st else 0)
    if m in ("fst", "fist"):
        return (0, top)
    if m in ("fstp", "fistp", "fisttp"):
        return (-1, top)
    if m in _UNARY:
        return (0, 1)
    if m == "fincstp":
        return (-1, 1)
    if m == "fxch":
        return (0, max(top, 2) if not st else top)
    if m in ("fcompp", "fucompp"):
        return (-2, 2)
    if m in ("fcom", "fucom", "ficom", "fcomi", "fucomi"):
        return (0, top if op_str else 2)
    if m in ("fcomp", "fucomp", "ficomp", "fcomip", "fucomip"):
        return (-1, top if op_str else 2)
    if m in ("fyl2x", "fyl2xp1", "fpatan"):
        return (-1, 2)
    if m in ("fprem", "fprem1", "fscale"):
        return (0, 2)
    if m in ("fptan", "fsincos"):
        return (1, 1)
    if m in _BINARY:
        return (0, top)
    if m.endswith("p") and m[:-1] in _BINARY:
        return (-1, max(top, 2))
    raise ValueError(f"x87 instruction without a known stack effect: {m} {op_str}")


def flag_effect(insn):
    """(groups read, groups certainly written) by a capstone instruction with details."""
    from capstone import x86_const as X
    m = insn.mnemonic
    if m in ("pushfd", "pushf", "lahf") or m.startswith("loop"):
        return (CF | OTHER, 0)
    if m in ("popfd", "popf"):
        return (0, CF | OTHER)
    if m == "sahf":
        return (0, CF | OTHER)
    if m in ("clc", "stc"):
        return (OTHER, CF)
    if m == "cmc":
        return (CF | OTHER, CF)
    if m[0] == "f" and m != "femms":
        return (0, 0)
    e = insn.eflags

    def any_of(*names):
        return any(e & getattr(X, "X86_EFLAGS_" + n, 0) for n in names)
    read = (CF if any_of("TEST_CF") else 0) | (
        OTHER if any_of("TEST_ZF", "TEST_SF", "TEST_OF", "TEST_PF", "TEST_AF") else 0)

    def written(f):
        return any_of("MODIFY_" + f, "RESET_" + f, "SET_" + f, "UNDEFINED_" + f)
    write = (CF if written("CF") else 0) | (OTHER if written("ZF") and written("SF") else 0)
    # A count of zero leaves the flags alone: shifts by CL, string compares under rep.
    if m.startswith("rep") or (m in ("shl", "sal", "shr", "sar", "rol", "ror", "rcl", "rcr", "shld", "shrd")
                               and insn.op_str.endswith(", cl")):
        write = 0
    return (read, write)


def summarize(func, insns_of):
    """Events per block in the order the C falls through them. `insns_of(block)` yields capstone instructions.

    Events: ("x", delta, need) ("f", read, write) ("c", address, target or None) ("j", block)
            ("t", address, target or None) a jump out of the function   ("r",) return   ("e",) end of control flow
    """
    labels = sorted(func.blocks)
    arms = sorted(set(func.jump_targets) & set(labels))
    out = {}
    for n, start in enumerate(labels):
        ev = []
        for i in insns_of(func.blocks[start]):
            m = i.mnemonic
            fx = x87_effect(m, i.op_str)
            if fx is not None:
                if fx != (0, 0):
                    ev.append(("x",) + fx)
                continue
            r, w = flag_effect(i)
            if r or w:
                ev.append(("f", r, w))
            direct = int(i.op_str, 16) if _TARGET.fullmatch(i.op_str) else None
            if m == "call":
                ev.append(("c", i.address, direct))
            elif m in ("ret", "retf", "retn", "iretd"):
                ev.append(("r",))
                break
            elif m == "int3":
                ev.append(("e",))
                break
            elif m == "jmp":
                if direct is not None and direct in func.blocks:
                    ev.append(("j", direct))
                elif direct is not None:
                    ev.append(("t", i.address, direct))
                else:
                    ev += [("j", a) for a in arms]
                    ev.append(("t", i.address, None))
                ev.append(("e",))
                break
            elif m[0] == "j" or m.startswith("loop"):
                if direct in func.blocks:
                    ev.append(("j", direct))
                elif direct is not None:
                    ev.append(("t", i.address, direct))
        else:
            ev.append(("j", labels[n + 1]) if n + 1 < len(labels) else ("e",))
        out[start] = ev
    return {"entry": func.address if func.address in out else (labels[0] if labels else None), "blocks": out}


class Facts:
    """Result for one function."""
    __slots__ = ("lw", "why", "delta", "below", "depth", "call_delta", "varies", "flags_in", "flags_out", "call_flags", "x87")

    def __init__(self):
        self.lw = False          # the x87 stack may live in locals
        self.why = ""            # why not
        self.delta = None        # depth change it leaves (None: unknown)
        self.below = 0           # caller entries it reads or changes
        self.depth = {}          # block -> depth at its start
        self.call_delta = {}     # call address -> depth change of that call
        self.varies = False      # its depth change depends on the path (or on such a callee): no caller may guess it
        self.flags_in = 0        # groups it reads from its caller
        self.flags_out = 0       # groups some caller reads from it
        self.call_flags = {}     # call address -> groups read after the call
        self.x87 = False


class _Unproved(Exception):
    varies = False


class _Varies(_Unproved):
    varies = True


VARIES = object()                # what known() answers for a function with Facts.varies


def _first_use(summary, block, index, known):
    """After a call that leaves the stack empty: does the code consume a returned value? 1 or 0; both: unproved."""
    seen, work, answers = set(), [(block, index, 0)], set()
    while work:
        b, i, r = work.pop()
        if (b, i, r) in seen:
            continue
        seen.add((b, i, r))
        ev = summary["blocks"][b]
        while i < len(ev):
            e = ev[i]
            if e[0] == "x":
                if e[2] > r:
                    answers.add(1)
                    break
                r += e[1]
            elif e[0] in "ct":
                k = known(e[2])
                if k is VARIES:
                    raise _Varies("a callee returns with different depths")
                if k and k[1] > r:
                    answers.add(1)
                    break
                if e[0] == "c":
                    if not k or k[0] is None:
                        answers.add(0)
                        break
                    r += k[0]
                    if r > MAX_DEPTH:
                        raise _Unproved("depth while looking for a returned value")
            elif e[0] == "j":
                work.append((e[1], 0, r))
            elif e[0] == "r":
                answers.add(0)
                break
            elif e[0] == "e":
                break
            i += 1
    if answers == {0, 1}:
        raise _Unproved("a returned value is consumed on some paths only")
    return 1 if answers == {1} else 0


def x87_function(summary, known):
    """Facts (x87 part) of one function. known(target) -> (delta or None, below), None for an unknown callee, VARIES."""
    f = Facts()
    f.x87 = any(e[0] == "x" for ev in summary["blocks"].values() for e in ev)
    rets, passthrough = set(), False
    try:
        if summary["entry"] is None:
            raise _Unproved("no body")
        # state: (depth, the last unknown call may have left a value that nobody touched)
        work, state = [(summary["entry"], 0, False)], {}
        while work:
            b, d, loose = work.pop()
            if b in state:
                if state[b][0] != d:
                    raise _Varies(f"two depths at {b:08X}")
                if state[b][1] or not loose:
                    continue
            state[b] = (d, loose)
            f.depth[b] = d
            for i, e in enumerate(summary["blocks"][b]):
                if e[0] == "x":
                    f.below = max(f.below, e[2] - d)
                    d += e[1]
                    loose = False
                elif e[0] in "ct" and known(e[2]) is VARIES:
                    raise _Varies(f"the callee at {e[1]:08X} returns with different depths")
                elif e[0] == "c":
                    k = known(e[2])
                    if k:
                        f.below = max(f.below, k[1] - d)
                    if k and k[0] is not None:
                        c = k[0]
                        loose = loose and k[1] == 0 and c == 0
                    else:
                        if d != 0:
                            raise _Unproved(f"call to an unknown function with values on the stack at {e[1]:08X}")
                        c = _first_use(summary, b, i + 1, known)
                        loose = c == 0
                    if f.call_delta.setdefault(e[1], c) != c:
                        raise _Unproved("two results for one call")
                    d += c
                elif e[0] == "j":
                    work.append((e[1], d, loose))
                elif e[0] == "t":
                    k = known(e[2])
                    if k:
                        f.below = max(f.below, k[1] - d)
                    if k and k[0] is not None:
                        rets.add(d + k[0])
                    else:
                        if d != 0:
                            raise _Unproved("jump to an unknown function with values on the stack")
                        passthrough = True
                    passthrough = passthrough or loose
                elif e[0] == "r":
                    rets.add(d)
                    passthrough = passthrough or loose
                    break
                elif e[0] == "e":
                    break
                if not -MAX_DEPTH <= d <= MAX_DEPTH:
                    raise _Unproved("stack depth out of range")
        if f.below > MAX_DEPTH:
            raise _Unproved("reads too deep into the caller's stack")
        if passthrough and f.below:
            raise _Unproved("unknown result over the caller's entries")
        if len(rets) > 1:
            raise _Varies("returns with different depths")
        f.lw = True
        f.delta = None if passthrough else (rets.pop() if rets else 0)
    except _Unproved as why:
        f.lw, f.why, f.delta, f.varies = False, str(why), None, why.varies
        f.depth, f.call_delta = {}, {}
    return f


def _flags_function(summary, flags_in, out_live):
    """(groups read from the caller, {call address: groups read after it}) given what callers read from it."""
    blocks = summary["blocks"]
    live_in = {b: 0 for b in blocks}
    preds = {b: [] for b in blocks}
    for b, ev in blocks.items():
        for e in ev:
            if e[0] == "j":
                preds[e[1]].append(b)
    calls = {}
    work, queued = list(blocks), set(blocks)
    while work:
        b = work.pop()
        queued.discard(b)
        live = 0
        for e in reversed(blocks[b]):
            if e[0] == "f":
                live = (live & ~e[2]) | e[1]
            elif e[0] == "j":
                live |= live_in[e[1]]
            elif e[0] == "r":
                live = out_live
            elif e[0] == "e":
                live = 0
            elif e[0] == "t":
                live |= out_live | flags_in(e[2])
            elif e[0] == "c":
                calls[e[1]] = calls.get(e[1], 0) | live
                live = flags_in(e[2])
        if live & ~live_in[b]:
            live_in[b] |= live
            for p in preds[b]:
                if p not in queued:
                    queued.add(p)
                    work.append(p)
    return (live_in.get(summary["entry"], 0), calls)


def analyze(summaries, natives=None, locked=()):
    """Facts for every function. natives: {va: (delta, below)} hand-written bodies (they use no caller flags);
    locked: functions that must keep the shared stack (a host hook looks at it)."""
    natives = natives or {}
    order = list(summaries)
    callers, calls = {}, {}
    for a, s in summaries.items():
        outs = {e[2] for ev in s["blocks"].values() for e in ev if e[0] in "ct" and e[2] is not None}
        calls[a] = outs
        for t in outs:
            callers.setdefault(t, set()).add(a)

    # x87: from the leaves up, again whenever a callee becomes known.
    facts = {}

    def known(t):
        if t in natives:
            return natives[t]
        f = facts.get(t)
        return None if not f else VARIES if f.varies else (f.delta, f.below)
    work, queued, rounds = [], set(order), {}
    seen = set()
    for root in order:                                # post-order: callees first
        stack = [(root, iter(calls[root]))] if root not in seen else []
        seen.add(root)
        while stack:
            a, it = stack[-1]
            t = next(it, None)
            if t is None:
                work.append(a)
                stack.pop()
            elif t in summaries and t not in seen:
                seen.add(t)
                stack.append((t, iter(calls[t])))
    work.reverse()
    while work:
        a = work.pop()
        queued.discard(a)
        old = facts.get(a)
        new = x87_function(summaries[a], known)
        rounds[a] = rounds.get(a, 0) + 1
        if rounds[a] > 12:                            # callees that never settle: leave it on the shared stack
            new = Facts()
            new.why, new.x87 = "no stable answer", old.x87
        facts[a] = new
        if old is None or (old.delta, old.below, old.varies) != (new.delta, new.below, new.varies):
            if rounds[a] <= 12:
                for c in callers.get(a, ()):
                    if c in facts and c not in queued:
                        queued.add(c)
                        work.append(c)
    for a in locked:
        if a in facts:
            facts[a].lw, facts[a].why = False, "host hook"

    # flags: a fixed point over the whole program.
    def flags_in(t):
        return facts[t].flags_in if t in facts and t not in natives else 0
    any_indirect = 0                                  # groups read after some indirect call: any function may owe them
    work, queued = list(order), set(order)
    while work:
        a = work.pop()
        queued.discard(a)
        f = facts[a]
        fin, after = _flags_function(summaries[a], flags_in, f.flags_out | any_indirect)
        f.call_flags = after
        wake = set()
        if fin != f.flags_in:
            f.flags_in = fin
            wake |= callers.get(a, set())
        for ev in summaries[a]["blocks"].values():
            for e in ev:
                if e[0] == "c":
                    need = after.get(e[1], 0)
                elif e[0] == "t":
                    need = f.flags_out
                else:
                    continue
                if e[2] is None or e[2] not in facts:
                    if e[0] == "c" and need & ~any_indirect:
                        any_indirect |= need
                        wake |= set(order)
                elif need & ~facts[e[2]].flags_out:
                    facts[e[2]].flags_out |= need
                    wake.add(e[2])
        for w in wake:
            if w in facts and w not in queued:
                queued.add(w)
                work.append(w)
    for f in facts.values():
        f.flags_out |= any_indirect
    return facts, any_indirect


_ADDR = re.compile(r"/\* 0x([0-9A-F]{8}): ")
_LABEL = re.compile(r"^L_([0-9A-F]{8}):$")
_CALL = re.compile(r"RECOMP_CALL\((sub_([0-9A-F]{8}))\);")
_ICALL = re.compile(r"RECOMP_ICALL\((.*?)\);(?= (?:/\*|$))")
_TAIL = re.compile(r"RECOMP_ITAIL\(0x([0-9A-F]{8})u\);")


def rewrite(code, facts, of, inlined, direct):
    """The lifter's C of one function with calls, returns and labels carrying `facts`.

    of(target) -> Facts of a callee (None: hand-written or unknown); inlined: {va: statement} replacing a call;
    direct(target): a jump out of the function may go straight to sub_<target>.
    """
    out, dead_flags = [], False
    for line in code.split("\n"):
        s = line.strip()
        if dead_flags and s == "RECOMP_FLAGS_IN();":
            continue
        dead_flags = False
        label = _LABEL.match(line)
        if label:
            depth = facts.depth.get(int(label[1], 16))
            out.append(line + (f" NFS_DEPTH({depth});" if facts.lw and depth is not None else ""))
            continue
        if s.startswith("RECOMP_ENTER("):
            out.append(f"    NFS_ENTER({int(facts.lw)}, {facts.below if facts.lw else 0}, {int(bool(facts.flags_in))});")
            continue
        at = _ADDR.search(line)
        at = int(at[1], 16) if at else None
        if "RECOMP_CALL(" in line or "RECOMP_ICALL(" in line:
            d = facts.call_delta.get(at, 0)
            dead_flags = not facts.call_flags.get(at, 0)
            c = _CALL.search(line)
            if c:
                target = int(c[2], 16)
                f = of(target)
                text = inlined.get(target) or f"NFS_CALL({int(bool(f and f.flags_in))}, {d}, {c[1]});"
                line = line[:c.start()] + text + line[c.end():]
            else:
                line = _ICALL.sub(lambda m: f"NFS_ICALL({d}, {m[1]});", line)
        elif "RECOMP_ITAIL(" in line:
            t = _TAIL.search(line)
            if t and direct(int(t[1], 16)):
                f = of(int(t[1], 16))
                flags = int(bool(facts.flags_out or (f and f.flags_in)))
                line = line[:t.start()] + f"NFS_TAIL({flags}, sub_{t[1]});" + line[t.end():]
        elif not facts.flags_out and "RECOMP_FLAGS_OUT(); esp += " in line:
            line = line.replace("RECOMP_FLAGS_OUT(); ", "", 1)
        out.append(line)
    return "\n".join(out)


_NUM = r"(?:0x[0-9A-F]+|\d+)u?"
_REG = r"(?:eax|ecx|edx|ebx|esp|ebp|esi|edi)"
_ACCESS = re.compile(rf"\b(?:MEM(8|16|32|64)|ADDR)\(({_REG}(?: \+ {_REG}(?: \* \d)?)*)(?: \+ ({_NUM})| \+ \((-{_NUM})\))?\)")
_SP_MOVE = re.compile(rf"\besp (?:= esp ([+-])|([+-])=) ({_NUM});")
_SP_SET = re.compile(r"\besp = ([^;]*);")
_SP_OP = re.compile(r"\besp ([+-])= ([^;]*);")
NEAR = 0x10000


def direct_addresses(code):
    """Guest accesses as host base + register + displacement, which ARM64 does in the access itself, and esp kept as a
    host address (arm64_guest.h, NFS_HOST_SP). The lifter adds in 32 bits first: one more instruction per access, a sixth
    of the game thread's code. The two differ only when register + displacement crosses 0 or 4 GB. With a displacement
    under 64 KB the register is then within 64 KB of either end, where the game has no memory and both fault; larger ones
    (a table and an index that may be negative) stay in 32 bits."""
    def access(m):
        d = (m[3] or m[4] or "0").rstrip("u")
        if abs(int(d, 0)) >= NEAR:
            return m[0]
        at = f"NFS_SP({d})" if m[2] == "esp" else f"NFS_AT({m[2]}, {d})"
        return f"NFS_M{m[1]}({at})" if m[1] else at

    def move(m):
        if int(m[3].rstrip("u"), 0) >= NEAR:
            return f"esp = esp {m[1] or m[2]} {m[3]};"
        return f"NFS_SP_MOVE({'-' if '-' in (m[1], m[2]) else ''}{m[3]});"
    code = _SP_MOVE.sub(move, code)
    code = _SP_OP.sub(r"NFS_SP_SET(esp \1 \2);", code)
    code = _SP_SET.sub(r"NFS_SP_SET(\1);", code)
    return _ACCESS.sub(access, code)


REGS = ("eax", "ecx", "edx", "ebx", "esp", "esi", "edi", "ebp")      # bit numbers of the masks (g_cpu's order)
_ALL, _ESP = 0xFF, 1 << 4
_R = "|".join(r for r in REGS if r != "esp")
_COMMENT = re.compile(r"/\*.*?\*/")
_WRITE = re.compile(rf"\b({_R})\s*(?:\+\+|--|(?:<<|>>|[-+*/%&|^])?=(?!=))|(?:\+\+|--)\s*({_R})\b"
                    rf"|\b(?:SET_\w+\(|POP32\(esp, )\s*({_R})\b|[(,=]\s*&\s*\(?\s*({_R})\b")
_NAME = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
# What generated code calls that leaves the registers alone, or writes only an argument _WRITE sees.
_KEEPS = re.compile(r"(?:if|while|for|switch|return|sizeof|NFS_(?:M8|M16|M32|M64|AT|SP|SP_MOVE|SP_SET|DEPTH|ENTER|CALL|ICALL|TAIL)"
                    r"|MEM(?:8|16|32|64|F|D)|ADDR|PUSH(?:16|32)|PUSHAD|POP(?:16|32)_VAL|POP32|CMP_\w+|TEST_\w+|BT_CF|[LH][IO]\d+|SET_\w+"
                    r"|FK_NARROW|FPU_CMP|fp_\w+|simdv?_\w+|v128_\w+|[rw][dr]m?[vf]?\d+|rdmf\d+|recomp_(?:flags|eflags)\w*|recomp_carry"
                    r"|recomp_cond\w*|RECOMP_(?:PF|FLAGS_IN|FLAGS_OUT|RETURN|BACKEDGE|ITAIL)|mem(?:move|set)|MEMSET\d+"
                    r"|sqrt|fabs|sin|cos|tan|pow|log|fmod|atan2|signbit|isnan|isinf|__rdtsc|sub_\w+)$")
_GOTO = re.compile(r"\bgoto L_([0-9A-F]{8});")
_EDGE = re.compile(r"\bNFS_I?CALL\(|\bNFS_TAIL\(|\bRECOMP_RETURN\(\);|\bRECOMP_BACKEDGE\(\);")
_ENDS = re.compile(r"(?:(?:RECOMP_FLAGS_OUT\(\); )?(?:NFS_SP_MOVE\([^;]*\); )?RECOMP_RETURN\(\);|goto L_|NFS_TAIL\()")


def _writes(text):
    mask = 0
    for m in _WRITE.finditer(text):
        mask |= 1 << REGS.index(m[1] or m[2] or m[3] or m[4])
    for name in _NAME.findall(text):
        if name == "NFS_FTOL":
            mask |= 1 << REGS.index("eax") | 1 << REGS.index("edx")
        elif not _KEEPS.match(name):
            return _ALL
    return mask


def dirty_registers(code):
    """Calls, returns and loops write back to g_cpu only the registers assigned since g_cpu last held them (at entry and
    after every call it does). A forward may-analysis over the C text: a line that does anything unknown dirties all.
    esp always counts. NFS_LW_CHECK builds compare the registers left out with g_cpu at every exchange."""
    lines = code.split("\n")
    start = next((i for i, l in enumerate(lines) if l.lstrip().startswith("NFS_ENTER(")), None)
    if start is None:
        return code
    plain = [_COMMENT.sub("", l).strip() for l in lines]
    writes = [_writes(p) for p in plain]
    label = [_LABEL.match(p.split(" ")[0]) for p in plain]
    call = [re.search(r"\bNFS_I?CALL\(", p) is not None for p in plain]
    at = {}                                           # label -> registers that may be dirty there (absent: not reached)
    masks, changed = {}, True
    while changed:
        changed, state = False, 0
        for i in range(start + 1, len(lines)):
            p = plain[i]
            if label[i]:
                name = label[i][1]
                state = (state or 0) | at.get(name, 0)
                if at.get(name) != state:
                    at[name], changed = state, True
            here = (state or 0) | writes[i]
            masks[i] = here
            for t in _GOTO.findall(p):
                if at.get(t, 0) | here != at.get(t):
                    at[t], changed = at.get(t, 0) | here, True
            state = None if _ENDS.match(p) else writes[i] if call[i] else here
    for i, mask in masks.items():
        if _EDGE.search(plain[i]):
            m = f"0x{mask | _ESP:02X}"
            l = re.sub(r"\b(NFS_CALL\(\d+, -?\d+, |NFS_ICALL\(-?\d+, |NFS_TAIL\(\d+, )", rf"\g<1>{m}, ", lines[i])
            lines[i] = l.replace("RECOMP_RETURN();", f"NFS_RETURN({m});").replace("RECOMP_BACKEDGE();", f"NFS_BACKEDGE({m});")
    return "\n".join(lines)


def insert_calls(code, calls):
    """One call in front of the `mov` at each address. calls: {va: "nfs_ahead_x(arguments)"} (config/ahead.txt).
    The call only reads: anything but a call to nfs_ahead_* without an assignment is an error, as is other code there."""
    if not calls:
        return code
    lines = code.split("\n")
    for va, call in calls.items():
        if not re.fullmatch(r"nfs_ahead_\w+\([^={};]*\)", call):
            raise ValueError(f"0x{va:08X}: not a call that only reads: {call}")
        at = [i for i, l in enumerate(lines) if f"/* 0x{va:08X}: mov " in l]
        if len(at) != 1:
            raise ValueError(f"0x{va:08X} is not one mov")
        lines.insert(at[0], f"    {call};")
    return "\n".join(lines)


def scale_constants(code, scaled):
    """`cmp reg, constant` at the given addresses compares with constant * variable / 16 instead.
    scaled: {va: "constant variable"} (config/scaled.txt). Code of another shape is an error, never left as it was."""
    if not scaled:
        return code
    lines, names = code.split("\n"), set()
    for va, what in scaled.items():
        value, name = what.split()[:2]
        old = f"_flag_b = (uint32_t)(0x{int(value, 16):X}u);"
        at = [i for i, l in enumerate(lines) if f"/* 0x{va:08X}: cmp " in l]
        if len(at) != 1 or old not in lines[at[0] + 1]:
            raise ValueError(f"0x{va:08X} is not a compare with {value}")
        lines[at[0] + 1] = lines[at[0] + 1].replace(old, f"_flag_b = (uint32_t)((0x{int(value, 16):X}u * {name} >> 4));")
        names.add(name)
    return "\n".join([f"extern uint32_t {n};" for n in sorted(names)] + lines)
