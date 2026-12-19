#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MINIZ_DIR="$SCRIPT_DIR/../ane-assetdownload/third_party"
OUT_EXE="/home/theo/wf-windows-build/WorldFlipper/WorldFlipperLauncher.exe"
RES_OBJ="/tmp/wf_launcher_res.o"
MINIZ_OBJ="/tmp/wf_launcher_miniz.o"

mkdir -p "$(dirname "$OUT_EXE")"
trap 'rm -f "$RES_OBJ" "$MINIZ_OBJ"' EXIT

echo "[launcher] Compiling icon resource..."
x86_64-w64-mingw32-windres "$SCRIPT_DIR/launcher.rc" -O coff -o "$RES_OBJ"

echo "[launcher] Compiling miniz..."
x86_64-w64-mingw32-gcc -O2 -D_WIN32_WINNT=0x0601 -c "$MINIZ_DIR/miniz.c" -o "$MINIZ_OBJ"

echo "[launcher] Compiling WorldFlipperLauncher.exe..."
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -mwindows -municode \
    -I"$MINIZ_DIR" \
    "$SCRIPT_DIR/launcher.c" "$SCRIPT_DIR/mods.c" "$MINIZ_OBJ" "$RES_OBJ" \
    -o "$OUT_EXE" \
    -lcomctl32 -lcomdlg32 -luser32 -lgdi32 -lshell32 -static-libgcc

ls -lh "$OUT_EXE"
file "$OUT_EXE"
