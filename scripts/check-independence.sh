#!/bin/sh
set -eu

fail=0
note() { printf '%s\n' "$*"; }
bad() { printf 'INDEPENDENCE: %s\n' "$*" >&2; fail=1; }

note "check-independence: scanning active source/build graph"

# Historical prose may mention Rust/.NET. Active executable/build paths may not.
for path in Makefile scripts bootstrap runtime library compiler tests .github; do
    [ -e "$path" ] || continue
    if find "$path" -type f \( -name 'Cargo.toml' -o -name 'Cargo.lock' \
        -o -name '*.rs' -o -name '*.csproj' -o -name '*.sln' \
        -o -name '*.fsproj' -o -name '*.vbproj' -o -name 'global.json' \) \
        -print | grep -q .; then
        bad "prohibited active implementation file found under $path"
    fi
done

# Reject active tool invocations in build/CI/scripts/source. Exclude comments and
# historical prose; this scan intentionally covers only executable project paths.
active_files=$(find Makefile scripts bootstrap runtime library compiler tests .github \
    -type f 2>/dev/null || true)
if [ -n "$active_files" ]; then
    for f in $active_files; do
        case "$f" in
            scripts/check-independence.sh) continue ;;
            *.c|*.h|*.sh|Makefile|*.yml|*.yaml|*.mk)
                if grep -nE '(^|[^[:alnum:]_])(cargo|rustc|dotnet|msbuild|nuget)([^[:alnum:]_]|$)' "$f" >/dev/null 2>&1; then
                    bad "prohibited tool invocation in $f"
                fi
                ;;
        esac
    done
fi

# The canonical build graph must exist and must use Make/CC, not a foreign build.
[ -f Makefile ] || bad "missing canonical Makefile"
grep -q '^bootstrap:' Makefile || bad "Makefile lacks bootstrap target"
grep -q 'dustc-bootstrap' Makefile || bad "Makefile lacks dustc-bootstrap artifact"
grep -q 'check-independence' Makefile || bad "Makefile lacks check-independence target"

if [ "$fail" -ne 0 ]; then
    note "check-independence: FAILED" >&2
    exit 1
fi
note "check-independence: PASS (no prohibited active dependency found)"
