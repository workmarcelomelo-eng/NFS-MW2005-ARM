#!/usr/bin/env bash
# One benchmark program per version of the lift: the functions check_state_pass.sh compares, timed from the same states.
# A race is never the same twice (2 ms per frame between runs of one build); this is, so it shows gains of 1%.
# Usage: bench_versions.sh <out> <name>=<tree> ...   (a tree: lift/ config/ runtime/ third_party/ of that version)
# On the console: ./bench.<name> image 0 1 <cases, up to 16> <rounds> <output>
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; WORK="${WORK:-$HOME/mw-work}"; OUT="$1"; shift; mkdir -p "$OUT"
export MW_EXE_SHA1="${MW_EXE_SHA1:-$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["sha1"])' "$WORK/identify.json")}"
python3 -c 'import pefile,sys; open(sys.argv[2],"wb").write(pefile.PE(sys.argv[1],fast_load=True).get_memory_mapped_image())' "$WORK/speed.analysis.exe" "$OUT/image"
for v in "$@"; do
  n="${v%%=*}"; T="${v#*=}"; D="$OUT/$n"; rm -rf "$D"; mkdir -p "$D"
  python3 "$T/tests/lift/diff_select.py" "$WORK/speed.analysis.exe" "$WORK/catalog.json" "$D"
  F="$(sed -n '/add_library(nfs_guest OBJECT/,/arm64_guest.h")/p' "$T/CMakeLists.txt")"        # as this version ships it
  X=""; for o in NFS_HOST_SP; do grep -q "$o" <<<"$F" && X="$X -D$o"; done; grep -q local-exec <<<"$F" && X="$X -ftls-model=local-exec"
  export G="$T/runtime/guest" FLAGS="-O2 -mcpu=cortex-a53 -fno-pie -w -fwrapv -fno-strict-aliasing -fexceptions -ffp-contract=off
   -fvisibility=hidden -DRECOMP_STRICT_ICALL -DRECOMP_LOCAL_REGS -DRECOMP_X87_WINDOW -DRECOMP_MEM_QUAL= -DRECOMP_TLS=__thread
   -DRECOMP_TLS_STRUCT -DNFS_X87_LOCAL -DNFS_PARALLEL_GUEST -DNFS_FIXED_GUEST_BASE=0x1000000000ULL $X
   -I$T/runtime/sdk/include/recomp32 -I$T/runtime/guest -I$T/runtime -I$D"
  for f in run natives; do aarch64-linux-gnu-gcc $FLAGS -fvisibility=default -DDIFF_BENCH -c "$ROOT/tests/lift/diff_$f.c" -o "$D/$f.o"; done
  ls "$D"/now/recomp_0*.c | nice xargs -P 10 -I{} bash -c 'aarch64-linux-gnu-gcc $FLAGS -I$(dirname {}) -include $G/arm64_guest.h -c {} -o {}.o'
  aarch64-linux-gnu-gcc -no-pie "$D"/run.o "$D"/natives.o "$D"/now/*.o -o "$OUT/bench.$n" -lm
  echo "$n:$X $(aarch64-linux-gnu-size "$OUT/bench.$n" | awk 'NR>1{print $1}') bytes of code, ${SECONDS}s"
done
