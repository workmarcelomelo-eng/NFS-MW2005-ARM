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
NFSMW_COLORS=1
NFSMW_LIGHTS=2
NFSMW_TEMPERATURE=2
NFSMW_SATURATION=0
NFSMW_CONTRAST=0
NFSMW_BRIGHTNESS=0
NFSMW_CAR_SHADOW_TONE=2
NFSMW_TEXTS=pt
NFSMW_RENDER=1280x720
NFSMW_GRAPHICS=2
NFSMW_REFLECTION=1
NFSMW_CAR_SHINE=0
NFSMW_SMOKE_LIGHT=0
NFSMW_MOTION_BLUR=0
NFSMW_SHOW_FPS=0
NFSMW_SHARP_VINYLS=1
NFSMW_DISTANT=0
NFSMW_GL_THREAD=1
NFSMW_SOUND_PARALLEL=1
unset NFSMW_DEVICE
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
# Which console this is. The first time one runs the port, its processor and screen choose the settings, and nfsmw.cfg
# keeps its name (NFSMW_DEVICE). After that the file is the player's. A card that moves to another console gets that
# one's settings; those of the console it left wait in nfsmw-<console>.cfg.
# ---------------------------------------------------------------------------
SYSROOT="${NFSMW_SYSROOT:-}"        # tests put a made-up console here
console_chip() {                    # rk3562, rk3326, ...; for other makers the last name on the list, the processor's
  local names chip
  [ -r "$SYSROOT/proc/device-tree/compatible" ] || return
  names=$(tr '\0' '\n' < "$SYSROOT/proc/device-tree/compatible")
  chip=$(printf '%s\n' "$names" | grep -oE 'rk[0-9]{4}|px30' | tail -n 1)
  [ -n "$chip" ] || chip=$(printf '%s\n' "$names" | tail -n 1 | sed 's/.*,//' | tr -cd 'A-Za-z0-9_-')
  echo "$chip"
}
console_panel() {                   # WxH of the built-in screen, else of a TV, else of the framebuffer
  local kind dir mode
  for kind in 'DSI|eDP|LVDS|DPI' '.'; do
    for dir in "$SYSROOT"/sys/class/drm/card*-*; do
      [ -r "$dir/modes" ] && [ "$(cat "$dir/status" 2>/dev/null)" != disconnected ] || continue
      echo "${dir##*/}" | grep -qE -- "-($kind)" || continue
      mode=$(head -n 1 "$dir/modes" | grep -oE '^[0-9]+x[0-9]+') && { echo "$mode"; return; }
    done
  done
  [ -r "$SYSROOT/sys/class/graphics/fb0/modes" ] && head -n 1 "$SYSROOT/sys/class/graphics/fb0/modes" | grep -oE '[0-9]+x[0-9]+'
}
fit_render() {                      # WxH of the screen, most width and height -> the game's size, in the screen's shape
  local w=${1%x*} h=${1#*x}
  [ $((w * 3)) -ge $((h * 4)) ] || h=$((w * 3 / 4))           # squarer than 4:3: bars above and below
  if [ "$w" -gt "$2" ] || [ "$h" -gt "$3" ]; then
    if [ $((w * $3)) -gt $(($2 * h)) ]; then h=$(((h * $2 + w / 2) / w)); w=$2; else w=$(((w * $3 + h / 2) / h)); h=$3; fi
  fi
  echo "$(((w + 1) / 2 * 2))x$(((h + 1) / 2 * 2))"
}
save_settings() {                   # KEY=value ...: changes those lines of nfsmw.cfg and leaves the rest as it is
  local kv fresh="$CFG.novo"
  { if [ -e "$CFG" ]; then cat "$CFG"; fi > "$fresh"; } 2>/dev/null || return 1
  [ -z "$(tail -c 1 "$fresh")" ] || echo >> "$fresh"
  for kv in "$@"; do
    if grep -q "^${kv%%=*}=" "$fresh"; then sed -i "s|^${kv%%=*}=.*|$kv|" "$fresh"; else echo "$kv" >> "$fresh"; fi || return 1
  done
  sync "$fresh" 2>/dev/null
  mv -f "$fresh" "$CFG"
}
CHIP=$(console_chip)
PANEL=$(console_panel)
[ -z "$PANEL" ] || [ "${PANEL%x*}" -ge "${PANEL#*x}" ] || PANEL="${PANEL#*x}x${PANEL%x*}"   # one name, however the system mounts it
if [ -n "$CHIP" ]; then
  # As strong as the RG52 Mini's RK3562 or stronger: the settings chosen on it. The others (RK3326 of the R36S, and
  # processors nobody tried) get the lightest ones, with the same colours and light, on at most 480 lines.
  case "$CHIP" in
    rk3562|rk3566|rk3568|rk3576|rk3588|rk3399)
      PROFILE=completo
      BEST=$(fit_render "${PANEL:-1280x720}" 1280 720)
      SETTINGS="NFSMW_GRAPHICS=2 NFSMW_REFLECTION=1 NFSMW_DISTANT=0 NFSMW_SMOKE_LIGHT=0 NFSMW_COLORS=1 NFSMW_LIGHTS=2 NFSMW_TEMPERATURE=2 NFSMW_ANTIALIAS=2 NFSMW_ROAD_FILTER=4 NFSMW_EDGE_BLUR=1" ;;
    *)
      PROFILE=leve
      BEST=$(fit_render "${PANEL:-640x480}" 854 480)
      SETTINGS="NFSMW_GRAPHICS=1 NFSMW_REFLECTION=0 NFSMW_DISTANT=2 NFSMW_SMOKE_LIGHT=1 NFSMW_COLORS=1 NFSMW_LIGHTS=2 NFSMW_TEMPERATURE=2 NFSMW_ANTIALIAS=0 NFSMW_ROAD_FILTER=0 NFSMW_EDGE_BLUR=0" ;;
  esac
  export NFSMW_PANEL_RENDER="$BEST"   # the in-game menu offers this size too
  DEVICE="$CHIP-${PANEL:-tela}"
  WAS="${NFSMW_DEVICE-antes}"         # "antes": a file from before the port knew consoles
  if [ "$WAS" != "$DEVICE" ]; then
    if [ "$WAS" = antes ] && [ -e "$CFG" ] && ! { [ "$PROFILE" = leve ] && [ "$NFSMW_RENDER" = 1280x720 ] && [ "$BEST" != 1280x720 ]; }; then
      SETTINGS=""                     # set up by the player already: only the name is new
    elif [ -n "$WAS" ] && [ -e "$CFG" ]; then
      cp -f "$CFG" "$GAMEDIR/nfsmw-$WAS.cfg" 2>/dev/null
    fi
    MINE="$GAMEDIR/nfsmw-$DEVICE.cfg"
    if [ -n "$SETTINGS" ] && [ -n "$WAS" ] && [ -r "$MINE" ]; then
      set -a
      # shellcheck disable=SC1090
      . "$MINE"
      set +a
      cp -f "$MINE" "$CFG" 2>/dev/null
      SETTINGS=""
    elif [ -n "$SETTINGS" ]; then
      SETTINGS="NFSMW_RENDER=$BEST $SETTINGS"
    fi
    export NFSMW_DEVICE="$DEVICE"
    # shellcheck disable=SC2086
    for kv in $SETTINGS; do export "${kv?}"; done
    # shellcheck disable=SC2086
    save_settings "NFSMW_DEVICE=$DEVICE" $SETTINGS || warn "nao foi possivel gravar $CFG: os ajustes deste console valem so agora."
    say "console novo: $DEVICE, perfil $PROFILE${SETTINGS:+ aplicado}" 2>&1 | tee -a "$LOG" >&2
  fi
  # A settings file from before these options: what the profile has.
  if [ "$PROFILE" = completo ]; then : "${NFSMW_ANTIALIAS:=2}" "${NFSMW_ROAD_FILTER:=4}" "${NFSMW_EDGE_BLUR:=1}"
  else : "${NFSMW_ANTIALIAS:=0}" "${NFSMW_ROAD_FILTER:=0}" "${NFSMW_EDGE_BLUR:=0}"; fi
  export NFSMW_ANTIALIAS NFSMW_ROAD_FILTER NFSMW_EDGE_BLUR
  echo "[NFSMW] console $CHIP, screen ${PANEL:-unknown}, profile $PROFILE, best size $BEST, playing at $NFSMW_RENDER level $NFSMW_GRAPHICS" >> "$LOG"
fi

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
