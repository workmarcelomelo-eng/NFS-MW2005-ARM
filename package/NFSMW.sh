#!/bin/bash
# PortMaster launch script for Need for Speed: Most Wanted (PC, 2005) on ROCKNIX.
# Target: AISLPC RG52 Mini (Rockchip RK3562, Mali-G52, 2 GB RAM), ROCKNIX (AveyondFly fork).
#
# Layout (the package folder is copied to ports/nfsmw/):
#   NFSMW.sh, check_gamedata.sh, port.json, nfsmw.cfg, nfsmw.gptk, README.md
#   nfsmw.aarch64           the port binary (built from your copy of speed.exe)
#   gamedata/               your own game files (speed.exe, GLOBAL/, CARS/, TRACKS/, SOUND/)
# The game folder is also accepted one level down (ports/NFSMW.sh + ports/nfsmw/).
#
# This script does not patch the game and contains no game files.

SCRIPT_DIR="$(dirname "$(readlink -f "$0")")"
GAMEDIR="$SCRIPT_DIR"
if [ ! -e "$GAMEDIR/nfsmw.aarch64" ] && [ -d "$SCRIPT_DIR/nfsmw" ]; then
  GAMEDIR="$SCRIPT_DIR/nfsmw"
fi

say()  { echo "[NFSMW] $*" >&2; }
warn() { echo "[NFSMW] aviso: $*" >&2; }

# Seconds to keep an error on screen before exiting (tests set this to 0)
ERR_PAUSE="${NFSMW_ERR_PAUSE:-5}"

# PortMaster is optional. When it is installed, its control.txt gives the pad mapping and get_controls.
for cand in /storage/roms/ports/PortMaster /roms/ports/PortMaster /opt/system/Tools/PortMaster; do
  if [ -f "$cand/control.txt" ]; then
    controlfolder="$cand"
    break
  fi
done
if [ -n "${controlfolder:-}" ]; then
  # shellcheck disable=SC1091
  source "$controlfolder/control.txt"
  if [ "$(type -t get_controls)" = "function" ]; then get_controls; fi
fi

SUDO="${ESUDO:-sudo}"

# ---------------------------------------------------------------------------
# Settings. Override any of them in nfsmw.cfg, next to this script.
#   NFSMW_VIDEODRIVER=wayland   SDL video driver: wayland (ROCKNIX compositor) or kmsdrm (no compositor)
#   NFSMW_AUDIODRIVER=alsa      SDL audio driver
#   NFSMW_RENDER=1280x720       logical render size (the panel is 720x1280 portrait)
#   NFSMW_GRAPHICS=1            detail preset of the game, 1 (lowest) to 3
#   NFSMW_REFLECTION=1          reflections on the car and the wet road: 1 on, 0 off
#   NFSMW_CAR_SHINE=0           0 softer reflection on the car paint, 1 as the game has it
#   NFSMW_SMOKE_LIGHT=0         1 dissolves smoke and dust close to the camera (lighter)
#   NFSMW_SHOW_FPS=0            1 shows the frame counter
#   NFSMW_GL_THREAD=1           video driver on its own core: 1 on, 0 off
#   NFSMW_FPS=30                frame-rate cap: 30 (default), 60, or 0 for no cap
#   NFSMW_ROTATE=               panel rotation (90 or 270) if ROCKNIX does not rotate the screen itself
#   NFSMW_SHADOW_DIAG=          1 logs the shadow-map diagnostics ([SHADOWDIAG ...] in log.txt); logs only, no behavior change
#   NFSMW_AUDIO_DIAG=           1 logs the EA audio voice-object diagnostics ([AUDIO_DIAG] in log.txt); logs only, no behavior change
# ---------------------------------------------------------------------------
NFSMW_VIDEODRIVER=wayland
NFSMW_AUDIODRIVER=alsa
NFSMW_RENDER=1280x720
NFSMW_GRAPHICS=1
NFSMW_REFLECTION=1
NFSMW_CAR_SHINE=0
NFSMW_FPS=30
NFSMW_ROTATE=
NFSMW_SHADOW_DIAG=
NFSMW_AUDIO_DIAG=
NFSMW_SOUND_PARALLEL=1
NFSMW_SMOKE_LIGHT=0
NFSMW_SHOW_FPS=0
NFSMW_GL_THREAD=1
CFG="$GAMEDIR/nfsmw.cfg"
if [ -r "$CFG" ]; then
  # Everything in the file reaches the game, also the settings listed only there (the menu's advanced page).
  set -a
  # shellcheck disable=SC1090
  . "$CFG"
  set +a
fi

# ---------------------------------------------------------------------------
# Log. Review Focus item 2: a read-only or full card must not stop the game.
# If log.txt cannot be written, log to /tmp and say so once.
# ---------------------------------------------------------------------------
writable_file() { ( : >> "$1" ) 2>/dev/null; }

