#!/usr/bin/env bash
# Gate for Task 2: the lift output must exist, have zero lift failures,
# and contain at least MIN_FUNCTIONS lifted functions.
# Usage: bash lift/check_lift.sh [gen-dir]
set -u

GEN="${1:-$(dirname "$0")/../gen}"
MIN_FUNCTIONS="${MIN_FUNCTIONS:-20000}"
STATS="$GEN/lift_stats.json"

fail() { echo "FAIL: $*" >&2; exit 1; }

[ -d "$GEN" ] || fail "gen directory '$GEN' does not exist (run lift/run_lift.sh)"
[ -f "$STATS" ] || fail "'$STATS' missing"

read -r FUNCS FAILS UNIMPL < <(python3 - "$STATS" <<'EOF'
import json, sys
s = json.load(open(sys.argv[1]))
print(s["functions"], s["lift_failures"], s["unimplemented_total"])
EOF
) || fail "could not parse $STATS"

echo "functions=$FUNCS lift_failures=$FAILS recomp_unimpl=$UNIMPL"

[ "$FAILS" -eq 0 ] || fail "lift_failures=$FAILS (expected 0)"
[ "$FUNCS" -ge "$MIN_FUNCTIONS" ] || fail "functions=$FUNCS below $MIN_FUNCTIONS"
ls "$GEN"/recomp_*.c >/dev/null 2>&1 || fail "no recomp_*.c files in '$GEN'"

echo "PASS"
