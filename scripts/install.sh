#!/bin/sh
# Install the built Dust bootstrap compiler and its supporting files.
#
# Usage:
#   scripts/install.sh
#   PREFIX="$HOME/.local" scripts/install.sh
#   DESTDIR="$PWD/build/stage" PREFIX=/usr/local scripts/install.sh
#
# Inputs:
#   PREFIX   installation prefix (default /usr/local)
#   DESTDIR  staging root prepended to every installed path
#   BINDIR   binary directory (default PREFIX/bin)
#   DOCDIR   documentation directory (default PREFIX/share/doc/dust)
#   SHAREDIR library/examples directory (default PREFIX/share/dust)
#   BIN      prebuilt dustc-bootstrap (default build/dustc-bootstrap)
set -eu

umask 022

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
PREFIX=${PREFIX:-/usr/local}
DESTDIR=${DESTDIR:-}
BINDIR=${BINDIR:-$PREFIX/bin}
DOCDIR=${DOCDIR:-$PREFIX/share/doc/dust}
SHAREDIR=${SHAREDIR:-$PREFIX/share/dust}
BIN=${BIN:-$ROOT/build/dustc-bootstrap}

if [ ! -x "$BIN" ]; then
    echo "install: missing executable $BIN" >&2
    echo "install: run 'make CC=cc bootstrap' first" >&2
    exit 1
fi

install -d "$DESTDIR$BINDIR" "$DESTDIR$DOCDIR" "$DESTDIR$DOCDIR/docs" \
    "$DESTDIR$SHAREDIR"

install -m 0755 "$BIN" "$DESTDIR$BINDIR/dustc-bootstrap"
ln -sf dustc-bootstrap "$DESTDIR$BINDIR/dustc"

for doc in README.md QUICKSTART.md SPEC.md STATUS.md DECISIONS.md TODO.md \
    CHANGELOG.md VERSION; do
    if [ -f "$ROOT/$doc" ]; then
        install -m 0644 "$ROOT/$doc" "$DESTDIR$DOCDIR/$doc"
    elif [ -f "$ROOT/docs/$doc" ]; then
        install -m 0644 "$ROOT/docs/$doc" "$DESTDIR$DOCDIR/$doc"
    fi
done

if [ -d "$ROOT/docs" ]; then
    cp -R "$ROOT/docs/." "$DESTDIR$DOCDIR/docs/"
fi
if [ -d "$ROOT/examples" ]; then
    cp -R "$ROOT/examples" "$DESTDIR$SHAREDIR/"
fi
if [ -d "$ROOT/library" ]; then
    cp -R "$ROOT/library" "$DESTDIR$SHAREDIR/"
fi

version=$(cat "$ROOT/VERSION" 2>/dev/null || printf 'unknown')
printf 'install: dustc-bootstrap %s -> %s\n' "$version" \
    "$DESTDIR$BINDIR/dustc-bootstrap"
printf 'install: docs -> %s\n' "$DESTDIR$DOCDIR"
printf 'install: examples/library -> %s\n' "$DESTDIR$SHAREDIR"
