#!/usr/bin/env bash
# Link check for build/nfsmw.aarch64 (Task 5).
#   1. the file exists,
#   2. it is an ELF for AArch64 (ARM64),
#      at a fixed address (not position independent),
#   3. no dynamic symbol needs a GLIBC version newer than 2.35 (the build host's glibc; ROCKNIX is newer, so
#      a binary built here runs there, but not the other way round).
# Usage: bash tests/link_check.sh build/nfsmw.aarch64
set -u

bin="${1:-build/nfsmw.aarch64}"
ceiling_minor=35

if [ ! -f "$bin" ]; then
    echo "FAIL: $bin is missing"
    exit 1
fi

fail=0

elf_info=$(file -b "$bin")
case "$elf_info" in
    *ELF*ARM\ aarch64*|*ELF*"ARM aarch64"*) echo "OK: ELF aarch64 ($elf_info)" ;;
    *) echo "FAIL: not an AArch64 ELF: $elf_info"; fail=1 ;;
esac

# Function addresses below 4 GB: without them no indirect call target is ever cached (runtime/guest/arm64_guest.h).
if readelf -h "$bin" | grep -q 'Type:.*EXEC'; then echo "OK: fixed-address executable"
else echo "FAIL: position-independent executable, link with -no-pie"; fail=1; fi

objdump_bin=aarch64-linux-gnu-objdump
command -v "$objdump_bin" >/dev/null 2>&1 || objdump_bin=objdump

# Every GLIBC_<major>.<minor> version named in the dynamic symbol table (imports and their version needs).
versions=$("$objdump_bin" -T "$bin" | grep -oE 'GLIBC_[0-9]+\.[0-9]+' | sort -uV)
newer=""
for v in $versions; do
    minor=${v#GLIBC_2.}
    case "$minor" in
        ''|*[!0-9]*) newer="$newer $v"; continue ;;
    esac
    if [ "$minor" -gt "$ceiling_minor" ]; then
        newer="$newer $v"
    fi
done

if [ -n "$newer" ]; then
    echo "FAIL: symbols newer than GLIBC_2.$ceiling_minor:$newer"
    "$objdump_bin" -T "$bin" | grep -E 'GLIBC_2\.(3[6-9]|[4-9][0-9])' | head -20
    fail=1
else
    echo "OK: highest GLIBC symbol version: $(printf '%s\n' $versions | tail -n 1)"
fi

if [ "$fail" -eq 0 ]; then
    echo "PASS: $bin"
else
    echo "FAIL: $bin"
fi
exit "$fail"
