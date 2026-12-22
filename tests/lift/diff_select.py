#!/usr/bin/env python3
"""Functions for check_state_pass.sh: those using the x87 stack or an override whose whole call tree is lifted code
(no indirect call, no import), so they can run outside the game. Lifts them both ways.

Usage: diff_select.py <analysis.exe> <catalog.json> <dir>   -> dir/diff_list.h, dir/now (as shipped), dir/ref (plain lifter)
"""
import contextlib
import multiprocessing
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "lift"))
import run_lift as R  # noqa: E402
import state_pass  # noqa: E402

job = R.JOB = R.LiftJob(sys.argv[1], sys.argv[2])
with multiprocessing.get_context("fork").Pool(8) as pool:
    sums = {}
    for part in pool.imap(R.summarize_range, [(i, i + 400) for i in range(0, len(job.fds), 400)]):
        sums.update(part)
natives = {a: (0, 0) for a in job.overrides}
natives[R.FTOL2] = (-1, 1)
facts, _ = state_pass.analyze(sums, natives)

calls = {a: {e[2] for ev in s["blocks"].values() for e in ev if e[0] in "ct"} for a, s in sums.items()}
IMPORT_THUNKS = {0x7E7D5E, 0x7E7D64}
known = set(calls)
bad = {a for a, c in calls.items() if None in c or not c <= known or a in IMPORT_THUNKS}
while True:
    more = {a for a, c in calls.items() if a not in bad and c & bad}
    if not more:
        break
    bad |= more
test = [a for a in sums if a not in bad and (facts[a].x87 or a in job.natives) and
        (facts[a].lw or a in job.natives) and a != R.FTOL2]
closure, work = set(), list(test)
while work:
    a = work.pop()
    if a not in closure:
        closure.add(a)
        work += calls[a]


ftol = {R.FTOL2}                  # everything that reaches the conversion
while True:
    more = {a for a in closure if a not in ftol and calls[a] & ftol}
    if not more:
        break
    ftol |= more

with open(os.path.join(sys.argv[3], "diff_list.h"), "w") as fh:
    for a in test:
        fh.write(f"T(0x{a:08X}u, sub_{a:08X}, {int(a in ftol)}, {int(bool(facts[a].flags_out))})\n")
with contextlib.redirect_stdout(open(os.devnull, "w")):
    for name, plain in (("now", False), ("ref", True)):
        R.cmd_lift(sys.argv[1], sys.argv[2], os.path.join(sys.argv[3], name), 60, plain=plain, only=closure, facts=facts)
print(f"{len(test)} functions to compare, {len(closure)} with their callees", file=sys.stderr)
