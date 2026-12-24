#!/bin/bash
# Launcher for Need for Speed: Most Wanted (PC, 2005) on the RG52 Mini (RK3562, Mali-G52) with ROCKNIX.
#
# Layout: NFSMW.sh in ports/ and everything else in ports/nfsmw/ (or all of it in ports/nfsmw/):
#   nfsmw.aarch64           the port binary (built from your copy of speed.exe)
#   nfsmw.cfg               settings, also changed by the in-game menu (Select + X)
#   gamedata/               your own game files (speed.exe, GLOBAL/, CARS/, TRACKS/, SOUND/)
# This script does not patch the game and contains no game files.

SELF="$(readlink -f "$0")"
SCRIPT_DIR="$(dirname "$SELF")"
GAMEDIR="$SCRIPT_DIR"
if [ ! -e "$GAMEDIR/nfsmw.aarch64" ] && [ -d "$SCRIPT_DIR/nfsmw" ]; then
  GAMEDIR="$SCRIPT_DIR/nfsmw"
fi

# The console menu (essway) stops together with sway, and everything it opened would stop with it. So the launcher
# moves to a service of its own when the menu opened it.
if [ -z "${NFSMW_DETACHED:-}" ] && grep -q "essway.service" /proc/self/cgroup 2>/dev/null && command -v systemd-run >/dev/null 2>&1; then
  systemctl reset-failed nfsmw-game.service >/dev/null 2>&1
  systemd-run --quiet --collect --unit=nfsmw-game -E NFSMW_DETACHED=1 -E HOME="$HOME" -E PATH="$PATH" \
    -E XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-}" -E LANG="${LANG:-}" /bin/bash "$SELF" && exit 0
fi

say()  { echo "[NFSMW] $*" >&2; }
warn() { echo "[NFSMW] aviso: $*" >&2; }

ERR_PAUSE="${NFSMW_ERR_PAUSE:-5}"   # seconds to keep an error on screen (tests set this to 0)
SUDO=""                             # ROCKNIX runs as root and may not have sudo
[ "$(id -u)" != 0 ] && command -v sudo >/dev/null 2>&1 && SUDO="sudo -n"

# ---------------------------------------------------------------------------
# Defaults. nfsmw.cfg overrides them, and everything in it reaches the game.
# ---------------------------------------------------------------------------
set -a
NFSMW_VIDEODRIVER=kmsdrm
NFSMW_AUDIODRIVER=alsa
NFSMW_FPS=30
NFSMW_PACE=1
NFSMW_FSR=0
NFSMW_COLORS=1
NFSMW_LIGHTS=1
NFSMW_TEMPERATURE=0
NFSMW_SATURATION=0
NFSMW_CONTRAST=0
NFSMW_BRIGHTNESS=0
NFSMW_CAR_SHADOW=1
NFSMW_CAR_SHADOW_TONE=2
NFSMW_TEXTS=pt
NFSMW_RENDER=1280x720
NFSMW_GRAPHICS=1
NFSMW_REFLECTION=1
NFSMW_CAR_SHINE=0
NFSMW_SMOKE_LIGHT=0
NFSMW_SHOW_FPS=0
NFSMW_DISTANT=0
NFSMW_GL_THREAD=1
NFSMW_SOUND_PARALLEL=1
CFG="$GAMEDIR/nfsmw.cfg"
# shellcheck disable=SC1090
[ -r "$CFG" ] && . "$CFG"
NFSMW_SETTINGS_FILE="$CFG"          # the file the in-game menu writes
set +a

# ---------------------------------------------------------------------------
# Log: log.txt of this run, log.prev.txt of the one before. A read-only or full card must not stop the game.
# ---------------------------------------------------------------------------
writable_file() { ( : >> "$1" ) 2>/dev/null; }
LOG="$GAMEDIR/log.txt"
[ -s "$LOG" ] && mv -f "$LOG" "$GAMEDIR/log.prev.txt" 2>/dev/null
if ! writable_file "$LOG"; then
  LOG="${TMPDIR:-/tmp}/nfsmw-log.txt"
  writable_file "$LOG" || LOG=/dev/null
  warn "nao foi possivel gravar $GAMEDIR/log.txt (pasta somente leitura ou cartao cheio?). O jogo roda mesmo assim; o log vai para $LOG."
