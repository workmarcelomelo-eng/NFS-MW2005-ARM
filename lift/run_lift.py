#!/usr/bin/env python3
"""MW lift driver (pcrecomp lift32, global-register model).

Origin and licence: THIRD_PARTY_NOTICES.md.

  run_lift.py catalog  <analysis.exe> <seeds.json> <catalog.json>
      Recursive descent (pcrecomp disasm32) to a catalog that keeps every
      function's BASIC BLOCK ranges, so lifting can re-decode without paying
      for the whole discovery again.

  run_lift.py lift  <analysis.exe> <catalog.json> <outdir> [--split N] [--prefix P] [--plain] [--only VA,VA]
      Lift every catalogued function with lift32.Lifter and write:
        recomp_NNNN.c          the functions, N per file
        recomp_funcs.h         declarations
        recomp_dispatch.c      sorted VA -> function table (binary search)
        recomp_imports.c       IAT slot VA -> "dll!name" (for crash trails)
        lift_stats.json        counts for docs/LIFT_MW.md

Environment:
  PCRECOMP        path to the pinned pcrecomp checkout (default: ../third_party/pcrecomp)
  MW_EXE_SHA1     SHA-1 of speed.exe; selects config/hooks-<sha1>.txt

Everything written here is derived from the game binary and is gitignored.
"""
import collections
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
PCRECOMP = os.environ.get(
    "PCRECOMP", os.path.normpath(os.path.join(HERE, "..", "third_party", "pcrecomp")))
for sub in ("pe", "disasm", "lift"):
    sys.path.insert(0, os.path.join(PCRECOMP, "tools", sub))

import state_pass                                   # noqa: E402
from capstone import Cs, CS_ARCH_X86, CS_MODE_32  # noqa: E402
from pe_analyze import analyze_pe, build_iat_map   # noqa: E402
import disasm32                                     # noqa: E402,F401
from disasm32 import Disassembler, Function, BasicBlock, Instruction  # noqa: E402


def cmd_catalog(exe, seeds_path, out):
    info = analyze_pe(exe)
    iat = build_iat_map(info)
    data = open(exe, "rb").read()
    seeds = {info.image_base + info.entry_point_rva}
    for e in json.load(open(seeds_path)):
        a = e.get("address") if isinstance(e, dict) else e
        seeds.add(int(a, 0) if isinstance(a, str) else a)
    dis = Disassembler(data, info.image_base, info.sections)
    t = time.time()
    funcs = dis.find_functions(info.code_start, info.code_end, iat, seeds=seeds,
                               release_operands=True)
    print(f"[*] {len(funcs)} functions in {time.time() - t:.0f}s")
    doc = {"exe": os.path.basename(exe), "image_base": info.image_base,
           "code_start": info.code_start, "code_end": info.code_end,
           "functions": []}
    for f in sorted(funcs.values(), key=lambda f: f.address):
        doc["functions"].append({
            "address": f.address, "end": f.end, "size": f.size,
            "entry_kind": f.entry_kind, "is_thunk": f.is_thunk,
            "jump_targets": sorted(f.jump_targets),
            "calls_to": sorted(f.calls_to),
            "blocks": [[b.start, b.end, sorted(set(b.successors)), int(b.is_exit)]
                       for b in sorted(f.blocks.values(), key=lambda b: b.start)],
        })
    json.dump(doc, open(out, "w"))
    print(f"[*] wrote {out}")


def rebuild(md, img, base, fd, decode=True):
    """A disasm32.Function with full capstone operands, from a catalog entry."""
    f = Function(address=fd["address"], end=fd["end"], size=fd["size"],
                 name=f"sub_{fd['address']:08X}", is_thunk=fd["is_thunk"],
                 entry_kind=fd["entry_kind"])
    f.jump_targets = set(fd["jump_targets"])
    f.calls_to = set(fd["calls_to"])
    for s, e, succ, ex in fd["blocks"]:
        b = BasicBlock(start=s, end=e, successors=list(succ), is_exit=bool(ex))
        for ins in md.disasm(img[s - base:e - base], s) if decode else ():
            b.instructions.append(Instruction(ins.address, ins.size, ins.mnemonic,
                                              ins.op_str, bytes(ins.bytes),
                                              list(ins.operands)))
        f.blocks[s] = b
    return f


