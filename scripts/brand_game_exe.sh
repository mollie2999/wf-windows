#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/env.sh"

TARGET_EXE="${1:-$OUT_DIR/WorldFlipper.exe}"
ICON_DIR="$(wf_resolve_icons_dir)"

if [[ ! -f "$TARGET_EXE" ]]; then
    echo "ERROR: target exe not found: $TARGET_EXE" >&2
    exit 1
fi
if [[ ! -f "$ICON_DIR/worldflipper.ico" ]]; then
    echo "[brand] WARNING: $ICON_DIR/worldflipper.ico not found; skipping EXE branding." >&2
    exit 0
fi

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

echo "[brand] Compiling game_res.rc -> wf_game_res.dll..."
"$WINDRES64" -I"$ICON_DIR" -I"$WF_ROOT/app" "$WF_ROOT/app/game_res.rc" -O coff -o "$TMP_DIR/game_res.o"
"$CC64" -shared "$TMP_DIR/game_res.o" -o "$TMP_DIR/wf_game_res.dll"

echo "[brand] Compiling patch_exe_res.exe..."
"$CC64" -O2 -Wall -municode "$SCRIPT_DIR/patch_exe_res.c" -o "$TMP_DIR/patch_exe_res.exe" -static-libgcc

if wf_is_windows_shell; then
    echo "[brand] Patching icon + VERSIONINFO natively into $TARGET_EXE..."
    "$TMP_DIR/patch_exe_res.exe" "$TARGET_EXE" "$TMP_DIR/wf_game_res.dll"
elif command -v wine >/dev/null 2>&1; then
    echo "[brand] Patching icon + VERSIONINFO via Wine into $TARGET_EXE..."
    mkdir -p "$WINEPREFIX"
    export WINEPREFIX
    export WINEDEBUG="${WINEDEBUG:--all}"
    TARGET_ABS="$(cd "$(dirname "$TARGET_EXE")" && pwd)/$(basename "$TARGET_EXE")"
    wine "$TMP_DIR/patch_exe_res.exe" "Z:${TARGET_ABS//\//\\}" "Z:${TMP_DIR//\//\\}\\wf_game_res.dll"
else
    echo "[brand] WARNING: neither native Windows nor wine is available; skipping EXE branding." >&2
    exit 0
fi

ls -lh "$TARGET_EXE"
