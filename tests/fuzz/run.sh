#!/bin/sh
# Dust fuzz smoke layer.
#
# This is a deterministic, dependency-free smoke test: it feeds the committed
# corpus plus srand()-seeded byte mutations through lex/parse/check and asserts
# the compiler never crashes (signals) and only returns documented exit codes.
# It is NOT coverage-guided fuzzing and does not prove semantic correctness.
set -eu

BIN=${1:?usage: run.sh path/to/dustc-bootstrap [ROUNDS]}
ROUNDS=${2:-40}
case "$BIN" in
    /*) ;;
    *) BIN=$(CDPATH= cd -- "$(dirname -- "$BIN")" && pwd)/$(basename -- "$BIN") ;;
esac
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT="$ROOT/build/tests/fuzz"
CORPUS="$HERE/corpus"
mkdir -p "$OUT"
pass=0
fail=0

no_crash() {
    desc=$1
    shift
    set +e
    "$@" >"$OUT/stdout" 2>"$OUT/stderr"
    rc=$?
    set -e
    case "$rc" in
        0|1|2|4|5) pass=$((pass + 1)) ;;
        *)
            echo "FUZZ FAIL: $desc crashed or returned undocumented exit $rc" >&2
            fail=$((fail + 1))
            ;;
    esac
}

cat > "$OUT/mutate.awk" <<'AWK'
BEGIN { srand(seed) }
{ lines[n++] = $0 }
END {
    text = ""
    for (i = 0; i < n; i++) {
        text = text lines[i]
        if (i + 1 < n) text = text "\n"
    }
    len = length(text)
    if (len == 0) { printf "x"; exit }
    keep = int(rand() * len) + 1
    out = substr(text, 1, keep)
    for (k = 0; k < 3; k++) {
        if (length(out) == 0) break
        pos = int(rand() * length(out)) + 1
        c = sprintf("%c", int(rand() * 95) + 32)
        out = substr(out, 1, pos - 1) c substr(out, pos + 1)
    }
    printf "%s", out
}
AWK

for f in "$CORPUS"/*.dust; do
    base=$(basename "$f")
    no_crash "corpus $base lex" "$BIN" lex "$f"
    no_crash "corpus $base parse" "$BIN" parse "$f"
    no_crash "corpus $base check" "$BIN" check "$f"
done

files=$(ls "$CORPUS"/*.dust)
round=1
while [ "$round" -le "$ROUNDS" ]; do
    src=$(printf '%s\n' $files | sed -n "$(( (round - 1) % $(printf '%s\n' $files | wc -l) + 1 ))p")
    mut="$OUT/mutant_$round.dust"
    LC_ALL=C awk -v seed="$round" -f "$OUT/mutate.awk" "$src" > "$mut" || true
    no_crash "mutant $round parse" "$BIN" parse "$mut"
    no_crash "mutant $round check" "$BIN" check "$mut"
    round=$((round + 1))
done

if [ "$fail" -ne 0 ]; then
    echo "fuzz smoke: $fail failed, $pass passed" >&2
    exit 1
fi
echo "fuzz smoke: $pass checks passed ($ROUNDS mutations + corpus)"
