#!/bin/bash
# Checks the ROCKNIX PortMaster package in package/.
# Fails unless every file exists, port.json parses, NFSMW.sh passes bash -n,
# and the game-data check and launcher tests pass.
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PKG="$ROOT/package"
fail=0

for f in NFSMW.sh port.json nfsmw.cfg nfsmw.gptk README.md check_gamedata.sh; do
  if [ -f "$PKG/$f" ]; then
    echo "PASS: exists package/$f"
  else
    echo "FAIL: missing package/$f"
    fail=1
  fi
done

if [ -f "$PKG/port.json" ]; then
  if python3 -m json.tool "$PKG/port.json" >/dev/null 2>&1; then
    echo "PASS: port.json parses"
  else
    echo "FAIL: port.json is not valid JSON"
    fail=1
  fi
fi

if [ -f "$PKG/NFSMW.sh" ]; then
  if bash -n "$PKG/NFSMW.sh" 2>/dev/null; then
    echo "PASS: NFSMW.sh passes bash -n"
  else
    echo "FAIL: NFSMW.sh has a syntax error"
    fail=1
  fi
fi

if bash "$ROOT/tests/check_gamedata_test.sh" >/dev/null 2>&1; then
  echo "PASS: check_gamedata_test.sh"
else
  echo "FAIL: check_gamedata_test.sh"
  fail=1
fi

if bash "$ROOT/tests/launcher_test.sh" >/dev/null 2>&1; then
  echo "PASS: launcher_test.sh (read-only folder, defaults, missing gamedata)"
else
  echo "FAIL: launcher_test.sh"
  bash "$ROOT/tests/launcher_test.sh" 2>&1 | grep -E '^FAIL' | sed 's/^/  /'
  fail=1
fi

if [ "$fail" -ne 0 ]; then
  echo "package_check: FAILED"
  exit 1
fi
echo "package_check: all passed"
exit 0
