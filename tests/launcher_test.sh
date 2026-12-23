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
export PATH="$TMP/bin:$PATH" NFSMW_NO_TTY=1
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
  echo "settings=${NFSMW_SETTINGS_FILE:-unset}"; echo "fps_counter=${NFSMW_SHOW_FPS:-unset} smoke=${NFSMW_SMOKE_LIGHT:-unset} gl=${NFSMW_GL_THREAD:-unset} world=${NFSMW_WORLD_DETAIL:-unset}"; echo "texts=${NFSMW_TEXTS:-unset}"; } > "$NFSMW_STUB_OUT"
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
