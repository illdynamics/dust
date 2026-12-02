#!/bin/sh
# S14-T03: enforce the offline/vendor dependency policy.
#
# The active build/test graph must not fetch anything from the network. All
# dependencies are vendored or local paths; there is no registry client. This
# scan looks only at executable project paths (not documentation prose).
#
# Usage:
#   check-offline.sh                 scan the whole active graph (+ manifest)
#   check-offline.sh --scan-file F   scan a single file (0 clean, 7 violation)
set -eu

scan_file() {
    f=$1
    case "$f" in
        scripts/check-offline.sh) return 0 ;;
    esac
    if grep -nE '(^|[^[:alnum:]_])(curl|wget)([^[:alnum:]_]|$)' "$f" >/dev/null 2>&1; then
        printf 'OFFLINE: network fetcher in %s\n' "$f" >&2
        return 7
    fi
    if grep -nE 'git[[:space:]]+(clone|fetch|pull|push)' "$f" >/dev/null 2>&1; then
        printf 'OFFLINE: git network operation in %s\n' "$f" >&2
        return 7
    fi
    if grep -nE '(npm[[:space:]]+(install|ci)|pip3?[[:space:]]+install|dnf[[:space:]]+install|apt(-get)?[[:space:]]+install)' "$f" >/dev/null 2>&1; then
        printf 'OFFLINE: package-manager install in %s\n' "$f" >&2
        return 7
    fi
    return 0
}

if [ "${1:-}" = "--scan-file" ]; then
    [ $# -eq 2 ] || { echo "check-offline: --scan-file needs exactly one file" >&2; exit 2; }
    scan_file "$2"
    exit $?
fi

fail=0
printf '%s\n' "check-offline: scanning active build/test graph for network fetchers"

for path in Makefile scripts bootstrap library compiler tests .github; do
    [ -e "$path" ] || continue
    find "$path" -type f \( -name '*.sh' -o -name '*.c' -o -name '*.h' \
        -o -name '*.mk' -o -name 'Makefile' -o -name '*.yml' -o -name '*.yaml' \) \
        -print 2>/dev/null | while IFS= read -r f; do
        scan_file "$f" || exit 7
    done || fail=1
done

# The package resolver must remain local-path only: no registry/lockfile client.
[ -f bootstrap/c11/src/manifest.c ] || { printf 'OFFLINE: missing manifest resolver\n' >&2; fail=1; }
if grep -nE '(getaddrinfo|socket\(|connect\(|https?://)' \
    bootstrap/c11/src/manifest.c >/dev/null 2>&1; then
    printf 'OFFLINE: manifest resolver appears to use the network\n' >&2
    fail=1
fi

if [ "$fail" -ne 0 ]; then
    printf '%s\n' "check-offline: FAILED" >&2
    exit 1
fi
printf '%s\n' "check-offline: PASS (no network fetchers or registry client in active graph)"
