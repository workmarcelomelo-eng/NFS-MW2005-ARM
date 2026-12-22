#!/usr/bin/env bash
# The Windows builder compiles from montador/compilar.json, taken from CMake: fails when it no longer says what CMake does.
# Usage: bash tests/montador_check.sh [build]   (after a build)
cd "$(dirname "$0")/.." || exit 1
cmake "${1:-build}" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON >/dev/null && python3 montador/gerar_lista.py "${1:-build}" --check && echo "PASS: montador/compilar.json"
