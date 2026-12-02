#!/bin/sh
set -eu

BIN=${1:-build/dustc-bootstrap}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CC=${CC:-cc}
TMP="$ROOT/build/alloc-audit"
mkdir -p "$TMP"

if [ ! -x "$BIN" ]; then
    echo "check-alloc-profile: $BIN missing; run make CC=cc bootstrap first" >&2
    exit 1
fi

"$BIN" emit "$ROOT/examples/hello.dust" --profile alloc > "$TMP/probe.c"

if ! grep -q 'Profile: alloc' "$TMP/probe.c"; then
    echo "check-alloc-profile: FAIL alloc profile marker missing" >&2
    exit 1
fi

# The explicit allocator interface must be declared; nothing may be implicit.
for hook in dust_rt_alloc dust_rt_realloc dust_rt_free dust_rt_grow_cap; do
    if ! grep -q "$hook" "$TMP/probe.c"; then
        echo "check-alloc-profile: FAIL missing allocator interface symbol: $hook" >&2
        exit 1
    fi
done

if grep -nE '\b(printf|fprintf|fputs|fwrite|puts|putchar|malloc|calloc|realloc|free|exit|abort|memcpy|memmove|memset|strlen|fopen|open|write|read|fork|exec|system)\b' \
    "$TMP/probe.c" > "$TMP/forbidden.txt"; then
    echo "check-alloc-profile: FAIL alloc profile references libc heap/OS symbols:" >&2
    cat "$TMP/forbidden.txt" >&2
    exit 1
fi

if ! "$CC" -std=c11 -ffreestanding -Wall -Wextra -Werror -Wno-unused-function \
    -c "$TMP/probe.c" -o "$TMP/probe.o" 2>"$TMP/cc.err"; then
    echo "check-alloc-profile: FAIL freestanding object compile failed" >&2
    cat "$TMP/cc.err" >&2
    exit 1
fi

# Link the freestanding unit against supplied hooks and run it: proves the
# alloc-profile unit is genuinely linkable/runnable by an embedding host with
# no hidden libc dependency inside the generated translation unit.
if ! "$CC" -std=c11 "$TMP/probe.o" "$ROOT/tests/runtime/alloc_hooks.c" \
    -o "$TMP/probe" 2>"$TMP/link.err"; then
    echo "check-alloc-profile: FAIL link against supplied hooks failed" >&2
    cat "$TMP/link.err" >&2
    exit 1
fi

OUT=$("$TMP/probe")
EXPECTED=$(printf 'hello from Dust\n45')
if [ "$OUT" != "$EXPECTED" ]; then
    echo "check-alloc-profile: FAIL linked probe produced unexpected output:" >&2
    printf '%s\n' "$OUT" >&2
    exit 1
fi

# Buffers must actually allocate through the explicit hooks. Emit the buffer
# E2E under ALLOC, compile freestanding, link against the hook shim, and run.
"$BIN" emit "$ROOT/tests/e2e/buffers.dust" --profile alloc > "$TMP/buf.c"
if ! grep -q 'dust_buf_push' "$TMP/buf.c"; then
    echo "check-alloc-profile: FAIL buffer helpers missing from ALLOC unit" >&2
    exit 1
fi
if grep -nE '\b(malloc|calloc|realloc|free|printf|fputs|fwrite|exit|abort|system)\b' \
    "$TMP/buf.c" > "$TMP/buf_forbidden.txt"; then
    echo "check-alloc-profile: FAIL buffer ALLOC unit references libc symbols:" >&2
    cat "$TMP/buf_forbidden.txt" >&2
    exit 1
fi
if ! "$CC" -std=c11 -ffreestanding -Wall -Wextra -Werror -Wno-unused-function \
    -c "$TMP/buf.c" -o "$TMP/buf.o" 2>"$TMP/buf_cc.err"; then
    echo "check-alloc-profile: FAIL buffer freestanding compile failed" >&2
    cat "$TMP/buf_cc.err" >&2
    exit 1
fi
if ! "$CC" -std=c11 "$TMP/buf.o" "$ROOT/tests/runtime/alloc_hooks.c" \
    -o "$TMP/buf" 2>"$TMP/buf_link.err"; then
    echo "check-alloc-profile: FAIL buffer link against hooks failed" >&2
    cat "$TMP/buf_link.err" >&2
    exit 1
fi
BUF_OUT=$("$TMP/buf")
BUF_EXPECTED=$(printf '0\n20\n65\n84\nABCDEFGHIJKLMNOPQRST')
if [ "$BUF_OUT" != "$BUF_EXPECTED" ]; then
    echo "check-alloc-profile: FAIL buffer probe output mismatch" >&2
    printf '%s\n' "$BUF_OUT" >&2
    exit 1
fi

echo "check-alloc-profile: PASS (explicit allocator interface; freestanding; buffers allocate via hooks; links+runs)"