LOG_FILE="$GAMEDIR/log.txt"
if ! writable_file "$LOG_FILE"; then
  LOG_FILE="${TMPDIR:-/tmp}/nfsmw-log.txt"
  if ! writable_file "$LOG_FILE"; then
    LOG_FILE=/dev/null
  fi
  warn "nao foi possivel gravar $GAMEDIR/log.txt (pasta somente leitura ou cartao cheio?). O jogo roda mesmo assim; o log vai para $LOG_FILE."
fi
: > "$LOG_FILE" 2>/dev/null || true

# ---------------------------------------------------------------------------
# Game data and binary checks (Review Focus item 5: say what is missing and exit cleanly).
# ---------------------------------------------------------------------------
if [ ! -f "$GAMEDIR/nfsmw.aarch64" ]; then
  say "binario nfsmw.aarch64 nao encontrado em $GAMEDIR."
  sleep "$ERR_PAUSE"
  exit 1
fi
chmod 755 "$GAMEDIR/nfsmw.aarch64" 2>/dev/null || true

if ! "$GAMEDIR/check_gamedata.sh" "$GAMEDIR/gamedata"; then
  say "faltam arquivos do jogo em $GAMEDIR/gamedata (veja a lista acima)."
  sleep "$ERR_PAUSE"
  exit 1
fi

# ---------------------------------------------------------------------------
# Display, audio and GL environment for ROCKNIX (RK3562, libmali bifrost-g52).
# ---------------------------------------------------------------------------
export SDL_VIDEODRIVER="$NFSMW_VIDEODRIVER"
export SDL_AUDIODRIVER="$NFSMW_AUDIODRIVER"
export SDL_VIDEO_GL_DRIVER="${SDL_VIDEO_GL_DRIVER:-libGLESv2.so}"
export SDL_VIDEO_EGL_DRIVER="${SDL_VIDEO_EGL_DRIVER:-libEGL.so}"
export LD_LIBRARY_PATH="$GAMEDIR/libs:${LD_LIBRARY_PATH:-}"
export DEVICE_ARCH="aarch64"
export NFSMW_RENDER NFSMW_GRAPHICS NFSMW_REFLECTION NFSMW_CAR_SHINE NFSMW_SOUND_PARALLEL NFSMW_SMOKE_LIGHT NFSMW_SHOW_FPS NFSMW_GL_THREAD
[ -n "$NFSMW_ROTATE" ] && export NFSMW_ROTATE
[ -n "$NFSMW_SHADOW_DIAG" ] && export NFSMW_SHADOW_DIAG
[ -n "$NFSMW_AUDIO_DIAG" ] && export NFSMW_AUDIO_DIAG
[ -n "${sdl_controllerconfig:-}" ] && export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

CAP_ARG="--cap30"
case "$NFSMW_FPS" in
  60) CAP_ARG="--cap60" ;;
  0)  CAP_ARG="" ;;
esac

# ---------------------------------------------------------------------------
# Clocks: CPU and GPU/DRAM devfreq at their top step while the game runs.
# Uses sudo -n so a password prompt cannot hang the launcher. The previous governors are restored on exit.
# ---------------------------------------------------------------------------
CLOCK_STATE=""
for gov in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor \
           /sys/class/devfreq/*/governor; do
  [ -f "$gov" ] || continue
  old=$(cat "$gov" 2>/dev/null)
  echo performance | $SUDO -n tee "$gov" > /dev/null 2>&1 && CLOCK_STATE="$CLOCK_STATE $gov=$old"
done
restore_clocks() {
  for entry in $CLOCK_STATE; do
    echo "${entry#*=}" | $SUDO -n tee "${entry%%=*}" > /dev/null 2>&1 || true
  done
}
trap restore_clocks EXIT

# Free reclaimable page cache before a 2 GB game load (only if the kernel lets us write it)
if [ -w /proc/sys/vm/drop_caches ]; then
  sync
  echo 3 > /proc/sys/vm/drop_caches 2>/dev/null || true
fi

# Record what is in effect for this run
{
  echo "[launcher] video=$NFSMW_VIDEODRIVER audio=$NFSMW_AUDIODRIVER render=$NFSMW_RENDER fps=$NFSMW_FPS rotate=${NFSMW_ROTATE:-none}"
  for gov in $CLOCK_STATE; do echo "[launcher] governor saved: $gov"; done
  uname -a
  free -m
} >> "$LOG_FILE" 2>&1

# ---------------------------------------------------------------------------
# Launch. The binary reads the game data folder and the pad through SDL itself.
# ---------------------------------------------------------------------------
cd "$GAMEDIR" || exit 1
echo "[NFSMW] running nfsmw.aarch64 $CAP_ARG" >> "$LOG_FILE" 2>&1
# shellcheck disable=SC2086
"./nfsmw.aarch64" "$GAMEDIR/gamedata" $CAP_ARG >> "$LOG_FILE" 2>&1
EXIT_CODE=$?

# Get pending writes onto the card before the console returns to the menu
sync
exit "$EXIT_CODE"
