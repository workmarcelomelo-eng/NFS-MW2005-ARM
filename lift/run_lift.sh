#!/usr/bin/env bash
# Lift speed.exe (NFS Most Wanted, build Oct 19 2005) to portable C in gen/.
#
# Steps:
#   0. identify the executable (lift/identify.py) and refuse unknown builds
#   1. normalize: restore the relocation directory in an analysis copy
#   2. seeds: vtable scan and RTTI scan, merged into seeds_all.json
#   3. catalog: recursive descent with basic blocks
#   4. lift: pcrecomp lift32 -> gen/recomp_*.c, lift_stats.json
#   5. check: lift/check_lift.sh
#
# Usage: bash lift/run_lift.sh <path-to-speed.exe> [work-dir]
#   work-dir defaults to $HOME/mw-work. It holds a derivative of the game binary,
#   so it stays outside the repository.
#
# Requires: python3 with capstone 5.x and pefile; pcrecomp checked out at
#   third_party/pcrecomp (commit 35548b8 with patches/pcrecomp/*.patch applied).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EXE="${1:?usage: run_lift.sh <path-to-speed.exe> [work-dir]}"
WORK="${2:-$HOME/mw-work}"
GEN="$ROOT/gen"
export PCRECOMP="${PCRECOMP:-$ROOT/third_party/pcrecomp}"

mkdir -p "$WORK"
[ -f "$PCRECOMP/tools/cpp/vtable_scan.py" ] || {
    echo "pcrecomp not found at $PCRECOMP" >&2; exit 1; }

echo "== 0. identify"
python3 "$ROOT/lift/identify.py" "$EXE" > "$WORK/identify.json"
MW_EXE_SHA1="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["sha1"])' "$WORK/identify.json")"
export MW_EXE_SHA1
SUPPORTED="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["supported"])' "$WORK/identify.json")"
echo "sha1=$MW_EXE_SHA1 supported=$SUPPORTED"
[ "$SUPPORTED" = "True" ] || { echo "unsupported build; see docs/IDENTIFY_SPEED_EXE.json" >&2; exit 1; }

echo "== 1. normalize"
python3 "$ROOT/lift/normalize_exe.py" "$EXE" "$WORK/speed.analysis.exe"
ANALYSIS="$WORK/speed.analysis.exe"

echo "== 2. seeds"
(cd "$WORK" && python3 "$PCRECOMP/tools/cpp/vtable_scan.py" "$ANALYSIS" --seeds vtable_seeds.json)
(cd "$WORK" && python3 "$PCRECOMP/tools/cpp/rtti.py" "$ANALYSIS" --seeds rtti_seeds.json)
python3 - "$WORK" <<'EOF'
import json, os, sys
w = sys.argv[1]
seeds = []
for name in ("vtable_seeds.json", "rtti_seeds.json"):
    seeds += json.load(open(os.path.join(w, name)))
json.dump(seeds, open(os.path.join(w, "seeds_all.json"), "w"))
print(f"seeds_all.json: {len(seeds)} seeds")
EOF

echo "== 3. catalog"
python3 "$ROOT/lift/run_lift.py" catalog "$ANALYSIS" "$WORK/seeds_all.json" "$WORK/catalog.json"

echo "== 4. lift -> $GEN"
rm -rf "$GEN"
python3 "$ROOT/lift/run_lift.py" lift "$ANALYSIS" "$WORK/catalog.json" "$GEN"

echo "== 5. check"
bash "$ROOT/lift/check_lift.sh" "$GEN"
