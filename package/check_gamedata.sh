#!/bin/bash
# Checks that a Need for Speed Most Wanted game folder has the files the port needs.
# Usage: check_gamedata.sh [gamedata_dir]
#   default gamedata_dir: gamedata/ next to this script
# Exit 0 when everything is present; exit 1 and one line per missing name otherwise.
# Matching ignores case, because the game's paths are mixed case (GLOBAL\Cars\...)
# and SD cards / FAT are not case-sensitive in the same way as the original Windows install.

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DIR="${1:-$SCRIPT_DIR/gamedata}"

# Lower-case a string without relying on bash 4 expansions
lower() { printf '%s' "$1" | tr '[:upper:]' '[:lower:]'; }

# has_entry <dir> <wanted-name> <file|dir>
# Succeeds when an entry named <wanted-name> (any case) of the given kind exists in <dir>.
has_entry() {
  local base="$1" want kind entry
  want=$(lower "$2")
  kind="$3"
  [ -d "$base" ] || return 1
  for entry in "$base"/*; do
    [ -e "$entry" ] || continue
    if [ "$(lower "$(basename "$entry")")" = "$want" ]; then
      case "$kind" in
        dir)  [ -d "$entry" ] && return 0 ;;
        file) [ -f "$entry" ] && return 0 ;;
      esac
    fi
  done
  return 1
}

# speed.exe is the one required file. Accept the exact name in any case.
MISSING=""
has_entry "$DIR" "speed.exe" file || MISSING="$MISSING speed.exe"
for folder in GLOBAL CARS TRACKS SOUND; do
  has_entry "$DIR" "$folder" dir || MISSING="$MISSING $folder"
done

if [ -z "$MISSING" ]; then
  echo "[check_gamedata] ok: $DIR"
  exit 0
fi

echo "[check_gamedata] missing in $DIR:"
for name in $MISSING; do
  echo "  - $name"
done
echo "[check_gamedata] copy your own PC game files into that folder (speed.exe, GLOBAL/, CARS/, TRACKS/, SOUND/)."
exit 1
