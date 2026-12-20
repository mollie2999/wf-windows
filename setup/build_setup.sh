#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/../scripts/env.sh"

MINIZ_DIR="$WF_ROOT/ane-assetdownload/third_party"
OUT_EXE="${1:-$BUILD_DIR/WorldFlipperSetup.exe}"
ICON_DIR="$(wf_resolve_icons_dir)"

mkdir -p "$(dirname "$OUT_EXE")"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

RES_OBJ="$TMP_DIR/wf_setup_res.o"
MINIZ_OBJ="$TMP_DIR/wf_setup_miniz.o"

WINDRES_FLAGS=(-I"$SCRIPT_DIR")
if [[ "${WF_NO_ICON:-0}" != "1" && -f "$ICON_DIR/worldflipper.ico" ]]; then
    WINDRES_FLAGS+=(-I"$ICON_DIR" -DWF_HAS_ICON)
else
    echo "[setup] Note: building without embedded icon."
fi

echo "[setup] Compiling resource..."
"$WINDRES64" "${WINDRES_FLAGS[@]}" "$SCRIPT_DIR/setup.rc" -O coff -o "$RES_OBJ"

echo "[setup] Compiling miniz..."
"$CC64" -O2 -D_WIN32_WINNT=0x0601 -c "$MINIZ_DIR/miniz.c" -o "$MINIZ_OBJ"

echo "[setup] Compiling $OUT_EXE..."
"$CC64" -O2 -Wall -Wextra -mwindows -municode \
    -I"$SCRIPT_DIR" -I"$MINIZ_DIR" \
    "$SCRIPT_DIR/setup.c" "$SCRIPT_DIR/gdrive_dl.c" "$SCRIPT_DIR/air_sdk_dl.c" "$SCRIPT_DIR/starpoint_dl.c" "$SCRIPT_DIR/swf_patch.c" "$MINIZ_OBJ" "$RES_OBJ" \
    -o "$OUT_EXE" \
    -lwinhttp -lwindowscodecs -lole32 -lcomctl32 -lcomdlg32 -luser32 -lgdi32 -lshell32 -luuid -static-libgcc

ls -lh "$OUT_EXE"
command -v file >/dev/null 2>&1 && file "$OUT_EXE" || true
