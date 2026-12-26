#!/bin/bash
# Tests for package/NFSMW.sh using a stub binary (no game files, no real nfsmw.aarch64).
#   1. Review Focus item 2: read-only game folder -> a warning line, not a failure.
#   2. Writable folder -> launches with the 1280x720 render, the 30 FPS cap, and the console menu stopped and started again.
#   3. Missing gamedata -> exit 1 with a message (Review Focus item 5).
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
cleanup() { chmod -R u+w "$TMP" 2>/dev/null; rm -rf "$TMP"; }
trap cleanup EXIT

fail=0
# Stub systemctl: the console menu (essway over sway) is running; every stop and start is recorded.
mkdir -p "$TMP/bin"
cat > "$TMP/bin/systemctl" <<'EOF'
#!/bin/bash
case "$1" in is-active) exit 0 ;; stop|start) echo "$1 $2" >> "$NFSMW_STUB_OUT.sys" ;; esac
exit 0
EOF
# Stub sudo: "sudo -n cmd" runs cmd as it is, so a test run never changes the machine it runs on.
printf '#!/bin/bash\n[ "$1" = -n ] && shift\nexec "$@"\n' > "$TMP/bin/sudo"
chmod 755 "$TMP/bin/systemctl" "$TMP/bin/sudo"
export PATH="$TMP/bin:$PATH" NFSMW_NO_TTY=1 NFSMW_SYSROOT="$TMP/no-console"
pass() { echo "PASS: $1"; }
failtest() { echo "FAIL: $1"; fail=1; }