fi
echo "[NFSMW] start $(date)" > "$LOG"

# ---------------------------------------------------------------------------
# Game data and binary checks: say what is missing and leave, with the console menu still running.
# ---------------------------------------------------------------------------
if [ ! -f "$GAMEDIR/nfsmw.aarch64" ]; then
  say "binario nfsmw.aarch64 nao encontrado em $GAMEDIR." 2>&1 | tee -a "$LOG" >&2
  sleep "$ERR_PAUSE"
  exit 1
fi
chmod 755 "$GAMEDIR/nfsmw.aarch64" 2>/dev/null || true
bash "$GAMEDIR/check_gamedata.sh" "$GAMEDIR/gamedata" 2>&1 | tee -a "$LOG" >&2
if [ "${PIPESTATUS[0]}" -ne 0 ]; then
  say "faltam arquivos do jogo em $GAMEDIR/gamedata (veja a lista acima)."
  sleep "$ERR_PAUSE"
  exit 1
fi

# The menu's runemu.sh puts clocks and system settings back when it ends: wait for it, or it would undo what follows.
if [ -n "${NFSMW_DETACHED:-}" ]; then
  for _ in $(seq 40); do pidof -x runemu.sh >/dev/null 2>&1 || break; sleep 0.2; done
  sleep 0.5
fi

# ---------------------------------------------------------------------------
# Clocks at their top step and the screen free for the game. All of it is put back on exit.
# ---------------------------------------------------------------------------
put() { echo "$1" | $SUDO tee "$2" >/dev/null 2>&1; }
CLOCK_STATE=""
for gov in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor /sys/class/devfreq/*/governor; do
  [ -f "$gov" ] || continue
  old=$(cat "$gov" 2>/dev/null)
  put performance "$gov" && CLOCK_STATE="$CLOCK_STATE $gov=$old"
done

SWAY_WAS_ACTIVE=0
MENU_WAS_ACTIVE=0
consoles() { [ -n "${NFSMW_NO_TTY:-}" ] || { put "$1" /sys/class/vtconsole/vtcon0/bind; put "$1" /sys/class/vtconsole/vtcon1/bind; }; }
restore() {
  for entry in $CLOCK_STATE; do put "${entry#*=}" "${entry%%=*}"; done
  if [ "$NFSMW_VIDEODRIVER" = kmsdrm ]; then consoles 1; fi
  if [ "$MENU_WAS_ACTIVE" = 1 ]; then
    $SUDO systemctl start essway.service >> "$LOG" 2>&1   # brings sway up too
  elif [ "$SWAY_WAS_ACTIVE" = 1 ]; then
    $SUDO systemctl start sway.service >> "$LOG" 2>&1
  fi
  sync
}
trap restore EXIT

# kmsdrm needs the screen for itself, and sway holds it. With wayland the game is a window of sway.
if [ "$NFSMW_VIDEODRIVER" = kmsdrm ]; then
  systemctl is-active --quiet essway.service 2>/dev/null && MENU_WAS_ACTIVE=1
  if systemctl is-active --quiet sway.service 2>/dev/null; then
    SWAY_WAS_ACTIVE=1
    $SUDO systemctl stop sway.service >> "$LOG" 2>&1
  fi
  consoles 0
fi

export LD_LIBRARY_PATH="$GAMEDIR/libs:${LD_LIBRARY_PATH:-}"
export SDL_VIDEODRIVER="$NFSMW_VIDEODRIVER" SDL_AUDIODRIVER="$NFSMW_AUDIODRIVER" ALSOFT_DRIVERS=alsa MALLOC_CHECK_=0
[ -n "${NFSMW_ROTATE:-}" ] || unset NFSMW_ROTATE

CAP_ARG=""
case "$NFSMW_FPS" in 30|60) CAP_ARG="--cap$NFSMW_FPS" ;; esac

cd "$GAMEDIR" || exit 1
# shellcheck disable=SC2086
"$GAMEDIR/nfsmw.aarch64" "$GAMEDIR/gamedata" $CAP_ARG >> "$LOG" 2>&1
EXIT_CODE=$?
echo "[NFSMW] exit $EXIT_CODE $(date)" >> "$LOG"
exit "$EXIT_CODE"
