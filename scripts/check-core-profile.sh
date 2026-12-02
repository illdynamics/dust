#!/bin/sh
set -eu

BIN=${1:-build/dustc-bootstrap}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CC=${CC:-cc}
TMP="$ROOT/build/core-audit"
mkdir -p "$TMP"

if [ ! -x "$BIN" ]; then
    echo "check-core-profile: $BIN missing; run make CC=cc bootstrap first" >&2
    exit 1
fi

"$BIN" emit "$ROOT/examples/hello.dust" --profile core > "$TMP/probe.c"

if grep -nE '\b(printf|fprintf|fputs|fwrite|puts|putchar|malloc|calloc|realloc|free|exit|abort|memcpy|memmove|memset|strlen|fopen|open|write|read|fork|exec|system)\b' \
    "$TMP/probe.c" > "$TMP/forbidden.txt"; then
    echo "check-core-profile: FAIL core profile references libc heap/OS symbols:" >&2
    cat "$TMP/forbidden.txt" >&2
    exit 1
fi

if ! grep -q 'Profile: core' "$TMP/probe.c"; then
    echo "check-core-profile: FAIL core profile marker missing" >&2
    exit 1
fi

if ! "$CC" -std=c11 -ffreestanding -Wall -Wextra -Werror -Wno-unused-function \
    -c "$TMP/probe.c" -o "$TMP/probe.o" 2>"$TMP/cc.err"; then
    echo "check-core-profile: FAIL freestanding object compile failed" >&2
    cat "$TMP/cc.err" >&2
    exit 1
fi

echo "check-core-profile: PASS (core profile is freestanding-friendly; no libc heap/OS symbols)"
