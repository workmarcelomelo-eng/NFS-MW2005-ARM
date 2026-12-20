#!/bin/bash
# Tests for package/check_gamedata.sh (Review Focus item 5).
# Empty folder -> exit 1 and every required name is listed.
# Complete folder with mixed-case names -> exit 0.
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CHECK="$ROOT/package/check_gamedata.sh"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

fail=0
pass() { echo "PASS: $1"; }
failtest() { echo "FAIL: $1"; fail=1; }

if [ ! -f "$CHECK" ]; then
  failtest "package/check_gamedata.sh does not exist"
  exit 1
fi

# 1. Empty folder: exit 1, all names listed
mkdir -p "$TMP/empty"
out=$(bash "$CHECK" "$TMP/empty" 2>&1)
rc=$?
if [ "$rc" -ne 1 ]; then
  failtest "empty folder: expected exit 1, got $rc"
else
  pass "empty folder exits 1"
fi
for name in speed.exe GLOBAL CARS TRACKS SOUND; do
  if printf '%s\n' "$out" | grep -q -- "$name"; then
    pass "empty folder lists $name"
  else
    failtest "empty folder does not list $name"
  fi
done

# 2. Folder that does not exist at all: exit 1
out=$(bash "$CHECK" "$TMP/does-not-exist" 2>&1)
rc=$?
if [ "$rc" -eq 1 ]; then pass "missing folder exits 1"; else failtest "missing folder: expected exit 1, got $rc"; fi

# 3. Complete folder with mixed-case names: exit 0
mkdir -p "$TMP/full/Global" "$TMP/full/cars" "$TMP/full/TRACKS" "$TMP/full/sound"
: > "$TMP/full/SPEED.EXE"
out=$(bash "$CHECK" "$TMP/full" 2>&1)
rc=$?
if [ "$rc" -eq 0 ]; then
  pass "complete folder (mixed case) exits 0"
else
  failtest "complete folder: expected exit 0, got $rc: $out"
fi

# 4. One name missing: exit 1 and only that name is listed
mkdir -p "$TMP/nosound/GLOBAL" "$TMP/nosound/CARS" "$TMP/nosound/TRACKS"
: > "$TMP/nosound/speed.exe"
out=$(bash "$CHECK" "$TMP/nosound" 2>&1)
rc=$?
if [ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q '^  - SOUND$' && ! printf '%s\n' "$out" | grep -q '^  - GLOBAL$'; then
  pass "only SOUND reported when only SOUND is missing"
else
  failtest "partial folder: expected exit 1 listing only SOUND (rc=$rc): $out"
fi

# 5. A file named like a folder does not count as the folder
mkdir -p "$TMP/filecheck"
: > "$TMP/filecheck/speed.exe"; : > "$TMP/filecheck/GLOBAL"; mkdir -p "$TMP/filecheck/CARS" "$TMP/filecheck/TRACKS" "$TMP/filecheck/SOUND"
out=$(bash "$CHECK" "$TMP/filecheck" 2>&1)
rc=$?
if [ "$rc" -eq 1 ] && printf '%s\n' "$out" | grep -q 'GLOBAL'; then
  pass "a plain file named GLOBAL is not accepted as the folder"
else
  failtest "file named GLOBAL was accepted (rc=$rc)"
fi

if [ "$fail" -ne 0 ]; then
  echo "check_gamedata_test: FAILED"
  exit 1
fi
echo "check_gamedata_test: all passed"
exit 0
