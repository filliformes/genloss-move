#!/bin/bash
set -e
MODULE_ID="genloss"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# On Windows (Git-Bash) Docker needs Windows-style paths; elsewhere cygpath is absent.
winpath() {
  if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else printf '%s' "$1"; fi
}

# MSYS_NO_PATHCONV=1 stops MSYS mangling the ':' in the -v argument.
MSYS_NO_PATHCONV=1 docker build -t schwung-genloss-builder "$(winpath "$SCRIPT_DIR")" || { echo "docker build failed"; exit 1; }

# Linked in a second step without -ffast-math: with it, the library changes the float mode of the thread that loads it.
rm -rf "$ROOT/dist/$MODULE_ID"
mkdir -p "$ROOT/dist/$MODULE_ID"

MSYS_NO_PATHCONV=1 docker run --rm \
  -v "$(winpath "$ROOT"):/build" \
  schwung-genloss-builder \
  bash -ec "for f in dsp engine; do aarch64-linux-gnu-gcc -O3 -ffast-math -fPIC -Wall -Wextra -c /build/src/\$f/$MODULE_ID.c -o /tmp/\$f.o; done
    aarch64-linux-gnu-gcc -shared /tmp/dsp.o /tmp/engine.o -lm -o /build/dist/$MODULE_ID/$MODULE_ID.so" || { echo "compile failed"; exit 1; }

cp "$ROOT/src/module.json" "$ROOT/src/help.json" "$ROOT/LICENSE" "$ROOT/dist/$MODULE_ID/"
tar -czf "$ROOT/dist/$MODULE_ID-module.tar.gz" -C "$ROOT/dist" "$MODULE_ID/"
echo "Built: dist/$MODULE_ID-module.tar.gz"