def read_va_list(path):
    out = {}
    if path and os.path.exists(path):
        for line in open(path):
            line = line.split("#", 1)[0].strip()
            if line:
                parts = line.split(None, 1)
                out[int(parts[0], 16)] = parts[1] if len(parts) > 1 else ""
    return out


FTOL2 = 0x007C4B80            # MSVC _ftol2: inlined at every call (arm64_guest.h NFS_FTOL)
# Reached only through a table whose entry the host may replace at run time (shims_mw.c nfs_override_lookup).
DISPATCHED = {0x007B4580, 0x0055B0C0}


class LiftJob:
    """Everything a worker needs; each process builds its own capstone and Lifter from it."""

    def __init__(self, exe, catalog):
        import pefile
        info = analyze_pe(exe)
        self.iat = build_iat_map(info)
        pe = pefile.PE(exe, fast_load=True)
        self.base = pe.OPTIONAL_HEADER.ImageBase
        self.img = pe.get_memory_mapped_image()
        self.fds = json.load(open(catalog))["functions"]
        self.lifted = {fd["address"] for fd in self.fds}
        cfg = os.path.join(HERE, "..", "config")
        self.overrides = read_va_list(os.path.join(cfg, "overrides.txt"))
        self.excluded = read_va_list(os.path.join(cfg, "exclude.txt"))
        self.scaled = read_va_list(os.path.join(cfg, "scaled.txt"))
        self.ahead = read_va_list(os.path.join(cfg, "ahead.txt"))
        lost = [v for v in [*self.scaled, *self.ahead] if not any(s <= v < e for fd in self.fds for s, e, _, _ in fd["blocks"])]
        if lost:
            raise SystemExit(f"config/scaled.txt, ahead.txt: not in any function: {[hex(v) for v in lost]}")
        self.natives = {a: r.split()[0][7:] for a, r in self.overrides.items() if r.startswith("native:")}
        # Each speed.exe build has its own hook sites, keyed by the full SHA-1.
        sha1 = os.environ.get("MW_EXE_SHA1", "")
        self.hooks = read_va_list(os.path.join(cfg, f"hooks-{sha1}.txt") if sha1 else
                                  os.path.join(cfg, "hooks.txt"))
        self.facts = None

    def decoder(self):
        md = Cs(CS_ARCH_X86, CS_MODE_32)
        md.detail = True
        return md


JOB = None                    # set before the worker processes start


def set_job(job):
    global JOB
    JOB = job


def worker_pool(workers):
    """Processes that see JOB: inherited by fork, or sent to each one where there is no fork (Windows).
    NFSMW_LIFT_START=spawn tries the second way on Linux."""
    import multiprocessing
    methods = multiprocessing.get_all_start_methods()
    method = os.environ.get("NFSMW_LIFT_START") or ("fork" if "fork" in methods else "spawn")
    context = multiprocessing.get_context(method)
    return context.Pool(workers) if method == "fork" else context.Pool(workers, set_job, (JOB,))


def summarize_range(span):
    md, out = JOB.decoder(), {}
    for fd in JOB.fds[span[0]:span[1]]:
        f = rebuild(md, b"", 0, fd, decode=False)
        out[f.address] = state_pass.summarize(
            f, lambda b: md.disasm(JOB.img[b.start - JOB.base:b.end - JOB.base], b.start))
    return out


def find_facts(pool, spans):
    summaries = {}
    for part in pool.imap(summarize_range, spans):
        summaries.update(part)
    natives = {a: (0, 0) for a in JOB.overrides}
    natives[FTOL2] = (-1, 1)
    # A hook site hands the host the shared x87 stack in the middle of a function.
    locked = [fd["address"] for fd in JOB.fds if any(s <= h < e for s, e, _, _ in fd["blocks"] for h in JOB.hooks)]
    facts, indirect = state_pass.analyze(summaries, natives, locked)
    if indirect:
        print("[*] some indirect call reads the callee's flags: every function returns them", flush=True)
    return facts


