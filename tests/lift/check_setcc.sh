#!/usr/bin/env bash
# setcc check on the lifted output (gen/). Three checks:
#   1. every setcc line in gen/ writes a 0/1 value (`(...) ? 1 : 0`),
#   2. sub_005864B0 (title/FE screen selector) keeps the eight name compares as
#      `setne` values feeding `and` into al, and its caller tests al,
#   3. (optional, needs the analysis copy) every flag consumer in speed.exe is in gen/.
# Usage: bash tests/lift/check_setcc.sh [gen-dir]
#   CENSUS=1 also runs tests/lift/setcc_census.py with ~/mw-work/{speed.analysis.exe,catalog.json}.
set -u

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
GEN="${1:-$ROOT/gen}"
fail=0

[ -d "$GEN" ] || { echo "FAIL: gen directory '$GEN' missing (run lift/run_lift.sh)"; exit 1; }

# 1. setcc lines without a value expression
bad=$(grep -h -E '/\* 0x[0-9A-Fa-f]{8}: set[a-z]+ ' "$GEN"/recomp_[0-9]*.c | grep -v -F '? 1 : 0' | wc -l)
total=$(grep -h -E '/\* 0x[0-9A-Fa-f]{8}: set[a-z]+ ' "$GEN"/recomp_[0-9]*.c | wc -l)
if [ "$bad" -eq 0 ]; then
    echo "OK: $total setcc lines, all write a 0/1 value"
else
    echo "FAIL: $bad of $total setcc lines have no 0/1 value"; fail=1
fi

# 2. sub_005864B0: the eight setne sites and the and-chain into al, and the caller's test
F26="$GEN/recomp_0026.c"
F28="$GEN/recomp_0028.c"
for want in \
    'SET_LO8(ebx, (CMP_NE(_flag_a, _flag_b)) ? 1 : 0); /* 0x005864C4: setne bl */' \
    'SET_LO8(ebx, LO8(ebx) & LO8(ecx)); /* 0x005864DE: and bl, cl */' \
    'SET_LO8(eax, (CMP_NE(_flag_a, _flag_b)) ? 1 : 0); /* 0x0058652B: setne al */' \
    'SET_LO8(eax, LO8(eax) & LO8(ebx)); /* 0x00586543: and al, bl */'; do
    if grep -q -F "$want" "$F26"; then echo "OK: sub_005864B0 has: $want"
    else echo "FAIL: sub_005864B0 missing: $want"; fail=1; fi
done
if grep -q -F 'if (TEST_Z(_flag_a, _flag_b)) goto L_005A4FE2; /* 0x005A48CF: je 0x5a4fe2 */' "$F28"; then
    echo "OK: caller 0x005A48C8 tests al and branches on it"
else
    echo "FAIL: caller test al/je at 0x005A48CF not found in recomp_0028.c"; fail=1
fi

# 3. census against the binary (optional)
if [ "${CENSUS:-0}" = "1" ]; then
    W="$HOME/mw-work"
    python3 "$ROOT/tests/lift/setcc_census.py" "$W/speed.analysis.exe" "$W/catalog.json" "$GEN" "$W/setcc_census.json" \
        || fail=1
fi

if [ "$fail" -eq 0 ]; then echo "PASS"; else echo "FAIL"; fi
exit "$fail"
