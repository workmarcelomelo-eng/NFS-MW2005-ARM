#!/bin/bash
# Frame smoke (Task 6, M4): runs nfsmw.aarch64 under qemu-aarch64-static for N presented frames and checks that
#   1. Present was called (the runtime saves diagnostic frames from Present: diag_frame_<n>.ppm), and
#   2. the newest captured frame is not one uniform colour (the menu, or at least the boot screen, is drawn).
#
# Environment (all optional):
#   NFSMW_BIN        binary (default build/nfsmw.aarch64)
#   NFSMW_GAME       game folder with speed.exe, read-only use (default $HOME/mw-scratch/gamedata)
#   SMOKE_FRAMES     frame index to wait for; multiple of 10 (default 300)
#   SMOKE_TIMEOUT    seconds before the run is killed (default 300)
#   NFS_VIDEO_DRIVER SDL video driver (default x11: WSLg; no Xvfb on the build host)
#   SMOKE_ARGS       more arguments for the game (--cap30: the 30 FPS limit)
#   SMOKE_OUT        output folder (default logs/smoke_frame; the test uses a temp folder)
# Output: run.log and the captured frames in the output folder (logs/smoke_frame is gitignored).
# The script prints "smoke_frame exit code: N" as its last line.
# Exit: 0 pass, 1 Present never called or uniform frame, 2 the guest stopped before the target frame.

set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${NFSMW_BIN:-$ROOT/build/nfsmw.aarch64}"
GAME="${NFSMW_GAME:-$HOME/mw-scratch/gamedata}"
FRAMES="${SMOKE_FRAMES:-300}"
LIMIT="${SMOKE_TIMEOUT:-300}"
OUT="${SMOKE_OUT:-$ROOT/logs/smoke_frame}"

# finish <code> <message>: print the result and the exit code the script uses, then exit with it.
finish() { echo "$2"; echo "smoke_frame exit code: $1"; exit "$1"; }

if [ ! -x "$BIN" ]; then finish 1 "FAIL: binary missing: $BIN (build it first)"; fi
if [ ! -f "$GAME/speed.exe" ]; then finish 1 "FAIL: speed.exe missing in $GAME"; fi

rm -rf "$OUT" && mkdir -p "$OUT"
cd "$OUT" || finish 1 "FAIL: cannot enter $OUT"
export LD_LIBRARY_PATH=/usr/lib/aarch64-linux-gnu
export NFS_VIDEO_DRIVER="${NFS_VIDEO_DRIVER:-x11}"
export NFSMW_DIAG_FRAMES=1
# The output is 1280x720 (the logical screen); without this the window takes the desktop mode (WSLg: 2560x1080).
export NFSMW_SCREEN="${NFSMW_SCREEN:-1280x720}"

qemu-aarch64-static -L /usr/aarch64-linux-gnu "$BIN" "$GAME" ${SMOKE_ARGS:-} > run.log 2>&1 &
pid=$!
waited=0
while kill -0 "$pid" 2>/dev/null && [ ! -f "diag_frame_${FRAMES}.ppm" ] && [ "$waited" -lt "$LIMIT" ]; do
    sleep 2
    waited=$((waited + 2))
done
kill "$pid" 2>/dev/null
wait "$pid" 2>/dev/null
echo "exit=$?" >> run.log

captured=$(ls diag_frame_*.ppm 2>/dev/null | wc -l)
if [ "$captured" -eq 0 ]; then
    tail -8 run.log
    if grep -q 'guest stopped\|Guest runtime terminated' run.log; then
        finish 2 "FAIL: Present never called and the guest stopped (no diagnostic frame saved)"
    fi
    finish 1 "FAIL: Present never called (no diagnostic frame saved)"
fi
# Frames saved before the target do not count: the run must reach FRAMES, or it failed to get there.
if [ ! -f "diag_frame_${FRAMES}.ppm" ]; then
    tail -8 run.log
    finish 2 "FAIL: guest stopped before frame $FRAMES ($captured earlier frame(s) saved)"
fi

newest="diag_frame_${FRAMES}.ppm"
colours=$(python3 - "$newest" <<'PY'
import sys
with open(sys.argv[1], "rb") as f:
    data = f.read()
# P6 header: magic, width, height, maxval, then raw RGB.
parts = data.split(maxsplit=4)
pixels = parts[4]
seen = set(pixels[i:i + 3] for i in range(0, len(pixels) - 2, 3))
print(len(seen))
PY
)
echo "captured frames: $captured, target: $newest, distinct colours: $colours"
if [ "$colours" -le 1 ]; then
    tail -8 run.log
    finish 1 "FAIL: newest frame is one uniform colour"
fi
finish 0 "PASS: Present called, frame $FRAMES has $colours colours"
