#!/bin/sh
set -eu

BIN=${1:?usage: run.sh path/to/dustc-bootstrap}
case "$BIN" in
    /*) ;;
    *) BIN=$(CDPATH= cd -- "$(dirname -- "$BIN")" && pwd)/$(basename -- "$BIN") ;;
esac
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/build/tests/cli"
mkdir -p "$OUT"
pass=0
fail=0

check_exit() {
    expected=$1
    shift
    set +e
    "$@" >"$OUT/stdout" 2>"$OUT/stderr"
    actual=$?
    set -e
    if [ "$actual" -ne "$expected" ]; then
        echo "CLI FAIL: expected exit $expected, got $actual: $*" >&2
        sed 's/^/  /' "$OUT/stderr" >&2
        fail=$((fail + 1))
    else
        pass=$((pass + 1))
    fi
}

check_grep() {
    file=$1
    pattern=$2
    if grep -q "$pattern" "$file"; then
        pass=$((pass + 1))
    else
        echo "CLI FAIL: expected '$pattern' in $file" >&2
        sed 's/^/  /' "$file" >&2 || true
        fail=$((fail + 1))
    fi
}

check_not_grep() {
    file=$1
    pattern=$2
    if grep -qE "$pattern" "$file"; then
        echo "CLI FAIL: unexpected '$pattern' in $file" >&2
        sed 's/^/  /' "$file" >&2 || true
        fail=$((fail + 1))
    else
        pass=$((pass + 1))
    fi
}

check_exit 0 "$BIN" --version
check_grep "$OUT/stdout" "dustc-bootstrap $(cat "$ROOT/VERSION")"
check_exit 0 "$BIN" --help
check_grep "$OUT/stdout" 'native executable'
check_exit 0 "$BIN" lex "$ROOT/examples/hello.dust"
check_grep "$OUT/stdout" 'kw_fn'
check_exit 0 "$BIN" parse "$ROOT/examples/hello.dust"
check_grep "$OUT/stdout" 'fn add'
check_exit 0 "$BIN" check "$ROOT/examples/hello.dust"
check_exit 0 "$BIN" hir "$ROOT/examples/hello.dust"
check_grep "$OUT/stdout" 'hir-program'
check_exit 0 "$BIN" dir "$ROOT/examples/hello.dust"
check_grep "$OUT/stdout" 'dir-program'
check_grep "$OUT/stdout" 'traps=overflow'
# S11-T01b1: provisional effect declaration parse slice (no runtime claim).
check_exit 0 "$BIN" parse "$ROOT/tests/cli/fixtures/effect_ok.dust"
check_grep "$OUT/stdout" 'effect IO'
check_grep "$OUT/stdout" 'effect FS'
check_exit 0 "$BIN" check "$ROOT/tests/cli/fixtures/effect_ok.dust"
check_exit 0 "$BIN" build "$ROOT/tests/cli/fixtures/effect_ok.dust" -o "$OUT/effect_ok"
check_exit 0 "$OUT/effect_ok"
check_exit 1 "$BIN" parse "$ROOT/tests/cli/fixtures/effect_missing_semicolon.dust"
check_grep "$OUT/stderr" 'E2001'
check_exit 1 "$BIN" parse "$ROOT/tests/cli/fixtures/effect_pub.dust"
check_grep "$OUT/stderr" 'E2004'
check_exit 1 "$BIN" dir "$ROOT/tests/cli/fixtures/malformed_syntax.dust"
check_grep "$OUT/stderr" 'E2001'
check_exit 0 "$BIN" emit "$ROOT/examples/hello.dust"
check_grep "$OUT/stdout" 'static inline _Noreturn void dust_rt_trap'
check_exit 0 "$BIN" emit "$ROOT/examples/hello.dust" --profile core
check_grep "$OUT/stdout" 'Profile: core'
check_not_grep "$OUT/stdout" '\b(printf|fprintf|fputs|fwrite|malloc|calloc|realloc|free|exit|abort|memcpy|memset|strlen)\b'
check_exit 0 "$BIN" emit "$ROOT/examples/hello.dust" --profile alloc
check_grep "$OUT/stdout" 'Profile: alloc'
check_grep "$OUT/stdout" 'extern void \*dust_rt_alloc(size_t size);'
check_grep "$OUT/stdout" 'dust_rt_grow_cap'
check_not_grep "$OUT/stdout" '\b(printf|fprintf|fputs|fwrite|malloc|calloc|realloc|free|exit|abort|memcpy|memset|strlen)\b'
check_exit 1 "$BIN" emit "$ROOT/tests/e2e/buffers.dust" --profile core
check_grep "$OUT/stderr" 'E9003'
check_exit 2 "$BIN" emit "$ROOT/examples/hello.dust" --profile bogus
check_exit 2 "$BIN" emit
check_exit 0 "$BIN" build "$ROOT/examples/hello.dust" -o "$OUT/hello"
test -x "$OUT/hello"
test -f "$OUT/hello.c"
set +e
"$OUT/hello" >"$OUT/hello.stdout" 2>"$OUT/hello.stderr"
hello_rc=$?
set -e
if [ "$hello_rc" -eq 0 ] && grep -q 'hello from Dust' "$OUT/hello.stdout"; then
    pass=$((pass + 1))
else
    echo "CLI FAIL: built executable output/exit mismatch" >&2
    fail=$((fail + 1))
fi
check_exit 2 "$BIN" --no-such-option
check_exit 2 "$BIN" lex
check_exit 2 "$BIN" dir
check_exit 2 "$BIN" "$ROOT/examples/hello.dust"
check_exit 1 "$BIN" lex "$ROOT/tests/cli/fixtures/missing.dust"
check_grep "$OUT/stderr" 'E0001'
check_exit 1 "$BIN" lex "$ROOT/tests/cli/fixtures/invalid_utf8.dust"
check_grep "$OUT/stderr" 'E0002'
check_exit 1 "$BIN" lex "$ROOT/tests/cli/fixtures/malformed_number.dust"
check_grep "$OUT/stderr" 'E1004'
check_exit 1 "$BIN" parse "$ROOT/tests/cli/fixtures/malformed_syntax.dust"
check_grep "$OUT/stderr" 'E2001'
artifact="$OUT/no_artifact_$$"
check_exit 1 "$BIN" build "$ROOT/tests/cli/fixtures/malformed_syntax.dust" -o "$artifact"
test ! -e "$artifact"
test ! -e "$artifact.c"
payload_artifact="$OUT/bad_payload_$$"
check_exit 1 "$BIN" check "$ROOT/tests/cli/fixtures/enum_payload_arity.dust"
check_grep "$OUT/stderr" 'E3011'
check_exit 1 "$BIN" build "$ROOT/tests/cli/fixtures/enum_payload_arity.dust" -o "$payload_artifact"
test ! -e "$payload_artifact"
test ! -e "$payload_artifact.c"
check_exit 1 "$BIN" check "$ROOT/tests/cli/fixtures/fs_without_cap.dust"
check_grep "$OUT/stderr" 'E3006'
check_exit 1 "$BIN" emit "$ROOT/tests/e2e/host_io.dust" --profile core
check_grep "$OUT/stderr" 'E9003'
check_exit 1 "$BIN" emit "$ROOT/tests/e2e/host_io.dust" --profile alloc
check_grep "$OUT/stderr" 'E9003'
check_exit 1 "$BIN" emit "$ROOT/tests/e2e/fs_read.dust" --profile core
check_grep "$OUT/stderr" 'E9003'
ffi_bad_artifact="$OUT/ffi_bad_$$"
check_exit 0 "$BIN" check "$ROOT/tests/e2e/ffi.dust"
check_exit 1 "$BIN" check "$ROOT/tests/cli/fixtures/ffi_unknown.dust"
check_grep "$OUT/stderr" 'E3025'
check_exit 1 "$BIN" check "$ROOT/tests/cli/fixtures/ffi_abi_mismatch.dust"
check_grep "$OUT/stderr" 'E3025'
check_exit 1 "$BIN" build "$ROOT/tests/cli/fixtures/ffi_unknown.dust" -o "$ffi_bad_artifact"
test ! -e "$ffi_bad_artifact"
test ! -e "$ffi_bad_artifact.c"
check_exit 2 "$BIN" build
check_exit 2 "$BIN" build "$ROOT/examples/hello.dust" -o
missing_cc_out="$OUT/missing_cc_$$"
set +e
DUST_CC="$OUT/definitely-not-a-compiler" "$BIN" build "$ROOT/examples/hello.dust" -o "$missing_cc_out" >"$OUT/stdout" 2>"$OUT/stderr"
missing_cc_rc=$?
set -e
if [ "$missing_cc_rc" -eq 5 ] && [ ! -e "$missing_cc_out" ] && grep -q 'E4003' "$OUT/stderr"; then
    pass=$((pass + 1))
else
    echo "CLI FAIL: missing compiler path did not fail with exit 5/E4003/no artifact" >&2
    fail=$((fail + 1))
fi

# S14-T04: run forwards program arguments; test/create are honest projects.
check_exit 0 "$BIN" run "$ROOT/tests/e2e/argv.dust" alpha
check_grep "$OUT/stdout" '^2$'
check_grep "$OUT/stdout" '^alpha$'
proj_parent="$OUT/projects_$$"
mkdir -p "$proj_parent"
proj_ok=1
( cd "$proj_parent" && "$BIN" create demo >"$proj_parent/create.out" 2>"$proj_parent/create.err" ) || proj_ok=0
[ -f "$proj_parent/demo/src/main.dust" ] || proj_ok=0
[ -f "$proj_parent/demo/dust.toml" ] || proj_ok=0
( cd "$proj_parent" && "$BIN" run demo/src/main.dust >"$proj_parent/run.out" 2>"$proj_parent/run.err" ) || proj_ok=0
( cd "$proj_parent" && "$BIN" test demo/tests >"$proj_parent/test.out" 2>"$proj_parent/test.err" ) || proj_ok=0
grep -q 'hello from demo' "$proj_parent/run.out" || proj_ok=0
grep -q '1 passed, 0 failed' "$proj_parent/test.out" || proj_ok=0
if [ "$proj_ok" -eq 1 ]; then
    pass=$((pass + 1))
else
    echo "CLI FAIL: create/run/test project workflow" >&2
    fail=$((fail + 1))
fi
set +e
( cd "$proj_parent" && "$BIN" create demo >"$proj_parent/twice.out" 2>"$proj_parent/twice.err" )
twice_rc=$?
set -e
if [ "$twice_rc" -eq 4 ] && grep -q 'refusing' "$proj_parent/twice.err"; then
    pass=$((pass + 1))
else
    echo "CLI FAIL: create must refuse to overwrite an existing project" >&2
    fail=$((fail + 1))
fi

# S14-T02: manifest parser + local resolver (offline; no registry access).
manifest_ok="$ROOT/tests/cli/fixtures/manifest_ok/dust.toml"
check_exit 0 "$BIN" manifest "$manifest_ok"
check_grep "$OUT/stdout" '^name=demo_app$'
check_grep "$OUT/stdout" '^edition=2026$'
check_grep "$OUT/stdout" '^profile=alloc$'
check_grep "$OUT/stdout" '^main=src/main.dust$'
check_grep "$OUT/stdout" '^main_resolved=.*manifest_ok/src/main.dust$'
check_grep "$OUT/stdout" '^tests=2$'
check_grep "$OUT/stdout" '^test\[1\]=tests/b.dust$'
check_exit 0 "$BIN" manifest "$ROOT/tests/cli/fixtures/manifest_minimal/dust.toml"
check_grep "$OUT/stdout" '^profile=host$'
check_grep "$OUT/stdout" '^edition=$'
check_grep "$OUT/stdout" '^tests=0$'
check_exit 0 "$BIN" manifest "$ROOT/tests/cli/fixtures/manifest_unknown/dust.toml"
check_grep "$OUT/stdout" '^name=unknowns_ok$'
for manifest_bad in bad_name missing_version bad_profile absolute dotdot \
                     dup_key bad_escape array_bad no_section; do
    check_exit 1 "$BIN" manifest "$ROOT/tests/cli/fixtures/manifest_$manifest_bad/dust.toml"
    check_grep "$OUT/stderr" 'E4101'
done
check_exit 1 "$BIN" manifest "$ROOT/tests/cli/fixtures/missing_manifest.toml"
check_grep "$OUT/stderr" 'E4102'
check_exit 2 "$BIN" manifest
check_exit 0 "$BIN" manifest "$proj_parent/demo/dust.toml"
check_grep "$OUT/stdout" '^name=demo$'
check_grep "$OUT/stdout" '^profile=host$'
check_grep "$OUT/stdout" '^tests=1$'

# S15-T01: formatter prints canonical output, is idempotent, and re-checks.
fmt_dir="$OUT/fmt_$$"
mkdir -p "$fmt_dir"
printf 'fn main()->i32{// c\nlet x:i32=1;return x;}\n' > "$fmt_dir/in.dust"
check_exit 0 "$BIN" format "$fmt_dir/in.dust"
cp "$OUT/stdout" "$fmt_dir/once.dust"
check_exit 0 "$BIN" format "$fmt_dir/once.dust"
if cmp -s "$fmt_dir/once.dust" "$OUT/stdout"; then
    pass=$((pass + 1))
else
    echo "CLI FAIL: format is not idempotent" >&2
    fail=$((fail + 1))
fi
check_grep "$OUT/stdout" '^    // c$'
check_exit 0 "$BIN" format --write "$fmt_dir/in.dust"
if cmp -s "$fmt_dir/in.dust" "$fmt_dir/once.dust"; then
    pass=$((pass + 1))
else
    echo "CLI FAIL: format --write did not rewrite canonically" >&2
    fail=$((fail + 1))
fi
check_exit 0 "$BIN" check "$fmt_dir/in.dust"
check_exit 2 "$BIN" format

# S14-T03: offline/vendor policy guard must pass clean input and reject network
# fetchers and package-manager installs (positive + negative self-tests).
offline_dir="$OUT/offline"
mkdir -p "$offline_dir"
printf 'echo ok\n' >"$offline_dir/clean.sh"
# Build the probe text without embedding the forbidden words in this script,
# so the offline scanner does not flag its own test data.
printf '%s %s\n' 'cur''l' 'https://example.invalid/x' >"$offline_dir/curl_probe.sh"
printf '%s %s\n' 'np''m' 'install x' >"$offline_dir/npm_probe.sh"
check_exit 0 "$ROOT/scripts/check-offline.sh" --scan-file "$offline_dir/clean.sh"
check_exit 7 "$ROOT/scripts/check-offline.sh" --scan-file "$offline_dir/curl_probe.sh"
check_exit 7 "$ROOT/scripts/check-offline.sh" --scan-file "$offline_dir/npm_probe.sh"

test ! -e "$ROOT/build/out"
if [ "$fail" -ne 0 ]; then
    echo "CLI suite: $fail failed, $pass passed" >&2
    exit 1
fi
echo "CLI suite: $pass checks passed"
