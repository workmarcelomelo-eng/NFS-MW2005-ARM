#!/usr/bin/env bash
# Builds tests/runtime/test_simd_neon.cpp for arm64 and runs it under qemu: NEON helpers against the lane-by-lane reference.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; OUT="$(mktemp -d)"; trap 'rm -rf "$OUT"' EXIT
aarch64-linux-gnu-g++ -O2 -std=c++17 -static -I "$ROOT/runtime/sdk/include" "$ROOT/tests/runtime/test_simd_neon.cpp" -o "$OUT/t"
qemu-aarch64-static "$OUT/t"
