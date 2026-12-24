#!/usr/bin/env python3
"""What the threads did in the slow frames that they do not do in the normal ones.
Usage: hitch_report.py prof_hitch.txt nfsmw.aarch64   (NFSMW_PROFILE=hitch writes the file; the binary must be the one that ran)"""
import bisect, collections, os, subprocess, sys

def main(profile, binary):
    nm = os.environ.get("NM", "aarch64-linux-gnu-nm")
    symbols = []
    for line in subprocess.run([nm, "-C", "--defined-only", binary], capture_output=True, text=True).stdout.splitlines():
        parts = line.split(" ", 2)
        if len(parts) == 3 and parts[1] in "tTwW":
            symbols.append((int(parts[0], 16), parts[2].split("(")[0]))
    symbols.sort()
    starts = [s[0] for s in symbols]
    threads, maps, frames = {}, [], []
    for line in open(profile, errors="replace"):
        w = line.split()
        if not w:
            continue
        if w[0] == "thread":
            threads[w[1]] = w[2]
        elif w[0] == "map":
            a, b = (int(x, 16) for x in w[1].split("-"))
            maps.append((a, b, os.path.basename(w[6]) if len(w) > 6 else "?"))
        elif w[0] == "frame":
            frames.append((int(w[1]), float(w[2]), w[3], []))
        elif frames:
            frames[-1][3].append((float(w[0]), w[1], [int(x, 16) for x in w[2:]]))
    own = os.path.basename(binary)

    def name(pc):
        for a, b, lib in maps:
            if a <= pc < b:
                if lib != own and symbols and not (starts[0] <= pc <= starts[-1] + 65536):
                    return lib
                break
        i = bisect.bisect_right(starts, pc) - 1
        return symbols[i][1] if i >= 0 else "?"

    # Milliseconds per frame (3 ms per sample) of each function, itself or anything it called.
    spent = {k: collections.defaultdict(collections.Counter) for k in ("hitch", "normal")}
    count = collections.Counter(f[2] for f in frames)
    for _, _, kind, samples in frames:
        for _, tid, stack in samples:
            for f in {name(pc) for pc in stack}:
                spent[kind][threads.get(tid, tid)][f] += 3
    print(f"{count['hitch']} slow frames, {count['normal']} normal ones")
    if not count["hitch"] or not count["normal"]:
        return
    for thread in ("game", "render", "gl", "present"):
        slow, normal = spent["hitch"][thread], spent["normal"][thread]
        extra = {f: slow[f] / count["hitch"] - normal[f] / count["normal"] for f in slow}
        print(f"== {thread}: ms per slow frame above a normal one")
        for f in sorted(extra, key=lambda f: -extra[f])[:18]:
            if extra[f] > 1:
                print(f"  {extra[f]:6.1f}  {f[:90]}")

main(*sys.argv[1:3])
