#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WF_ROOT="/home/theo/wf-windows"
TARGET_EXE="${1:-/home/theo/wf-windows-build/WorldFlipper/WorldFlipper.exe}"
TMP_DIR="$(mktemp -d /tmp/wf-brand.XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT

if [[ ! -f "$TARGET_EXE" ]]; then
    echo "ERROR: target exe not found: $TARGET_EXE" >&2
    exit 1
fi

echo "[brand] Compiling game_res.rc -> wf_game_res.dll..."
x86_64-w64-mingw32-windres "$WF_ROOT/app/game_res.rc" -O coff -o "$TMP_DIR/game_res.o"
x86_64-w64-mingw32-gcc -shared "$TMP_DIR/game_res.o" -o "$TMP_DIR/wf_game_res.dll"

echo "[brand] Compiling patch_exe_res.exe..."
x86_64-w64-mingw32-gcc -O2 -Wall -municode "$SCRIPT_DIR/patch_exe_res.c" -o "$TMP_DIR/patch_exe_res.exe" -static-libgcc

echo "[brand] Patching icon + VERSIONINFO into $TARGET_EXE..."
export WINEPREFIX="/home/theo/wf-windows-build/wineprefix"
export WINEDEBUG="-all"
wine "$TMP_DIR/patch_exe_res.exe" "Z:${TARGET_EXE//\//\\}" "Z:${TMP_DIR//\//\\}\\wf_game_res.dll"
ls -lh "$TARGET_EXE"