def lift_range(span):
    """C text of the functions fds[span] and what the statistics need."""
    from lift32 import Lifter
    job, md = JOB, JOB.decoder()
    lifter = Lifter(iat_map=job.iat, func_names={}, lifted=job.lifted, precise_carry=True,
                    hook_sites=set(job.hooks))
    chunk, stats, failed = [], collections.Counter(), []
    unimpl, unimpl_sites = collections.Counter(), collections.defaultdict(list)
    for fd in job.fds[span[0]:span[1]]:
        a = fd["address"]
        try:
            if a in job.natives:
                code = (f"/* NATIVE: {job.overrides[a]} */\nvoid {job.natives[a]}(void);\n"
                        f"void sub_{a:08X}(void) {{ {job.natives[a]}(); }}")
                stats["overridden"] += 1
            elif a in job.overrides:
                code = (f"/* OVERRIDE: {job.overrides[a]} */\n"
                        f"void sub_{a:08X}(void) {{ recomp_func_t _f = recomp_lookup_manual(0x{a:08X}u);"
                        f" if (_f) {{ _f(); return; }} RECOMP_UNIMPL(0x{a:08X}u, \"override missing\"); }}")
                stats["overridden"] += 1
            elif a in job.excluded:
                code = (f"/* EXCLUDED: {job.excluded[a]} */\n"
                        f"void sub_{a:08X}(void) {{ RECOMP_UNIMPL(0x{a:08X}u, \"excluded: not code\"); }}")
                stats["excluded"] += 1
            else:
                code = lifter.lift_function(rebuild(md, job.img, job.base, fd))
                if job.facts:
                    code = state_pass.rewrite(
                        code, job.facts[a],
                        of=lambda t: None if t in job.overrides else job.facts.get(t),
                        inlined={FTOL2: "NFS_FTOL();"},
                        direct=lambda t: t in job.lifted and t not in DISPATCHED)
                    code = state_pass.scale_constants(code, {v: w for v, w in job.scaled.items() if any(
                        s <= v < e for s, e, _, _ in fd["blocks"])})
                    code = state_pass.dirty_registers(state_pass.direct_addresses(code))
                    code = state_pass.insert_calls(code, {v: state_pass.direct_addresses(w) for v, w in job.ahead.items() if any(
                        s <= v < e for s, e, _, _ in fd["blocks"])})
        except Exception as ex:  # noqa: BLE001
            failed.append((a, repr(ex)))
            code = (f"/* LIFT FAILED: {ex!r} */\n"
                    f"void sub_{a:08X}(void) {{ RECOMP_UNIMPL(0x{a:08X}u, \"lift failed\"); }}")
        for line in code.splitlines():
            if "RECOMP_UNIMPL(" in line:
                key = line.split('RECOMP_UNIMPL(', 1)[1].split('"')[1].split()[0] if '"' in line else "?"
                unimpl[key] += 1
                if len(unimpl_sites[key]) < 10:
                    unimpl_sites[key].append(f"{a:08X}")
            if "RECOMP_ICALL(" in line or "NFS_ICALL(" in line:
                stats["icall_sites"] += 1
            if "RECOMP_ITAIL(" in line or "NFS_TAIL(" in line:
                stats["itail_sites"] += 1
        chunk.append(code)
    return chunk, stats, unimpl, dict(unimpl_sites), failed


