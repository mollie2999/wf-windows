#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/../scripts/env.sh"

MINIZ_DIR="$WF_ROOT/ane-assetdownload/third_party"
OUT_EXE="${1:-$OUT_DIR/WorldFlipperLauncher.exe}"
ICON_DIR="$(wf_resolve_icons_dir)"

mkdir -p "$(dirname "$OUT_EXE")"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

RES_OBJ="$TMP_DIR/wf_launcher_res.o"
MINIZ_OBJ="$TMP_DIR/wf_launcher_miniz.o"

WINDRES_FLAGS=(-I"$SCRIPT_DIR")
if [[ "${WF_NO_ICON:-0}" != "1" && -f "$ICON_DIR/worldflipper.ico" ]]; then
    WINDRES_FLAGS+=(-I"$ICON_DIR" -DWF_HAS_ICON)
else
    echo "[launcher] Note: building without embedded icon."
fi

echo "[launcher] Compiling resource..."
"$WINDRES64" "${WINDRES_FLAGS[@]}" "$SCRIPT_DIR/launcher.rc" -O coff -o "$RES_OBJ"

echo "[launcher] Compiling miniz..."
"$CC64" -O2 -D_WIN32_WINNT=0x0601 -c "$MINIZ_DIR/miniz.c" -o "$MINIZ_OBJ"

echo "[launcher] Compiling $OUT_EXE..."
"$CC64" -O2 -Wall -Wextra -mwindows -municode \
    -I"$MINIZ_DIR" \
    "$SCRIPT_DIR/launcher.c" "$SCRIPT_DIR/mods.c" "$SCRIPT_DIR/dark_ui.c" "$SCRIPT_DIR/skin.c" "$SCRIPT_DIR/reflipped.c" "$MINIZ_OBJ" "$RES_OBJ" \
    -o "$OUT_EXE" \
    -lwinhttp -lcomctl32 -lcomdlg32 -luser32 -lgdi32 -lmsimg32 -lshell32 -ladvapi32 -static-libgcc

ls -lh "$OUT_EXE"
command -v file >/dev/null 2>&1 && file "$OUT_EXE" || true
