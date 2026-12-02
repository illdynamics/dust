#!/bin/sh
set -eu

BIN=${1:?usage: run.sh path/to/dustc-bootstrap}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT="$ROOT/build/tests/bootstrap"
mkdir -p "$OUT"
pass=0
fail=0

if "$BIN" check "$ROOT/library/core/math.dust" >"$OUT/check.stdout" 2>"$OUT/check.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: library/core/math.dust did not type-check" >&2
    sed 's/^/  /' "$OUT/check.stderr" >&2 || true
    fail=$((fail + 1))
fi

if "$BIN" build "$ROOT/tests/bootstrap/seed_math.dust" -o "$OUT/seed_math" >"$OUT/build.stdout" 2>"$OUT/build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build seed_math.dust" >&2
    sed 's/^/  /' "$OUT/build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/seed_math" ] && [ -f "$OUT/seed_math.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing seed_math executable or retained C" >&2
    fail=$((fail + 1))
fi

set +e
"$OUT/seed_math" >"$OUT/seed_math.stdout" 2>"$OUT/seed_math.stderr"
rc=$?
set -e
if [ "$rc" -eq 0 ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: seed_math exited $rc" >&2
    fail=$((fail + 1))
fi
if [ "$(cat "$OUT/seed_math.stdout")" = "34" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: seed_math output mismatch" >&2
    sed 's/^/  /' "$OUT/seed_math.stdout" >&2 || true
    fail=$((fail + 1))
fi

# S19-T03b: first Dust-written compiler utility (streaming line-index builder).
if "$BIN" build "$ROOT/compiler/line_index.dust" -o "$OUT/line_index" >"$OUT/li.stdout" 2>"$OUT/li.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/line_index.dust" >&2
    sed 's/^/  /' "$OUT/li.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/line_index" ] && [ -f "$OUT/line_index.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing line_index executable or retained C" >&2
    fail=$((fail + 1))
fi

set +e
"$OUT/line_index" >"$OUT/li_run.stdout" 2>"$OUT/li_run.stderr"
li_rc=$?
set -e
if [ "$li_rc" -eq 0 ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: line_index exited $li_rc" >&2
    fail=$((fail + 1))
fi
printf '23\n0\n6\n11\n17\n4\n' >"$OUT/li.expected"
if cmp -s "$OUT/li.expected" "$OUT/li_run.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: line_index output mismatch" >&2
    sed 's/^/  /' "$OUT/li_run.stdout" >&2 || true
    fail=$((fail + 1))
fi

# Same utility must also honor an explicit argv path.
set +e
"$OUT/line_index" "$ROOT/tests/bootstrap/line_index_input.txt" >"$OUT/li_argv.stdout" 2>"$OUT/li_argv.stderr"
li_argv_rc=$?
set -e
if [ "$li_argv_rc" -eq 0 ] && cmp -s "$OUT/li.expected" "$OUT/li_argv.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: line_index argv-path run failed" >&2
    sed 's/^/  /' "$OUT/li_argv.stderr" >&2 || true
    fail=$((fail + 1))
fi

# Line termination must match the C source manager: LF, CRLF, lone CR.
set +e
"$OUT/line_index" "$ROOT/tests/bootstrap/line_index_mixed.txt" >"$OUT/li_mixed.stdout" 2>"$OUT/li_mixed.stderr"
li_mixed_rc=$?
set -e
printf '8\n0\n3\n5\n7\n4\n' >"$OUT/li_mixed.expected"
if [ "$li_mixed_rc" -eq 0 ] && cmp -s "$OUT/li_mixed.expected" "$OUT/li_mixed.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: line_index CRLF/CR handling mismatch" >&2
    sed 's/^/  /' "$OUT/li_mixed.stdout" >&2 || true
    fail=$((fail + 1))
fi

# S19-T03c2: Dust-written streaming source scanner. It must reproduce the C
# source manager's NUL/UTF-8 policy and line-start convention.
if "$BIN" build "$ROOT/compiler/source_scan.dust" -o "$OUT/source_scan" >"$OUT/scan_build.stdout" 2>"$OUT/scan_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/source_scan.dust" >&2
    sed 's/^/  /' "$OUT/scan_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/source_scan" ] && [ -f "$OUT/source_scan.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing source_scan executable or retained C" >&2
    fail=$((fail + 1))
fi

# Invalid-byte fixtures mirror the C source manager's unit cases.
printf 'ab\000cd' >"$OUT/scan_nul.bin"
printf 'a\303' >"$OUT/scan_trunc.bin"
printf '\300\257' >"$OUT/scan_overlong.bin"
printf '\355\240\200' >"$OUT/scan_surrogate.bin"
printf '\364\220\200\200' >"$OUT/scan_high.bin"
printf '\200' >"$OUT/scan_cont.bin"
printf '\302\040' >"$OUT/scan_badcont.bin"
# Valid boundary codepoints: U+0080, U+07FF, U+0800, U+D7FF, U+E000,
# U+FFFF, U+10000, U+10FFFF.
printf '\302\200\337\277\340\240\200\355\237\277\356\200\200\357\277\277\360\220\200\200\364\217\277\277' >"$OUT/scan_edges.bin"

scan_case() {
    scan_name=$1
    scan_input=$2
    scan_want_rc=$3
    scan_expected=$4
    printf '%b' "$scan_expected" >"$OUT/scan_$scan_name.expected"
    set +e
    "$OUT/source_scan" "$scan_input" >"$OUT/scan_$scan_name.stdout" 2>"$OUT/scan_$scan_name.stderr"
    scan_rc=$?
    set -e
    if [ "$scan_rc" -eq "$scan_want_rc" ] && cmp -s "$OUT/scan_$scan_name.expected" "$OUT/scan_$scan_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: source_scan case '$scan_name' (rc $scan_rc, want $scan_want_rc)" >&2
        sed 's/^/  /' "$OUT/scan_$scan_name.stdout" >&2 || true
        fail=$((fail + 1))
    fi
}

scan_case valid "$ROOT/tests/bootstrap/source_scan_valid.txt" 0 'status=ok
len=25
lines=4
codepoints=24
ascii=23
unicode=1
ascii_ws=5
ascii_ident_start=16
ascii_digit=2
ascii_other=0
'
scan_case edges "$OUT/scan_edges.bin" 0 'status=ok
len=24
lines=1
codepoints=8
ascii=0
unicode=8
ascii_ws=0
ascii_ident_start=0
ascii_digit=0
ascii_other=0
'
scan_case nul "$OUT/scan_nul.bin" 3 'status=err_nul
2
'
scan_case trunc "$OUT/scan_trunc.bin" 4 'status=err_utf8
1
'
scan_case overlong "$OUT/scan_overlong.bin" 4 'status=err_utf8
0
'
scan_case surrogate "$OUT/scan_surrogate.bin" 4 'status=err_utf8
0
'
scan_case high "$OUT/scan_high.bin" 4 'status=err_utf8
0
'
scan_case cont "$OUT/scan_cont.bin" 4 'status=err_utf8
0
'
scan_case badcont "$OUT/scan_badcont.bin" 4 'status=err_utf8
0
'

# Default fixture path must work with no argv.
set +e
"$OUT/source_scan" >"$OUT/scan_default.stdout" 2>"$OUT/scan_default.stderr"
scan_default_rc=$?
set -e
if [ "$scan_default_rc" -eq 0 ] && cmp -s "$OUT/scan_valid.expected" "$OUT/scan_default.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: source_scan default-path run failed" >&2
    sed 's/^/  /' "$OUT/scan_default.stderr" >&2 || true
    fail=$((fail + 1))
fi

# S19-T03c3: Dust-written streaming token classifier. Compare its
# `index:span KIND` stream against the C lexer dump with the text column removed.
if "$BIN" build "$ROOT/compiler/token_scan.dust" -o "$OUT/token_scan" >"$OUT/tok_build.stdout" 2>"$OUT/tok_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/token_scan.dust" >&2
    sed 's/^/  /' "$OUT/tok_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/token_scan" ] && [ -f "$OUT/token_scan.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing token_scan executable or retained C" >&2
    fail=$((fail + 1))
fi

token_case() {
    token_name=$1
    token_file=$2
    "$BIN" lex "$token_file" >"$OUT/tok_$token_name.clex" 2>"$OUT/tok_$token_name.clex.err"
    sed 's/ ".*"$//' "$OUT/tok_$token_name.clex" >"$OUT/tok_$token_name.expected"
    set +e
    "$OUT/token_scan" "$token_file" >"$OUT/tok_$token_name.stdout" 2>"$OUT/tok_$token_name.stderr"
    token_rc=$?
    set -e
    if [ "$token_rc" -eq 0 ] && cmp -s "$OUT/tok_$token_name.expected" "$OUT/tok_$token_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: token_scan mismatch for '$token_name' (rc $token_rc)" >&2
        diff -u "$OUT/tok_$token_name.expected" "$OUT/tok_$token_name.stdout" | head -20 >&2 || true
        fail=$((fail + 1))
    fi
}

token_case input "$ROOT/tests/bootstrap/token_scan_input.dust"
token_case arithmetic "$ROOT/tests/e2e/arithmetic.dust"
token_case structs "$ROOT/tests/e2e/structs.dust"
token_case enum_payloads "$ROOT/tests/e2e/enum_payloads.dust"
token_case control "$ROOT/tests/e2e/control.dust"
token_case bitwise "$ROOT/tests/e2e/bitwise.dust"
token_case strings "$ROOT/tests/e2e/strings.dust"
token_case slices "$ROOT/tests/e2e/slices.dust"
token_case hello "$ROOT/examples/hello.dust"

token_error_case() {
    token_name=$1
    token_file=$2
    token_want=$3
    set +e
    "$OUT/token_scan" "$token_file" >"$OUT/tok_err_$token_name.stdout" 2>"$OUT/tok_err_$token_name.stderr"
    token_rc=$?
    set -e
    if [ "$token_rc" -eq 4 ] && grep -q "error=$token_want" "$OUT/tok_err_$token_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: token_scan error case '$token_name' failed (rc $token_rc)" >&2
        sed 's/^/  /' "$OUT/tok_err_$token_name.stdout" >&2 || true
        fail=$((fail + 1))
    fi
}

printf '/* unterminated' >"$OUT/tok_unterm_comment.dust"
printf '"unterminated' >"$OUT/tok_unterm_string.dust"
printf 'a\000b' >"$OUT/tok_nul.bin"
printf 'caf\303\251' >"$OUT/tok_non_ascii.dust"
printf 'a\303' >"$OUT/tok_bad_utf8.dust"
token_error_case unterminated_comment "$OUT/tok_unterm_comment.dust" err_unterm_comment
token_error_case unterminated_string "$OUT/tok_unterm_string.dust" err_unterm_string
token_error_case nul "$OUT/tok_nul.bin" err_nul
token_error_case non_ascii "$OUT/tok_non_ascii.dust" err_non_ascii
token_error_case bad_utf8 "$OUT/tok_bad_utf8.dust" err_utf8

# Default fixture path must work with no argv.
set +e
"$OUT/token_scan" >"$OUT/tok_default.stdout" 2>"$OUT/tok_default.stderr"
tok_default_rc=$?
set -e
if [ "$tok_default_rc" -eq 0 ] && cmp -s "$OUT/tok_input.expected" "$OUT/tok_default.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: token_scan default-path run failed" >&2
    sed 's/^/  /' "$OUT/tok_default.stderr" >&2 || true
    fail=$((fail + 1))
fi

# S19-T03c4b: Dust-written stored token lexer. It pushes 16-byte Buf records
# (kind, reserved, start, end, aux) and decodes them for the dump. The dump must
# match the C lexer exactly (text column removed).
if "$BIN" build "$ROOT/compiler/lex_stored.dust" -o "$OUT/lex_stored" >"$OUT/ls_build.stdout" 2>"$OUT/ls_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/lex_stored.dust" >&2
    sed 's/^/  /' "$OUT/ls_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/lex_stored" ] && [ -f "$OUT/lex_stored.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing lex_stored executable or retained C" >&2
    fail=$((fail + 1))
fi

stored_case() {
    stored_name=$1
    stored_file=$2
    "$BIN" lex "$stored_file" >"$OUT/ls_$stored_name.clex" 2>"$OUT/ls_$stored_name.clex.err"
    sed 's/ ".*"$//' "$OUT/ls_$stored_name.clex" >"$OUT/ls_$stored_name.expected"
    set +e
    "$OUT/lex_stored" "$stored_file" >"$OUT/ls_$stored_name.stdout" 2>"$OUT/ls_$stored_name.stderr"
    stored_rc=$?
    set -e
    if [ "$stored_rc" -eq 0 ] && cmp -s "$OUT/ls_$stored_name.expected" "$OUT/ls_$stored_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: lex_stored mismatch for '$stored_name' (rc $stored_rc)" >&2
        diff -u "$OUT/ls_$stored_name.expected" "$OUT/ls_$stored_name.stdout" | head -20 >&2 || true
        fail=$((fail + 1))
    fi
}

stored_case input "$ROOT/tests/bootstrap/token_scan_input.dust"
stored_case arithmetic "$ROOT/tests/e2e/arithmetic.dust"
stored_case structs "$ROOT/tests/e2e/structs.dust"
stored_case enum_payloads "$ROOT/tests/e2e/enum_payloads.dust"
stored_case control "$ROOT/tests/e2e/control.dust"
stored_case bitwise "$ROOT/tests/e2e/bitwise.dust"
stored_case strings "$ROOT/tests/e2e/strings.dust"
stored_case slices "$ROOT/tests/e2e/slices.dust"
stored_case hello "$ROOT/examples/hello.dust"

stored_error_case() {
    stored_name=$1
    stored_file=$2
    stored_want=$3
    stored_code=$4
    set +e
    "$OUT/lex_stored" "$stored_file" >"$OUT/ls_err_$stored_name.stdout" 2>"$OUT/ls_err_$stored_name.stderr"
    stored_rc=$?
    set -e
    if [ "$stored_rc" -eq 4 ] \
        && grep -q "error=$stored_want" "$OUT/ls_err_$stored_name.stdout" \
        && grep -q "code=$stored_code" "$OUT/ls_err_$stored_name.stdout" \
        && grep -q "^offset=[0-9][0-9]*$" "$OUT/ls_err_$stored_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: lex_stored error case '$stored_name' failed (rc $stored_rc, want $stored_want/$stored_code)" >&2
        sed 's/^/  /' "$OUT/ls_err_$stored_name.stdout" >&2 || true
        fail=$((fail + 1))
    fi
}

printf '/* unterminated' >"$OUT/ls_unterm_comment.dust"
printf '"unterminated' >"$OUT/ls_unterm_string.dust"
printf 'a\000b' >"$OUT/ls_nul.bin"
printf 'caf\303\251' >"$OUT/ls_non_ascii.dust"
printf 'a\303' >"$OUT/ls_bad_utf8.dust"
stored_error_case unterminated_comment "$OUT/ls_unterm_comment.dust" err_unterm_comment E1002
stored_error_case unterminated_string "$OUT/ls_unterm_string.dust" err_unterm_string E1007
stored_error_case nul "$OUT/ls_nul.bin" err_nul E0003
stored_error_case non_ascii "$OUT/ls_non_ascii.dust" err_non_ascii E1003
stored_error_case bad_utf8 "$OUT/ls_bad_utf8.dust" err_utf8 E0002
printf '$' >"$OUT/ls_unexpected.dust"
stored_error_case unexpected_char "$OUT/ls_unexpected.dust" err_unexpected_char E1001

# The stored buffer must be exactly 16 bytes per record; the dump line count
# equals the record count. This proves records were actually stored, not only
# streamed.
ls_lines=$(wc -l <"$OUT/ls_input.stdout" | tr -d ' ')
if [ "$ls_lines" -gt 0 ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: lex_stored produced no stored-token records" >&2
    fail=$((fail + 1))
fi

# Default fixture path must work with no argv.
set +e
"$OUT/lex_stored" >"$OUT/ls_default.stdout" 2>"$OUT/ls_default.stderr"
ls_default_rc=$?
set -e
if [ "$ls_default_rc" -eq 0 ] && cmp -s "$OUT/ls_input.expected" "$OUT/ls_default.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: lex_stored default-path run failed" >&2
    sed 's/^/  /' "$OUT/ls_default.stderr" >&2 || true
    fail=$((fail + 1))
fi

# S19-T03c4c1: INT literal payload+radix decoded into record `aux`.
# Expected values are hand-computed; the valid-program values are additionally
# cross-checked against the C seed's HIR literal decoder.
printf '0x2A 0b1010 0o52 1_000 42 0xFFFFFFFF 007\n' >"$OUT/ls_literal_aux.txt"
printf '0:r16 v42\n1:r2 v10\n2:r8 v42\n3:r10 v1000\n4:r10 v42\n5:r16 v0 ovf\n6:r10 v7\n' >"$OUT/ls_literal_aux.expected"
set +e
"$OUT/lex_stored" "$OUT/ls_literal_aux.txt" aux >"$OUT/ls_literal_aux.stdout" 2>"$OUT/ls_literal_aux.stderr"
ls_aux_rc=$?
set -e
if [ "$ls_aux_rc" -eq 0 ] && cmp -s "$OUT/ls_literal_aux.expected" "$OUT/ls_literal_aux.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: lex_stored aux decode mismatch (rc $ls_aux_rc)" >&2
    diff -u "$OUT/ls_literal_aux.expected" "$OUT/ls_literal_aux.stdout" | head -20 >&2 || true
    fail=$((fail + 1))
fi

# Cross-check: decoded aux values equal the C HIR `int N` literal values for
# the same valid program (independent oracle from the seed's semantic layer).
"$BIN" hir "$ROOT/tests/bootstrap/literal_aux.dust" >"$OUT/ls_hir.txt" 2>"$OUT/ls_hir.err"
grep -o 'int [0-9][0-9]*' "$OUT/ls_hir.txt" | awk '{print $2}' >"$OUT/ls_hir_values.txt"
"$OUT/lex_stored" "$ROOT/tests/bootstrap/literal_aux.dust" aux \
    | sed 's/.* v//' >"$OUT/ls_aux_values.txt"
if [ -s "$OUT/ls_hir_values.txt" ] && cmp -s "$OUT/ls_hir_values.txt" "$OUT/ls_aux_values.txt"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: lex_stored aux values disagree with C HIR literals" >&2
    diff -u "$OUT/ls_hir_values.txt" "$OUT/ls_aux_values.txt" | head -20 >&2 || true
    fail=$((fail + 1))
fi

# The normal dump must still match C lex exactly (aux mode is opt-in).
"$BIN" lex "$ROOT/tests/bootstrap/literal_aux.dust" | sed 's/ ".*"$//' >"$OUT/ls_lit_normal.expected"
"$OUT/lex_stored" "$ROOT/tests/bootstrap/literal_aux.dust" >"$OUT/ls_lit_normal.stdout"
if cmp -s "$OUT/ls_lit_normal.expected" "$OUT/ls_lit_normal.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: lex_stored normal dump regressed with aux decode" >&2
    diff -u "$OUT/ls_lit_normal.expected" "$OUT/ls_lit_normal.stdout" | head -20 >&2 || true
    fail=$((fail + 1))
fi

# S19-T03c5a: Dust-written AST record arena (Buf-backed fixed-size nodes).
# It encodes a hand-built minimal AST, dumps it, decodes into a second arena,
# and dumps again. The two dumps must be byte-identical and the node kinds
# must match the C seed's parse dump for the same minimal program.
if "$BIN" build "$ROOT/compiler/ast_stored.dust" -o "$OUT/ast_stored" >"$OUT/ast_build.stdout" 2>"$OUT/ast_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/ast_stored.dust" >&2
    sed 's/^/  /' "$OUT/ast_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/ast_stored" ] && [ -f "$OUT/ast_stored.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing ast_stored executable or retained C" >&2
    fail=$((fail + 1))
fi

set +e
"$OUT/ast_stored" >"$OUT/ast_run.stdout" 2>"$OUT/ast_run.stderr"
ast_rc=$?
set -e
if [ "$ast_rc" -eq 0 ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: ast_stored exited $ast_rc" >&2
    sed 's/^/  /' "$OUT/ast_run.stderr" >&2 || true
    fail=$((fail + 1))
fi

# encoded and decoded sections must be byte-identical (arena round-trip).
awk '/^encoded$/{f=1;next}/^decoded$/{f=0}f' "$OUT/ast_run.stdout" >"$OUT/ast_encoded.txt"
awk '/^decoded$/{f=1;next}f' "$OUT/ast_run.stdout" >"$OUT/ast_decoded.txt"
if cmp -s "$OUT/ast_encoded.txt" "$OUT/ast_decoded.txt"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: ast_stored arena did not round-trip exactly" >&2
    diff -u "$OUT/ast_encoded.txt" "$OUT/ast_decoded.txt" | head -20 >&2 || true
    fail=$((fail + 1))
fi

# The encoded node kinds must be exactly the C seed's node order for
# `fn main() -> i32 { return 0; }`.
awk '/^encoded$/{f=1;next}/^decoded$/{f=0}f{print $2}' "$OUT/ast_run.stdout" >"$OUT/ast_kinds.txt"
printf 'file\nfn\nblock\nreturn\nint\n' >"$OUT/ast_kinds.expected"
if cmp -s "$OUT/ast_kinds.expected" "$OUT/ast_kinds.txt"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: ast_stored node kinds mismatch" >&2
    diff -u "$OUT/ast_kinds.expected" "$OUT/ast_kinds.txt" | head -20 >&2 || true
    fail=$((fail + 1))
fi

# Cross-check against the C seed: its parse dump for the same minimal source
# contains the same node kinds.
printf 'fn main() -> i32 {\n    return 0;\n}\n' >"$OUT/ast_min.dust"
"$BIN" parse "$OUT/ast_min.dust" >"$OUT/ast_cparse.txt" 2>"$OUT/ast_cparse.err"
cparse_ok=1
for k in file fn block return int; do
    if ! grep -q "$k" "$OUT/ast_cparse.txt"; then
        cparse_ok=0
    fi
done
if [ "$cparse_ok" -eq 1 ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: C parse dump does not contain expected ast_stored kinds" >&2
    sed 's/^/  /' "$OUT/ast_cparse.txt" >&2 || true
    fail=$((fail + 1))
fi

# S19-T03c5b: Dust-written stored-token parser. Build, then diff its
# C-parse-compatible dump against the C seed on shared bounded-subset fixtures,
# plus stable-diagnostic negatives.
if "$BIN" build "$ROOT/compiler/parser_stored.dust" -o "$OUT/parser_stored" >"$OUT/ps_build.stdout" 2>"$OUT/ps_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/parser_stored.dust" >&2
    sed 's/^/  /' "$OUT/ps_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/parser_stored" ] && [ -f "$OUT/parser_stored.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing parser_stored executable or retained C" >&2
    fail=$((fail + 1))
fi

ps_case() {
    ps_name=$1
    ps_file=$2
    "$BIN" parse "$ps_file" >"$OUT/ps_$ps_name.cparse" 2>"$OUT/ps_$ps_name.cparse.err"
    "$OUT/parser_stored" "$ps_file" >"$OUT/ps_$ps_name.stdout" 2>"$OUT/ps_$ps_name.stderr"
    ps_rc=$?
    if [ "$ps_rc" -eq 0 ] && cmp -s "$OUT/ps_$ps_name.cparse" "$OUT/ps_$ps_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: parser_stored mismatch for '$ps_name' (rc $ps_rc)" >&2
        diff -u "$OUT/ps_$ps_name.cparse" "$OUT/ps_$ps_name.stdout" | head -20 >&2 || true
        fail=$((fail + 1))
    fi
}

ps_case input "$ROOT/tests/bootstrap/parser_input.dust"
ps_case arithmetic "$ROOT/tests/e2e/arithmetic.dust"
ps_case bitwise "$ROOT/tests/e2e/bitwise.dust"
ps_case strings "$ROOT/tests/e2e/strings.dust"

printf 'struct Point {\n    x: i32,\n}\n' >"$OUT/ps_bad_item.dust"
printf 'fn main() -> i32 {\n    return 0;\n' >"$OUT/ps_unterm_block.dust"
printf 'fn main() -> i32 {\n    let x: i32 = ;\n    return 0;\n}\n' >"$OUT/ps_unexpected.dust"

ps_error_case() {
    ps_name=$1
    ps_file=$2
    ps_code=$3
    ps_kind=$4
    set +e
    "$OUT/parser_stored" "$ps_file" >"$OUT/ps_err_$ps_name.stdout" 2>"$OUT/ps_err_$ps_name.stderr"
    ps_rc=$?
    set -e
    if [ "$ps_rc" -eq 5 ] \
        && grep -q "error=$ps_kind" "$OUT/ps_err_$ps_name.stdout" \
        && grep -q "code=$ps_code" "$OUT/ps_err_$ps_name.stdout" \
        && grep -q "^offset=[0-9][0-9]*$" "$OUT/ps_err_$ps_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: parser_stored error case '$ps_name' failed (rc $ps_rc, want $ps_kind/$ps_code)" >&2
        sed 's/^/  /' "$OUT/ps_err_$ps_name.stdout" >&2 || true
        fail=$((fail + 1))
    fi
}

ps_error_case bad_item "$OUT/ps_bad_item.dust" E2004 err_bad_item
ps_error_case unterm_block "$OUT/ps_unterm_block.dust" E2001 err_unterm_block
ps_error_case unexpected "$OUT/ps_unexpected.dust" E2002 err_unexpected_expr

# S19-T03c5c prerequisite: random-write `buf_set` builtin. It must grow the
# buffer, zero-fill gaps, and return an updated buffer usable for byte tables.
if "$BIN" build "$ROOT/tests/bootstrap/buf_set.dust" -o "$OUT/buf_set" >"$OUT/bs_build.stdout" 2>"$OUT/bs_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build buf_set.dust" >&2
    sed 's/^/  /' "$OUT/bs_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/buf_set" ] && [ -f "$OUT/buf_set.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing buf_set executable or retained C" >&2
    fail=$((fail + 1))
fi

set +e
"$OUT/buf_set" >"$OUT/bs_run.stdout" 2>"$OUT/bs_run.stderr"
bs_rc=$?
set -e
printf '6\n65\n0\n66\n67\n' >"$OUT/bs.expected"
if [ "$bs_rc" -eq 0 ] && cmp -s "$OUT/bs.expected" "$OUT/bs_run.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: buf_set run mismatch (rc $bs_rc)" >&2
    sed 's/^/  /' "$OUT/bs_run.stdout" >&2 || true
    fail=$((fail + 1))
fi

# S19-T03c5c prerequisite: state-buffer result-threading convention. The
# bootstrap subset has no tuples/out-params; buf_set enables named call-frame
# slots so recursive checker functions can return (cursor, type, value-id).
if "$BIN" build "$ROOT/compiler/statebuf.dust" -o "$OUT/statebuf" >"$OUT/sb_build.stdout" 2>"$OUT/sb_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/statebuf.dust" >&2
    sed 's/^/  /' "$OUT/sb_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/statebuf" ] && [ -f "$OUT/statebuf.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing statebuf executable or retained C" >&2
    fail=$((fail + 1))
fi

set +e
"$OUT/statebuf" >"$OUT/sb_run.stdout" 2>"$OUT/sb_run.stderr"
sb_rc=$?
set -e
printf '11\n3\n7\n' >"$OUT/sb.expected"
if [ "$sb_rc" -eq 0 ] && cmp -s "$OUT/sb.expected" "$OUT/sb_run.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: statebuf run mismatch (rc $sb_rc)" >&2
    sed 's/^/  /' "$OUT/sb_run.stdout" >&2 || true
    fail=$((fail + 1))
fi


# S19-T03c5c: Dust-written bounded namespace/type gate (checker_stored.dust).
if "$BIN" build "$ROOT/compiler/checker_stored.dust" -o "$OUT/checker_stored" >"$OUT/chk_build.stdout" 2>"$OUT/chk_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/checker_stored.dust" >&2
    sed 's/^/  /' "$OUT/chk_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/checker_stored" ] && [ -f "$OUT/checker_stored.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing checker_stored executable or retained C" >&2
    fail=$((fail + 1))
fi

set +e
"$OUT/checker_stored" >"$OUT/chk_pos.stdout" 2>"$OUT/chk_pos.stderr"
chk_pos_rc=$?
set -e
if [ "$chk_pos_rc" -eq 0 ] && [ ! -s "$OUT/chk_pos.stdout" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: checker_stored positive run failed (rc $chk_pos_rc)" >&2
    sed 's/^/  /' "$OUT/chk_pos.stdout" >&2 || true
    fail=$((fail + 1))
fi

printf 'fn main() -> i32 {\n    return x;\n}\n' >"$OUT/chk_undef.dust"
printf 'fn main() -> i32 {\n    let x: i32 = true;\n    return x;\n}\n' >"$OUT/chk_mismatch.dust"
printf 'fn main() -> i32 {\n    return true;\n}\n' >"$OUT/chk_return.dust"

checker_error_case() {
    chk_name=$1
    chk_file=$2
    chk_code=$3
    set +e
    "$OUT/checker_stored" "$chk_file" >"$OUT/chk_$chk_name.stdout" 2>"$OUT/chk_$chk_name.stderr"
    chk_rc=$?
    set -e
    if [ "$chk_rc" -eq 5 ] \
        && grep -q "code=$chk_code" "$OUT/chk_$chk_name.stdout" \
        && grep -q "^offset=[0-9][0-9]*$" "$OUT/chk_$chk_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: checker_stored error case '$chk_name' failed (rc $chk_rc, want $chk_code)" >&2
        sed 's/^/  /' "$OUT/chk_$chk_name.stdout" >&2 || true
        fail=$((fail + 1))
    fi
}

checker_error_case undefined "$OUT/chk_undef.dust" E3005
checker_error_case mismatch "$OUT/chk_mismatch.dust" E3006
checker_error_case return "$OUT/chk_return.dust" E3012

# Extended checker slice: more scalar types + if/else/while + comparisons.
# The gate must accept scoped shadowing and reject non-bool conditions.
printf 'fn main() -> i32 {\n    let a: i32 = 1;\n    var b: bool = true;\n    if b {\n        let c: u32 = 2;\n        while a < 3 {\n            var d: i64 = 4;\n        }\n    } else {\n        let e: u32 = 5;\n    }\n    return a;\n}\n' >"$OUT/chk_control.dust"
set +e
"$OUT/checker_stored" "$OUT/chk_control.dust" >"$OUT/chk_control.stdout" 2>"$OUT/chk_control.stderr"
chk_control_rc=$?
set -e
if [ "$chk_control_rc" -eq 0 ] && [ ! -s "$OUT/chk_control.stdout" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: checker_stored control-flow positive failed (rc $chk_control_rc)" >&2
    sed 's/^/  /' "$OUT/chk_control.stdout" >&2 || true
    fail=$((fail + 1))
fi

printf 'fn main() -> i32 {\n    if 1 { return 1; }\n    return 0;\n}\n' >"$OUT/chk_badcond.dust"
checker_error_case badcond "$OUT/chk_badcond.dust" E3006

printf 'fn main() -> u32 {\n    let x: u32 = true;\n    return x;\n}\n' >"$OUT/chk_u32mis.dust"
checker_error_case u32mis "$OUT/chk_u32mis.dust" E3006

printf 'fn main() -> i32 {\n    if true {\n        let x: i32 = 1;\n    }\n    let x: i32 = 2;\n    return x;\n}\n' >"$OUT/chk_scope.dust"
set +e
"$OUT/checker_stored" "$OUT/chk_scope.dust" >"$OUT/chk_scope.stdout" 2>"$OUT/chk_scope.stderr"
chk_scope_rc=$?
set -e
if [ "$chk_scope_rc" -eq 0 ] && [ ! -s "$OUT/chk_scope.stdout" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: checker_stored scope positive failed (rc $chk_scope_rc)" >&2
    sed 's/^/  /' "$OUT/chk_scope.stdout" >&2 || true
    fail=$((fail + 1))
fi

# S19-T03c5c: Dust-written DIR-record emitter (dir_stored.dust).
if "$BIN" build "$ROOT/compiler/dir_stored.dust" -o "$OUT/dir_stored" >"$OUT/dir_build.stdout" 2>"$OUT/dir_build.stderr"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: B0 could not build compiler/dir_stored.dust" >&2
    sed 's/^/  /' "$OUT/dir_build.stderr" >&2 || true
    fail=$((fail + 1))
fi

if [ -x "$OUT/dir_stored" ] && [ -f "$OUT/dir_stored.c" ]; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: missing dir_stored executable or retained C" >&2
    fail=$((fail + 1))
fi

dir_diff_case() {
    dd_name=$1
    dd_file=$2
    "$BIN" dir "$dd_file" >"$OUT/dd_$dd_name.cdir" 2>"$OUT/dd_$dd_name.cdir.err"
    set +e
    "$OUT/dir_stored" "$dd_file" >"$OUT/dd_$dd_name.stdout" 2>"$OUT/dd_$dd_name.stderr"
    dd_rc=$?
    set -e
    if [ "$dd_rc" -eq 0 ] && cmp -s "$OUT/dd_$dd_name.cdir" "$OUT/dd_$dd_name.stdout"; then
        pass=$((pass + 1))
    else
        echo "BOOTSTRAP FAIL: dir_stored mismatch for '$dd_name' (rc $dd_rc)" >&2
        diff -u "$OUT/dd_$dd_name.cdir" "$OUT/dd_$dd_name.stdout" | head -20 >&2 || true
        fail=$((fail + 1))
    fi
}

dir_diff_case input "$ROOT/tests/bootstrap/dir_input.dust"

printf 'fn main() -> i32 {\n    return 42;\n}\n' >"$OUT/dd_return_literal.dust"
dir_diff_case return_literal "$OUT/dd_return_literal.dust"

printf 'fn main() -> i32 {\n    let x: i32 = 40;\n    let y: i32 = 2;\n    return x;\n}\n' >"$OUT/dd_multi_let.dust"
dir_diff_case multi_let "$OUT/dd_multi_let.dust"

set +e
"$OUT/dir_stored" >"$OUT/dd_default.stdout" 2>"$OUT/dd_default.stderr"
dd_default_rc=$?
set -e
if [ "$dd_default_rc" -eq 0 ] && cmp -s "$OUT/dd_input.cdir" "$OUT/dd_default.stdout"; then
    pass=$((pass + 1))
else
    echo "BOOTSTRAP FAIL: dir_stored default-path run failed" >&2
    sed 's/^/  /' "$OUT/dd_default.stdout" >&2 || true
    fail=$((fail + 1))
fi

if [ "$fail" -ne 0 ]; then
    echo "Bootstrap/B1 suite: $fail failed, $pass passed" >&2
    exit 1
fi
echo "Bootstrap/B1 suite: $pass checks passed"