def cmd_lift(exe, catalog, outdir, split=400, prefix="", plain=False, only=None, facts=None):
    """plain: the lifter's own calls, without lift/state_pass.py (the reference of tests/lift/check_state_pass.sh);
    only: a set of functions to write (the analysis still sees the whole program);
    facts: the analysis, when the caller has it."""
    global JOB
    module = os.path.basename(exe)
    JOB = LiftJob(exe, catalog)
    if plain:
        JOB.overrides, JOB.natives = {}, {}
    os.makedirs(outdir, exist_ok=True)
    for fn in os.listdir(outdir):
        if fn.startswith(prefix + "recomp_") and fn.endswith((".c", ".h")):
            os.remove(os.path.join(outdir, fn))
    iat = JOB.iat
    t0 = time.time()
    workers = min(8, os.cpu_count() or 1)
    if facts and not plain:
        JOB.facts = facts
    elif not plain:
        with worker_pool(workers) as pool:
            JOB.facts = find_facts(pool, [(i, i + 400) for i in range(0, len(JOB.fds), 400)])
        local = sum(f.lw for f in JOB.facts.values())
        print(f"[*] x87 stack in locals: {local}/{len(JOB.fds)} functions ({time.time() - t0:.0f}s)", flush=True)
    if only:
        JOB.fds = [fd for fd in JOB.fds if fd["address"] in only]
    entries = [fd["address"] for fd in JOB.fds]
    spans = [(i, i + split) for i in range(0, len(JOB.fds), split)]
    stats, unimpl, unimpl_sites = collections.Counter(), collections.Counter(), collections.defaultdict(list)
    failed, idx, lines_total = [], 0, 0
    with worker_pool(workers) as pool:                # started after the analysis: the workers see JOB.facts
        for chunk, s, u, sites, bad in pool.imap(lift_range, spans):
            stats += s
            unimpl += u
            for k, v in sites.items():
                unimpl_sites[k] = (unimpl_sites[k] + v)[:10]
            failed += bad
            with open(os.path.join(outdir, f"{prefix}recomp_{idx:04d}.c"), "w", newline="\n") as fh:
                fh.write(f"/* AUTO-GENERATED from {module} by run_lift.py (pcrecomp lift32). DO NOT EDIT, DO NOT COMMIT. */\n")
                fh.write(f'#define RECOMP_GENERATED_CODE\n#include "recomp_types.h"\n#include "{prefix}recomp_funcs.h"\n#include <math.h>\n#include <string.h>\n\n')
                body = "\n\n".join(chunk)
                fh.write(body)
                lines_total += body.count("\n")
            idx += 1
    print(f"[*] {len(entries)} lifted ({time.time() - t0:.0f}s)", flush=True)

    with open(os.path.join(outdir, f"{prefix}recomp_funcs.h"), "w", newline="\n") as fh:
        fh.write("/* AUTO-GENERATED. DO NOT EDIT. */\n#pragma once\n#include <stdint.h>\n")
        for a in entries:
            fh.write(f"void sub_{a:08X}(void);\n")
    with open(os.path.join(outdir, f"{prefix}recomp_dispatch.c"), "w", newline="\n") as fh:
        fh.write(f'/* AUTO-GENERATED. DO NOT EDIT. */\n#include "recomp_types.h"\n#include "{prefix}recomp_funcs.h"\n\n')
        fh.write(f"const recomp_dispatch_entry_t {prefix}recomp_dispatch_table[] = {{\n")
        for a in sorted(entries):
            fh.write(f"    {{ 0x{a:08X}u, sub_{a:08X} }},\n")
        fh.write("};\n")
        fh.write(f"const uint32_t {prefix}recomp_dispatch_count = {len(entries)};\n")
    with open(os.path.join(outdir, f"{prefix}recomp_imports.c"), "w", newline="\n") as fh:
        fh.write("/* AUTO-GENERATED: IAT slot -> import name, for diagnostics. */\n#include <stdint.h>\n")
        fh.write("typedef struct { uint32_t slot; const char* name; } nfs_import_name_t;\n")
        fh.write(f"const nfs_import_name_t {prefix}nfs_import_names[] = {{\n")
        for slot, (dll, nm) in sorted(iat.items()):
            fh.write(f'    {{ 0x{slot:08X}u, "{dll}!{nm}" }},\n')
        fh.write("    { 0, 0 } };\n")

    out = {"functions": len(entries), "files": idx, "c_lines": lines_total,
           "lift_failures": len(failed), "failures": failed[:200],
           "unimplemented_total": sum(unimpl.values()),
           "unimplemented": dict(unimpl.most_common()),
           "unimplemented_sites": dict(unimpl_sites),
           "overridden": stats["overridden"], "excluded": stats["excluded"],
           "icall_sites": stats["icall_sites"], "itail_sites": stats["itail_sites"],
           "seconds": round(time.time() - t0)}
    json.dump(out, open(os.path.join(outdir, f"{prefix}lift_stats.json"), "w"), indent=1)
    print(json.dumps({k: v for k, v in out.items() if k not in ("failures", "unimplemented_sites")}, indent=1))


if __name__ == "__main__":
    a = sys.argv[1:]
    if a and a[0] == "catalog":
        cmd_catalog(a[1], a[2], a[3])
    elif a and a[0] == "lift":
        split = int(a[a.index("--split") + 1]) if "--split" in a else 400
        only = {int(v, 16) for v in a[a.index("--only") + 1].split(",")} if "--only" in a else None
        prefix = a[a.index("--prefix") + 1] if "--prefix" in a else ""
        cmd_lift(a[1], a[2], a[3], split, prefix, "--plain" in a, only)
    else:
        sys.exit(__doc__)
