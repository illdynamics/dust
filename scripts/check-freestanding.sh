#!/bin/sh
set -eu

BIN=${1:-build/dustc-bootstrap}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CC=${CC:-cc}
TMP="$ROOT/build/freestanding-audit"
mkdir -p "$TMP"

if [ ! -x "$BIN" ]; then
    echo "check-freestanding: $BIN missing; run make CC=cc bootstrap first" >&2
    exit 1
fi
if ! command -v nm >/dev/null 2>&1; then
    echo "check-freestanding: SKIP (nm unavailable for linked-symbol audit)"
    exit 0
fi

"$BIN" emit "$ROOT/examples/hello.dust" --profile core > "$TMP/probe.c"

if grep -nE '\b(printf|fprintf|fputs|fwrite|puts|putchar|malloc|calloc|realloc|free|exit|abort|memcpy|memmove|memset|strlen|fopen|open|write|read|fork|exec|system)\b' \
    "$TMP/probe.c" > "$TMP/forbidden.txt"; then
    echo "check-freestanding: FAIL CORE unit references libc heap/OS symbols:" >&2
    cat "$TMP/forbidden.txt" >&2
    exit 1
fi

if ! "$CC" -std=c11 -ffreestanding -Wall -Wextra -Werror -Wno-unused-function \
    -c "$TMP/probe.c" -o "$TMP/probe.o" 2>"$TMP/cc.err"; then
    echo "check-freestanding: FAIL freestanding object compile failed" >&2
    cat "$TMP/cc.err" >&2
    exit 1
fi

nm -u "$TMP/probe.o" > "$TMP/undefined.txt"
bad=$(awk '$1 == "U" && $2 !~ /^dust_rt_/ { print $2 }' "$TMP/undefined.txt")
if [ -n "$bad" ]; then
    echo "check-freestanding: FAIL non-runtime undefined symbols in CORE object:" >&2
    printf '%s\n' "$bad" >&2
    exit 1
fi
for hook in dust_rt_print_i32 dust_rt_print_str dust_rt_trap; do
    if ! grep -q "U $hook" "$TMP/undefined.txt"; then
        echo "check-freestanding: FAIL expected runtime hook missing: $hook" >&2
        cat "$TMP/undefined.txt" >&2
        exit 1
    fi
done

if ! "$CC" -std=c11 "$TMP/probe.o" "$ROOT/tests/freestanding/core_hooks.c" \
    -o "$TMP/probe" 2>"$TMP/link.err"; then
    echo "check-freestanding: FAIL link against CORE hooks failed" >&2
    cat "$TMP/link.err" >&2
    exit 1
fi

OUT=$("$TMP/probe")
EXPECTED=$(printf 'hello from Dust\n45')
if [ "$OUT" != "$EXPECTED" ]; then
    echo "check-freestanding: FAIL linked CORE probe output mismatch" >&2
    printf '%s\n' "$OUT" >&2
    exit 1
fi

echo "check-freestanding: PASS (undefined symbols are dust_rt_* only; links+runs against CORE hooks)"
