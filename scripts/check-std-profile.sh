#!/bin/sh
set -eu

BIN=${1:-build/dustc-bootstrap}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CC=${CC:-cc}
TMP="$ROOT/build/std-audit"
mkdir -p "$TMP"

if [ ! -x "$BIN" ]; then
    echo "check-std-profile: $BIN missing; run make CC=cc bootstrap first" >&2
    exit 1
fi

"$BIN" emit "$ROOT/examples/hello.dust" --profile std > "$TMP/std.c"
"$BIN" emit "$ROOT/examples/hello.dust" --profile core > "$TMP/core.c"

if ! grep -q 'Profile: std (libc standard library)' "$TMP/std.c"; then
    echo "check-std-profile: FAIL std profile marker missing" >&2
    exit 1
fi
if grep -q 'Profile: core' "$TMP/std.c"; then
    echo "check-std-profile: FAIL std profile emitted as core" >&2
    exit 1
fi
if ! grep -q '#include <stdio.h>' "$TMP/std.c"; then
    echo "check-std-profile: FAIL std profile does not provide libc stdio" >&2
    exit 1
fi
if ! "$CC" -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function \
    "$TMP/std.c" -o "$TMP/std" 2>"$TMP/cc.err"; then
    echo "check-std-profile: FAIL std profile link failed" >&2
    cat "$TMP/cc.err" >&2
    exit 1
fi

OUT=$("$TMP/std")
EXPECTED=$(printf 'hello from Dust\n45')
if [ "$OUT" != "$EXPECTED" ]; then
    echo "check-std-profile: FAIL std profile output mismatch" >&2
    printf '%s\n' "$OUT" >&2
    exit 1
fi

echo "check-std-profile: PASS (std profile links/runs with libc; distinct from core/alloc)"
