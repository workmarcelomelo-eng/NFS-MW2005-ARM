#!/usr/bin/env bash
# The calls, x87 stack and native bodies run_lift.py writes, against the lifter's own output: every function that can run
# outside the game, from random states, under qemu. Needs the analysis copy and catalog run_lift.sh leaves in its work dir.
# Usage: check_state_pass.sh [work-dir] [cases per function]
set -euo pipefail
ulimit -c 0; ulimit -s 1024        # guest memory is 4 GB: no core files; endless recursion ends soon
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; WORK="${1:-$HOME/mw-work}"; CASES="${2:-12}"
export MW_EXE_SHA1="${MW_EXE_SHA1:-$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["sha1"])' "$WORK/identify.json")}"
OUT="${DIFF_OUT:-}"; [ -n "$OUT" ] || { OUT="$(mktemp -d)"; trap 'rm -rf "$OUT"' EXIT; }; rm -rf "$OUT"/now "$OUT"/ref; mkdir -p "$OUT"
EXE="$WORK/speed.analysis.exe"; CAT="$WORK/catalog.json"
python3 "$ROOT/tests/lift/diff_select.py" "$EXE" "$CAT" "$OUT"
echo "lifted in ${SECONDS}s"
python3 - "$EXE" "$OUT/image" <<'P'
import pefile, sys
open(sys.argv[2], "wb").write(pefile.PE(sys.argv[1], fast_load=True).get_memory_mapped_image())
P
G="$ROOT/runtime/guest"; INC="$ROOT/runtime/sdk/include/recomp32"
FLAGS="-O2 -mcpu=cortex-a53 -fno-pie -w -fwrapv -fno-strict-aliasing -fexceptions -ffp-contract=off -ftls-model=local-exec -DRECOMP_STRICT_ICALL -DRECOMP_LOCAL_REGS
 -DRECOMP_X87_WINDOW -DRECOMP_MEM_QUAL= -DRECOMP_TLS=__thread -DRECOMP_TLS_STRUCT -DNFS_X87_LOCAL -DNFS_PARALLEL_GUEST
 -DNFS_FIXED_GUEST_BASE=0x1000000000ULL -DNFS_LW_CHECK -I$INC -I$G -I$ROOT/runtime -I$OUT"
CACHE="${DIFF_CACHE:-$HOME/.cache/nfsmw-diff}"; mkdir -p "$CACHE"      # objects by content: only what changed is compiled
HEADERS="$(cat "$G/arm64_guest.h" "$G/guest_ahead.h" "$INC"/*.h | sha1sum | cut -c1-40)"
export FLAGS G CACHE HEADERS OUT
aarch64-linux-gnu-gcc $FLAGS -c "$ROOT/tests/lift/diff_run.c" -o "$OUT/run.o"
aarch64-linux-gnu-gcc $FLAGS -c "$ROOT/tests/lift/diff_natives.c" -o "$OUT/natives.o"
ls "$OUT"/{now,ref}/recomp_0*.c | xargs -P 10 -I{} bash -c '
  H=; case {} in */now/*) H=-DNFS_HOST_SP;; esac            # only the shipped form keeps esp as a host address
  k=$(echo "$H $HEADERS $(echo $FLAGS | sed "s#-I$OUT##g") $(sha1sum < {})" | sha1sum | cut -c1-40)
  [ -f $CACHE/$k.o ] || { aarch64-linux-gnu-gcc $FLAGS $H -I$(dirname {}) -include $G/arm64_guest.h -c {} -o {}.o && mv {}.o $CACHE/$k.o; }
  cp $CACHE/$k.o {}.o'
echo "compiled in ${SECONDS}s"
for o in "$OUT"/ref/*.o; do aarch64-linux-gnu-nm "$o" | grep -o 'sub_[0-9A-F]*$'; done | sort -u | sed 's/.*/& ref_&/' > "$OUT/rename"
ls "$OUT"/ref/*.o | xargs -P 10 -I{} aarch64-linux-gnu-objcopy --redefine-syms="$OUT/rename" --weaken-symbol=ref_sub_007C4B80 {}
aarch64-linux-gnu-gcc -static -no-pie "$OUT"/run.o "$OUT"/natives.o "$OUT"/now/*.o "$OUT"/ref/*.o -o "$OUT/t" -lm
echo "built in ${SECONDS}s"; bad=0; pids=(); for s in 0 1 2 3 4 5 6 7 8 9; do qemu-aarch64-static "$OUT/t" "$OUT/image" $s 10 "$CASES" & pids+=($!); done
for p in "${pids[@]}"; do wait "$p" || bad=1; done
[ $bad = 0 ] && echo "state pass: PASS" || { echo "state pass: FAIL"; exit 1; }
