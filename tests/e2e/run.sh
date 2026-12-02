#!/bin/sh
set -eu

BIN=${1:?usage: run.sh path/to/dustc-bootstrap}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/build/tests/e2e"
mkdir -p "$OUT"
pass=0
fail=0

fail_case() {
    echo "E2E FAIL: $*" >&2
    fail=$((fail + 1))
}

build_case() {
    src=$1
    out=$2
    if "$BIN" build "$src" -o "$out" >"$OUT/build.stdout" 2>"$OUT/build.stderr"; then
        pass=$((pass + 1))
    else
        fail_case "build failed for $src"
        sed 's/^/  /' "$OUT/build.stderr" >&2 || true
        return 1
    fi
    if [ -x "$out" ] && [ -f "$out.c" ]; then
        pass=$((pass + 1))
    else
        fail_case "missing executable or retained C for $src"
        return 1
    fi
    return 0
}

run_ok() {
    src=$1
    name=$2
    expected=$3
    out="$OUT/$name"
    [ -f "$src" ] || return 0
    build_case "$src" "$out" || return 0
    set +e
    "$out" >"$OUT/$name.stdout" 2>"$OUT/$name.stderr"
    rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        fail_case "$name exited $rc, expected 0"
    else
        pass=$((pass + 1))
    fi
    expected_file="$OUT/$name.expected"
    printf '%s' "$expected" >"$expected_file"
    if cmp -s "$expected_file" "$OUT/$name.stdout"; then
        pass=$((pass + 1))
    else
        fail_case "$name stdout mismatch"
        printf '  expected: |'; cat "$expected_file"; printf '|\n' >&2
        printf '  actual:   |'; cat "$OUT/$name.stdout"; printf '|\n' >&2
    fi
}

run_trap() {
    src=$1
    name=$2
    needle=$3
    out="$OUT/$name"
    build_case "$src" "$out" || return 0
    set +e
    "$out" >"$OUT/$name.stdout" 2>"$OUT/$name.stderr"
    rc=$?
    set -e
    if [ "$rc" -ne 101 ]; then
        fail_case "$name exited $rc, expected trap exit 101"
    else
        pass=$((pass + 1))
    fi
    if grep -q "$needle" "$OUT/$name.stderr"; then
        pass=$((pass + 1))
    else
        fail_case "$name stderr missing '$needle'"
        sed 's/^/  /' "$OUT/$name.stderr" >&2 || true
    fi
}

run_exitcode() {
    src=$1
    name=$2
    expected=$3
    out="$OUT/$name"
    build_case "$src" "$out" || return 0
    set +e
    "$out" >"$OUT/$name.stdout" 2>"$OUT/$name.stderr"
    rc=$?
    set -e
    if [ "$rc" -eq "$expected" ]; then
        pass=$((pass + 1))
    else
        fail_case "$name exited $rc, expected $expected"
    fi
}

run_ok "$ROOT/examples/hello.dust" hello 'hello from Dust
45
'
run_ok "$ROOT/tests/e2e/arithmetic.dust" arithmetic '14
6
2
32
8
-7
true
32
'
run_ok "$ROOT/tests/e2e/casts.dust" casts '200
-1
255
65535
300
1000
'
run_ok "$ROOT/tests/e2e/types.dust" types 'true
true
true
true
true
true
true
true
'
run_ok "$ROOT/tests/e2e/strings.dust" strings 'tab:	quote:"slash:\
'
run_ok "$ROOT/tests/e2e/unitmain.dust" unitmain 'unit main
'
run_ok "$ROOT/tests/e2e/consts.dust" consts '42
'
run_ok "$ROOT/tests/e2e/bitwise.dust" bitwise '2
7
5
16
8
2
-1
'
run_ok "$ROOT/tests/e2e/strparam.dust" strparam 'string through a function
'
run_ok "$ROOT/tests/e2e/control.dust" control '012
ok
loop-once
'
run_ok "$ROOT/tests/e2e/loop_control.dust" loop_control '13
three
'
run_ok "$ROOT/tests/e2e/scope.dust" scope '2
1
9
'
run_ok "$ROOT/tests/e2e/arrays.dust" arrays '60
17
15
true
true
12
'
run_ok "$ROOT/tests/e2e/slices.dust" slices '20
40
90
30
70
50
'
run_ok "$ROOT/tests/e2e/structs.dust" structs '42
40
5
true
'
run_ok "$ROOT/tests/e2e/enums.dust" enums '1
3
2
11
'
run_ok "$ROOT/tests/e2e/enum_payloads.dust" enum_payloads '0
27
12
11
9
7
hello1
n=52
'
run_ok "$ROOT/tests/e2e/results.dust" results '11
'
run_exitcode "$ROOT/tests/e2e/results_error.dust" results_error 7
run_trap "$ROOT/tests/e2e/array_bounds.dust" array_bounds 'index out of bounds'
run_trap "$ROOT/tests/e2e/array_negative_index.dust" array_negative_index 'index out of bounds'
run_exitcode "$ROOT/tests/e2e/exitcode.dust" exitcode 7
run_trap "$ROOT/tests/e2e/overflow.dust" overflow 'integer overflow'
run_trap "$ROOT/tests/e2e/divzero.dust" divzero 'division by zero'
run_trap "$ROOT/tests/e2e/cast_overflow.dust" cast_overflow 'integer overflow'
run_trap "$ROOT/tests/e2e/slice_bounds.dust" slice_bounds 'slice range out of bounds'
run_trap "$ROOT/tests/e2e/slice_index.dust" slice_index 'slice index out of bounds'
run_ok "$ROOT/tests/e2e/buffers.dust" buffers '0
20
65
84
ABCDEFGHIJKLMNOPQRST
'
run_ok "$ROOT/tests/e2e/own_buf.dust" own_buf '66
'
run_ok "$ROOT/tests/e2e/drop_order.dust" drop_order '66
67
'
run_ok "$ROOT/tests/e2e/handle.dust" handle '7
'
run_trap "$ROOT/tests/e2e/buffer_bounds.dust" buffer_bounds 'buffer index out of bounds'

