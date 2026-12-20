#!/bin/bash
# Tests for tests/smoke_frame.sh with static aarch64 stubs (no game files, no GPU needed):
#   1. a guest that exits without calling Present -> exit 1
#   2. a guest that saves an early frame (diag_frame_10.ppm) and exits before the target frame -> exit 2
#      (before the fix this passed with exit 0: any captured frame counted as a presented one)
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

CC="${CC:-aarch64-linux-gnu-gcc}"
if ! command -v "$CC" >/dev/null 2>&1; then echo "FAIL: $CC not found"; exit 1; fi

mkdir -p "$TMP/game"
: > "$TMP/game/speed.exe"

# stub_silent: returns at once, saves nothing
printf 'int main(void) { return 0; }\n' > "$TMP/silent.c"
# stub_early: writes a 2x2 non-uniform P6 frame as diag_frame_10.ppm, then returns
cat > "$TMP/early.c" <<'EOF'
#include <stdio.h>
int main(void) {
    FILE *f = fopen("diag_frame_10.ppm", "wb");
    if (!f) return 1;
    fprintf(f, "P6\n2 2\n255\n");
    unsigned char px[12] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 9, 9, 9};
    fwrite(px, 1, sizeof px, f);
    fclose(f);
    return 0;
}
EOF
for name in silent early; do
    if ! "$CC" -static -o "$TMP/$name.aarch64" "$TMP/$name.c"; then echo "FAIL: could not build the $name stub"; exit 1; fi
done

fail=0
# run_case <stub> <expected exit> <expected message>
run_case() {
    local stub="$1" want="$2" msg="$3" out code
    out="$(NFSMW_BIN="$TMP/$stub.aarch64" NFSMW_GAME="$TMP/game" SMOKE_TIMEOUT=20 SMOKE_OUT="$TMP/out_$stub" \
        bash "$ROOT/tests/smoke_frame.sh" 2>&1)"
    code=$?
    echo "$out"
    if [ "$code" -ne "$want" ]; then
        echo "FAIL: $stub guest: smoke_frame.sh exited $code, expected $want"; fail=1; return
    fi
    if ! printf '%s\n' "$out" | grep -q "$msg"; then
        echo "FAIL: $stub guest: missing message '$msg'"; fail=1; return
    fi
    echo "PASS: $stub guest exits $want ($msg)"
}

run_case silent 1 'Present never called'
run_case early 2 'guest stopped before frame 300'
exit $fail