# make_port <dir>: a copy of package/ with a fake game folder and a stub binary
make_port() {
  local dir="$1"
  mkdir -p "$dir"
  cp "$ROOT"/package/* "$dir"/
  mkdir -p "$dir/gamedata/GLOBAL" "$dir/gamedata/CARS" "$dir/gamedata/TRACKS" "$dir/gamedata/SOUND"
  : > "$dir/gamedata/speed.exe"
  cat > "$dir/nfsmw.aarch64" <<'EOF'
#!/bin/bash
# stub: records its arguments and the render setting, then exits 0
echo "game" >> "$NFSMW_STUB_OUT.sys"
{ echo "args=$*"; echo "render=${NFSMW_RENDER:-unset}"; echo "video=${SDL_VIDEODRIVER:-unset}"
  echo "settings=${NFSMW_SETTINGS_FILE:-unset}"; echo "fps_counter=${NFSMW_SHOW_FPS:-unset} smoke=${NFSMW_SMOKE_LIGHT:-unset} gl=${NFSMW_GL_THREAD:-unset} world=${NFSMW_WORLD_DETAIL:-unset}"; echo "texts=${NFSMW_TEXTS:-unset}"; env | grep "^NFSMW_" | sort | sed "s/^/env /"; } > "$NFSMW_STUB_OUT"
exit 0
EOF
  chmod 755 "$dir/nfsmw.aarch64" "$dir/NFSMW.sh" "$dir/check_gamedata.sh" 2>/dev/null
}

if [ ! -f "$ROOT/package/NFSMW.sh" ]; then
  failtest "package/NFSMW.sh does not exist"
  echo "launcher_test: FAILED"
  exit 1
fi

# 1. Read-only game folder: warning, but the game still starts (exit 0)
RO="$TMP/ro/ports/nfsmw"
make_port "$RO"
chmod 555 "$RO"
out=$(NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/ro.stub" bash "$RO/NFSMW.sh" 2>&1)
rc=$?
if [ "$rc" -eq 0 ] && printf '%s\n' "$out" | grep -q 'aviso'; then
  pass "read-only folder: warning line and the game still starts"
else
  failtest "read-only folder: expected exit 0 and an 'aviso' line (rc=$rc): $out"
fi
if [ -f "$TMP/ro.stub" ]; then pass "read-only folder: stub binary was launched"; else failtest "read-only folder: stub binary was not launched"; fi
chmod 755 "$RO"

# 2. Writable folder: defaults reach the binary
RW="$TMP/rw/ports/nfsmw"
make_port "$RW"
out=$(NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/rw.stub" bash "$RW/NFSMW.sh" 2>&1)
rc=$?
if [ "$rc" -eq 0 ]; then pass "writable folder exits with the binary's status (0)"; else failtest "writable folder: rc=$rc: $out"; fi
if grep -q -- '--cap30' "$TMP/rw.stub" 2>/dev/null; then pass "30 FPS cap by default"; else failtest "the 30 FPS cap is not on by default"; fi
if grep -q '^NFSMW_FPS=30' "$ROOT/package/nfsmw.cfg"; then pass "the settings file of the package has the 30 FPS cap"; else failtest "package/nfsmw.cfg does not have NFSMW_FPS=30"; fi
if grep -q '^texts=pt' "$TMP/rw.stub" && grep -q '^NFSMW_TEXTS=pt' "$ROOT/package/nfsmw.cfg"; then pass "Portuguese texts by default"; else failtest "the texts are not in Portuguese by default"; fi
printf 'NFSMW_TEXTS=en\n' > "$RW/nfsmw.cfg"; NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/en.stub" bash "$RW/NFSMW.sh" >/dev/null 2>&1
if grep -q '^texts=en' "$TMP/en.stub"; then pass "NFSMW_TEXTS=en brings the original texts back"; else failtest "NFSMW_TEXTS=en does not reach the game"; fi
# a settings file from before the texts existed
printf 'NFSMW_FPS=0\n' > "$RW/nfsmw.cfg"; NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/nocap.stub" bash "$RW/NFSMW.sh" >/dev/null 2>&1
if [ -f "$TMP/nocap.stub" ] && ! grep -q -- '--cap' "$TMP/nocap.stub"; then pass "NFSMW_FPS=0 takes the cap off"; else failtest "NFSMW_FPS=0 does not take the cap off"; fi
if grep -q '^texts=pt' "$TMP/nocap.stub"; then pass "a settings file without NFSMW_TEXTS gives Portuguese"; else failtest "an old settings file loses the Portuguese texts"; fi
rm -f "$RW/nfsmw.cfg"
if [ "$(tr '\n' ',' < "$TMP/rw.stub.sys")" = "stop sway.service,game,start essway.service," ]; then pass "console menu stopped before the game and started after it"; else failtest "menu order: $(cat "$TMP/rw.stub.sys")"; fi
if grep -q "settings=$RW/nfsmw.cfg" "$TMP/rw.stub" 2>/dev/null; then pass "the in-game menu writes the file the launcher reads"; else failtest "settings file not passed: $(cat "$TMP/rw.stub")"; fi
echo "first run" > "$RW/log.txt"; NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/log.stub" bash "$RW/NFSMW.sh" >/dev/null 2>&1
if grep -q 'first run' "$RW/log.prev.txt" 2>/dev/null; then pass "the previous log is kept"; else failtest "the previous log was lost"; fi
if grep -q 'render=1280x720' "$TMP/rw.stub" 2>/dev/null; then pass "default render is 1280x720"; else failtest "default render is not 1280x720"; fi
if grep -q 'video=kmsdrm' "$TMP/rw.stub" 2>/dev/null; then pass "default video driver is kmsdrm"; else failtest "default video driver is not kmsdrm"; fi

# 3. Config overrides the video driver and frame cap
printf 'NFSMW_VIDEODRIVER=wayland\nNFSMW_FPS=60\n' > "$RW/nfsmw.cfg"
NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/cfg.stub" bash "$RW/NFSMW.sh" >/dev/null 2>&1
if grep -q 'video=wayland' "$TMP/cfg.stub" 2>/dev/null && grep -q -- '--cap60' "$TMP/cfg.stub" 2>/dev/null && ! grep -q 'stop' "$TMP/cfg.stub.sys"; then
  pass "nfsmw.cfg overrides video driver and frame cap"
else
  failtest "nfsmw.cfg overrides not applied: $(cat "$TMP/cfg.stub" 2>/dev/null)"
fi

# 3b. What the in-game menu writes reaches the binary, also settings the file did not have before
printf 'NFSMW_SHOW_FPS=1\nNFSMW_SMOKE_LIGHT=1\nNFSMW_GL_THREAD=0\nNFSMW_WORLD_DETAIL=2\n' > "$RW/nfsmw.cfg"
NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/menu.stub" bash "$RW/NFSMW.sh" >/dev/null 2>&1
if grep -q 'fps_counter=1 smoke=1 gl=0 world=2' "$TMP/menu.stub" 2>/dev/null; then
  pass "menu settings in nfsmw.cfg reach the binary"
else
  failtest "menu settings not passed on: $(cat "$TMP/menu.stub" 2>/dev/null)"
fi

# 3c. The console is recognised the first time it runs the port: processor and screen choose the settings.
# console <name> <compatible, entries separated by spaces> [<connector>:<status>:<mode> ...]
console() {
  local sys="$TMP/consoles/$1"; mkdir -p "$sys/proc/device-tree" "$sys/sys/class/drm" "$sys/sys/class/graphics/fb0"
  printf '%s' "$2" | tr ' ' '\0' > "$sys/proc/device-tree/compatible"; printf '\0' >> "$sys/proc/device-tree/compatible"
  local c; for c in "${@:3}"; do
    local d="$sys/sys/class/drm/card0-${c%%:*}"; mkdir -p "$d"; c="${c#*:}"
    echo "${c%%:*}" > "$d/status"; printf '%s' "${c#*:}" > "$d/modes"; [ -n "${c#*:}" ] && echo >> "$d/modes"
  done
}
# play <console> <folder>: runs the launcher there; what the game got is in $TMP/play.stub
play() { rm -f "$TMP/play.stub"; NFSMW_SYSROOT="$TMP/consoles/$1" NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/play.stub" bash "$2/NFSMW.sh" > "$TMP/play.out" 2>&1; }
# has <what> <KEY=value ...>: the game got these settings and the file has them too
has() {
  local what="$1" kv bad=""; shift
  for kv in "$@"; do
    grep -qx "env NFSMW_$kv" "$TMP/play.stub" || bad="$bad game:$kv"
    grep -qx "NFSMW_$kv" "$DV/nfsmw.cfg" || bad="$bad file:$kv"
  done
  if [ -z "$bad" ]; then pass "$what"; else failtest "$what:$bad"; fi
}
FULL="GRAPHICS=2 REFLECTION=1 DISTANT=0 SMOKE_LIGHT=0 COLORS=1 LIGHTS=2 TEMPERATURE=2 ANTIALIAS=2 ROAD_FILTER=4 EDGE_BLUR=1 CAR_SHADOW_TONE=2 DYNAMIC_RES=1 SHOW_FPS=0 FPS=30"
LIGHT="GRAPHICS=1 REFLECTION=0 DISTANT=2 SMOKE_LIGHT=1 COLORS=1 LIGHTS=2 TEMPERATURE=2 ANTIALIAS=0 ROAD_FILTER=0 EDGE_BLUR=0 FPS=30"
console rg52 "aislpc,rg52-mini rockchip,rk3562" HDMI-A-1:disconnected: DSI-1:connected:720x1280
console rg52tv "aislpc,rg52-mini rockchip,rk3562" HDMI-A-1:connected:1920x1080 DSI-1:connected:720x1280
console r36s "gameconsole,r36s rockchip,rk3326" DSI-1:connected:640x480
console r36s-old "rockchip,rk3326-odroidgo3-linux rockchip,rk3326"
printf 'U:640x480p-60\n' > "$TMP/consoles/r36s-old/sys/class/graphics/fb0/modes"
console square "x,rgb30 rockchip,rk3566" DSI-1:connected:720x720
console big "x,big rockchip,rk3588s rockchip,rk3588" DSI-1:connected:1080x1920
console weakbig "x,weak rockchip,rk3326" DSI-1:connected:720x1280
console other "x,rg35xx-h allwinner,sun50i-h700" DPI-1:connected:640x480
console blind "x,y rockchip,rk3326"
fresh() { DV="$TMP/dv-$1/ports/nfsmw"; make_port "$DV"; }

fresh rg52; play rg52 "$DV"
has "RG52 Mini, first run: the settings chosen for it" DEVICE=rk3562-1280x720 RENDER=1280x720 $FULL
sed -i 's/^NFSMW_GRAPHICS=.*/NFSMW_GRAPHICS=3/; s/^NFSMW_RENDER=.*/NFSMW_RENDER=960x540/' "$DV/nfsmw.cfg"; cp "$DV/nfsmw.cfg" "$TMP/mine.cfg"; play rg52 "$DV"
if cmp -s "$TMP/mine.cfg" "$DV/nfsmw.cfg"; then pass "second run: the player's choices stay"; else failtest "second run changed the settings file"; fi
sed -i '/^NFSMW_ANTIALIAS=/d; /^NFSMW_ROAD_FILTER=/d; /^NFSMW_EDGE_BLUR=/d' "$DV/nfsmw.cfg"; play rg52 "$DV"
if grep -qx "env NFSMW_ROAD_FILTER=4" "$TMP/play.stub"; then pass "a settings file from before the road filter: on in a strong console"; else failtest "road filter not chosen for an older settings file"; fi
if grep -qx "env NFSMW_ANTIALIAS=2" "$TMP/play.stub"; then pass "a settings file from before the anti-aliasing: on in a strong console"; else failtest "anti-aliasing not chosen for an older settings file"; fi
if grep -qx "env NFSMW_EDGE_BLUR=1" "$TMP/play.stub"; then pass "a settings file from before the edge blur: on in a strong console"; else failtest "edge blur not chosen for an older settings file"; fi
cp "$TMP/mine.cfg" "$DV/nfsmw.cfg"
play rg52tv "$DV"
if cmp -s "$TMP/mine.cfg" "$DV/nfsmw.cfg"; then pass "a TV plugged in is not another console"; else failtest "a TV changed the settings file"; fi
play r36s "$DV"
has "the card moved to an R36S: its own settings" DEVICE=rk3326-640x480 RENDER=640x480 $LIGHT
play rg52 "$DV"
has "the card back in the RG52 Mini: the player's settings come back" DEVICE=rk3562-1280x720 RENDER=960x540 GRAPHICS=3

sed -i 's/^NFSMW_DEVICE=.*/NFSMW_DEVICE=/' "$DV/nfsmw.cfg"; play rg52 "$DV"
has "name erased by hand: chosen again from the start" DEVICE=rk3562-1280x720 RENDER=1280x720 $FULL

fresh r36s; play r36s "$DV"; has "R36S: its screen and the light settings" DEVICE=rk3326-640x480 RENDER=640x480 $LIGHT
if [ "$(sed 's/^\(NFSMW_[A-Z_]*\)=.*/\1/' "$DV/nfsmw.cfg")" = "$(sed 's/^\(NFSMW_[A-Z_]*\)=.*/\1/' "$ROOT/package/nfsmw.cfg")" ]; then pass "the file keeps its comments and order"; else failtest "the settings file lost something: $(diff "$DV/nfsmw.cfg" "$ROOT/package/nfsmw.cfg")"; fi
if grep -q 'rk3326.*640x480' "$DV/log.txt"; then pass "the log says which console it is"; else failtest "the log does not name the console"; fi
sed -i '/^NFSMW_ANTIALIAS=/d; /^NFSMW_ROAD_FILTER=/d; /^NFSMW_EDGE_BLUR=/d' "$DV/nfsmw.cfg"; play r36s "$DV"
for kv in ANTIALIAS=0 ROAD_FILTER=0 EDGE_BLUR=0; do
  if grep -qx "env NFSMW_$kv" "$TMP/play.stub"; then pass "an older settings file on an R36S: $kv"; else failtest "older settings file on an R36S: not $kv"; fi
done
fresh old; play r36s-old "$DV"; has "screen size from the framebuffer on older systems" DEVICE=rk3326-640x480 RENDER=640x480 $LIGHT
fresh square; play square "$DV"; has "square screen: a 4:3 picture, full settings" RENDER=720x540 $FULL
if grep -qx 'env NFSMW_PANEL_RENDER=720x540' "$TMP/play.stub"; then pass "the menu is told the size of this screen"; else failtest "NFSMW_PANEL_RENDER not passed"; fi
fresh big; play big "$DV"; has "larger screen: no more than 1280x720" RENDER=1280x720 $FULL
fresh weakbig; play weakbig "$DV"; has "weak processor on a larger screen: same shape, fewer lines" RENDER=854x480 $LIGHT
fresh other; play other "$DV"; has "a processor not on the list gets the light settings" RENDER=640x480 $LIGHT
fresh blind; play blind "$DV"; has "weak processor, screen not found: 640x480" RENDER=640x480 $LIGHT

# a file from version 1.1, which knows no console
OLD11='NFSMW_FPS=30\nNFSMW_GRAPHICS=3\nNFSMW_SHOW_FPS=0\n'
fresh up1; printf "$OLD11"'NFSMW_RENDER=1280x720' > "$DV/nfsmw.cfg"; play rg52 "$DV"
has "update on the RG52 Mini: the player's settings stay" DEVICE=rk3562-1280x720 GRAPHICS=3 SHOW_FPS=0 RENDER=1280x720
fresh up2; printf "$OLD11"'NFSMW_RENDER=1280x720\n' > "$DV/nfsmw.cfg"; play r36s "$DV"
has "update on an R36S still set for the RG52 Mini: light settings" DEVICE=rk3326-640x480 RENDER=640x480 $LIGHT
if grep -qx 'NFSMW_GRAPHICS=3' "$DV/nfsmw-antes.cfg" 2>/dev/null; then pass "and the old file is kept beside it"; else failtest "the old settings file was lost"; fi
fresh up3; printf "$OLD11"'NFSMW_RENDER=640x480\n' > "$DV/nfsmw.cfg"; play r36s "$DV"
has "update on an R36S the player had set up: nothing changes" DEVICE=rk3326-640x480 GRAPHICS=3 RENDER=640x480
fresh none; rm "$DV/nfsmw.cfg"; play r36s "$DV"; has "no settings file: made for this console" DEVICE=rk3326-640x480 RENDER=640x480 ${LIGHT% FPS=30}
fresh ro; chmod 555 "$DV"; chmod 444 "$DV/nfsmw.cfg"; play r36s "$DV"
if grep -qx 'env NFSMW_RENDER=640x480' "$TMP/play.stub" && grep -qx 'env NFSMW_GRAPHICS=1' "$TMP/play.stub"; then pass "full or read-only card: this console's settings all the same"; else failtest "read-only card: $(cat "$TMP/play.out")"; fi
chmod 755 "$DV"
fresh pc; NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/play.stub" bash "$DV/NFSMW.sh" >/dev/null 2>&1
if cmp -s "$DV/nfsmw.cfg" "$ROOT/package/nfsmw.cfg"; then pass "console not recognised: the file is left alone"; else failtest "the file changed without a known console"; fi
for kv in $FULL RENDER=1280x720 CAR_SHADOW_TONE=2 MOTION_BLUR=0 PACE=1; do
  grep -qx "NFSMW_$kv" "$ROOT/package/nfsmw.cfg" && grep -qx "env NFSMW_$kv" "$TMP/play.stub" || failtest "default $kv is not in the package"
done

# 4. Missing gamedata: exit 1 with a message
MG="$TMP/mg/ports/nfsmw"
make_port "$MG"
rm -rf "$MG/gamedata"
out=$(NFSMW_ERR_PAUSE=0 NFSMW_STUB_OUT="$TMP/mg.stub" bash "$MG/NFSMW.sh" 2>&1)
rc=$?
if [ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'speed.exe' && [ ! -f "$TMP/mg.stub" ]; then
  pass "missing gamedata: exit 1, names listed, game not started"
else
  failtest "missing gamedata: rc=$rc: $out"
fi

if [ "$fail" -ne 0 ]; then
  echo "launcher_test: FAILED"
  exit 1
fi
echo "launcher_test: all passed"
exit 0