run_ok "$ROOT/tests/e2e/host_io.dust" host_io '1
|
0
cap-file
0
'

# S19-T03a: audited read-to-buffer host boundary.
run_ok "$ROOT/tests/e2e/fs_read.dust" fs_read '0
false
11
alpha
beta
|
true
'

# S09-T04: extern C ABI import, linked against a host C fixture.
if "$BIN" emit "$ROOT/tests/e2e/ffi.dust" >"$OUT/ffi.c" 2>"$OUT/ffi.emit.stderr"; then
    pass=$((pass + 1))
    if grep -q 'extern int32_t c_add(int32_t, int32_t);' "$OUT/ffi.c"; then
        pass=$((pass + 1))
    else
        fail_case "emitted C lacks the audited extern prototype for c_add"
    fi
    if "${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror             -o "$OUT/ffi" "$OUT/ffi.c" "$ROOT/tests/e2e/ffi_host.c"             >"$OUT/ffi.cc.stdout" 2>"$OUT/ffi.cc.stderr"; then
        pass=$((pass + 1))
        set +e
        "$OUT/ffi" >"$OUT/ffi.stdout" 2>"$OUT/ffi.stderr"
        ffi_rc=$?
        set -e
        if [ "$ffi_rc" -eq 0 ]; then
            pass=$((pass + 1))
        else
            fail_case "ffi executable exited $ffi_rc, expected 0"
        fi
        printf '42\n7\n4\n' >"$OUT/ffi.expected"
        if cmp -s "$OUT/ffi.expected" "$OUT/ffi.stdout"; then
            pass=$((pass + 1))
        else
            fail_case "ffi stdout mismatch"
            sed 's/^/  /' "$OUT/ffi.stdout" >&2 || true
        fi
    else
        fail_case "native link/compile of FFI program failed"
        sed 's/^/  /' "$OUT/ffi.cc.stderr" >&2 || true
    fi
else
    fail_case "emit failed for FFI program"
    sed 's/^/  /' "$OUT/ffi.emit.stderr" >&2 || true
fi

