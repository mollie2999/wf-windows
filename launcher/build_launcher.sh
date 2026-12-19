#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_EXE="/home/theo/wf-windows-build/WorldFlipper/WorldFlipperLauncher.exe"
RES_OBJ="/tmp/wf_launcher_res.o"

mkdir -p "$(dirname "$OUT_EXE")"
trap 'rm -f "$RES_OBJ"' EXIT

echo "[launcher] Compiling icon resource..."
x86_64-w64-mingw32-windres "$SCRIPT_DIR/launcher.rc" -O coff -o "$RES_OBJ"

echo "[launcher] Compiling WorldFlipperLauncher.exe..."
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -mwindows -municode \
    "$SCRIPT_DIR/launcher.c" "$RES_OBJ" \
    -o "$OUT_EXE" \
    -lcomctl32 -luser32 -lgdi32 -static-libgcc

ls -lh "$OUT_EXE"
file "$OUT_EXE"
