#!/bin/sh
set -eu

BIN=${1:-build/dustc-bootstrap}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
XC=${XC:-aarch64-linux-gnu-gcc}
TMP="$ROOT/build/cross-freestanding-audit"
mkdir -p "$TMP"

if [ ! -x "$BIN" ]; then
    echo "check-cross-freestanding: $BIN missing; run make CC=cc bootstrap first" >&2
    exit 1
fi
if ! command -v "$XC" >/dev/null 2>&1; then
    echo "check-cross-freestanding: SKIP ($XC unavailable)"
    exit 0
fi
if ! command -v file >/dev/null 2>&1; then
    echo "check-cross-freestanding: SKIP (file unavailable)"
    exit 0
fi

"$BIN" emit "$ROOT/examples/hello.dust" --profile core > "$TMP/probe.c"

if ! "$XC" -std=c11 -ffreestanding -Wall -Wextra -Werror -Wno-unused-function \
    -c "$TMP/probe.c" -o "$TMP/probe.o" 2>"$TMP/cc.err"; then
    echo "check-cross-freestanding: FAIL aarch64 freestanding object compile failed" >&2
    cat "$TMP/cc.err" >&2
    exit 1
fi

if ! "$XC" -ffreestanding -nostdlib -static -Wl,-Ttext=0x80000 \
    "$TMP/probe.o" "$ROOT/tests/freestanding/core_hooks_a64.c" \
    -o "$TMP/probe.elf" 2>"$TMP/link.err"; then
    echo "check-cross-freestanding: FAIL aarch64 freestanding link failed" >&2
    cat "$TMP/link.err" >&2
    exit 1
fi

KIND=$(file -b "$TMP/probe.elf")
case "$KIND" in
    *aarch64*|*ARM*) ;;
    *)
        echo "check-cross-freestanding: FAIL linked ELF is not aarch64: $KIND" >&2
        exit 1
        ;;
esac

# All dust_rt_* hooks are satisfied by the stub file; any remaining undefined
# symbol would be a hidden libc/OS dependency.
if nm -u "$TMP/probe.elf" 2>/dev/null | grep -v '^$' | grep -q .; then
    echo "check-cross-freestanding: FAIL undefined non-runtime symbols in aarch64 ELF:" >&2
    nm -u "$TMP/probe.elf" 2>/dev/null >&2
    exit 1
fi

echo "check-cross-freestanding: PASS (aarch64 freestanding ELF links from CORE Dust)"