# S09-T04b: C-callable Dust exports (`export fn`) via `emit --lib`.
if "$BIN" emit "$ROOT/tests/e2e/export.dust" --lib >"$OUT/export.c" 2>"$OUT/export.emit.stderr"; then
    pass=$((pass + 1))
    if grep -q '^int32_t demo_mul(' "$OUT/export.c"; then
        pass=$((pass + 1))
    else
        fail_case "exported wrapper demo_mul missing"
    fi
    if grep -q '^int64_t demo_scale(' "$OUT/export.c"; then
        pass=$((pass + 1))
    else
        fail_case "exported wrapper demo_scale missing"
    fi
    if grep -q '^static int32_t dust_fn_export__helper(' "$OUT/export.c"; then
        pass=$((pass + 1))
    else
        fail_case "non-exported helper must stay static"
    fi
    if grep -q '^int main' "$OUT/export.c"; then
        fail_case "--lib must not emit a C main"
    else
        pass=$((pass + 1))
    fi
    if "${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -o "$OUT/export"         "$OUT/export.c" "$ROOT/tests/e2e/export_host.c"         >"$OUT/export.cc.stdout" 2>"$OUT/export.cc.stderr"; then
        pass=$((pass + 1))
        set +e
        "$OUT/export" >"$OUT/export.stdout" 2>"$OUT/export.stderr"
        export_rc=$?
        set -e
        if [ "$export_rc" -eq 0 ]; then
            pass=$((pass + 1))
        else
            fail_case "export executable exited $export_rc, expected 0"
        fi
        printf '49\n15\n' >"$OUT/export.expected"
        if cmp -s "$OUT/export.expected" "$OUT/export.stdout"; then
            pass=$((pass + 1))
        else
            fail_case "export stdout mismatch"
            sed 's/^/  /' "$OUT/export.stdout" >&2 || true
        fi
    else
        fail_case "native compile/link of exported library failed"
        sed 's/^/  /' "$OUT/export.cc.stderr" >&2 || true
    fi
else
    fail_case "emit --lib failed for export program"
fi

set +e
"$BIN" check "$ROOT/tests/e2e/export_bad_abi.dust" >"$OUT/export_bad.stdout" 2>"$OUT/export_bad.stderr"
export_bad_rc=$?
set -e
if [ "$export_bad_rc" -eq 1 ] && grep -q 'E3026' "$OUT/export_bad.stderr"; then
    pass=$((pass + 1))
else
    fail_case "non-scalar export must fail with E3026 (rc=$export_bad_rc)"
fi

# Deterministic generated C and no foreign runtime references.
build_case "$ROOT/tests/e2e/arrays.dust" "$OUT/determinism_a" || true
build_case "$ROOT/tests/e2e/arrays.dust" "$OUT/determinism_b" || true
if cmp -s "$OUT/determinism_a.c" "$OUT/determinism_b.c"; then
    pass=$((pass + 1))
else
    fail_case "generated C is not deterministic"
fi
foreign='ca''rgo|cranelift|do''tnet|ru''st'
if grep -Eiq "$foreign" "$OUT/hello.c"; then
    fail_case "generated C contains a prohibited foreign-runtime reference"
else
    pass=$((pass + 1))
fi
if command -v ldd >/dev/null 2>&1; then
    if ldd "$OUT/hello" 2>/dev/null | grep -Eiq "$foreign|coreclr"; then
        fail_case "native executable links a prohibited runtime"
    else
        pass=$((pass + 1))
    fi
fi


# S19-T02b7: multi-file modules (positive).
run_ok "$ROOT/tests/e2e/modules/main_add.dust" modules_add '5
'
run_ok "$ROOT/tests/e2e/modules/main_nested.dust" modules_nested '7
'

# S19-T02b7f: negative module cases must fail with a stable code and no artifact.
module_negative() {
    name=$1
    src=$2
    code=$3
    out="$OUT/$name"
    rm -f "$out" "$out.c"
    set +e
    "$BIN" build "$src" -o "$out" >"$OUT/$name.stdout" 2>"$OUT/$name.stderr"
    rc=$?
    set -e
    if [ "$rc" -eq 0 ]; then
        fail_case "$name unexpectedly compiled"
    else
        pass=$((pass + 1))
    fi
    if grep -q "$code" "$OUT/$name.stderr"; then
        pass=$((pass + 1))
    else
        fail_case "$name missing diagnostic $code"
        sed 's/^/  /' "$OUT/$name.stderr" >&2 || true
    fi
    if [ -e "$out" ] || [ -e "$out.c" ]; then
        fail_case "$name produced an artifact despite failure"
    else
        pass=$((pass + 1))
    fi
}
module_negative modules_private "$ROOT/tests/e2e/modules/main_bad_private.dust" E3030
module_negative modules_cycle "$ROOT/tests/e2e/modules/cycle_a.dust" E3032
module_negative modules_missing "$ROOT/tests/e2e/modules/main_missing.dust" E3031
module_negative modules_dup "$ROOT/tests/e2e/modules/main_dup.dust" E3033
module_negative modules_exportmain "$ROOT/tests/e2e/modules/main_exportmain.dust" E3018
# S06 linear values: unconsumed linear Handle must fail with E3040 and no artifact.
module_negative linear_missing "$ROOT/tests/e2e/linear_missing.dust" E3040

if [ "$fail" -ne 0 ]; then
    echo "E2E suite: $fail failed, $pass passed" >&2
    exit 1
fi
echo "E2E suite: $pass checks passed"
