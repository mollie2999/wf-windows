#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/env.sh"

BUNDLE="${BUNDLE:-$OUT_DIR}"
export WINEPREFIX
export WINEDEBUG="${WINEDEBUG:-fixme-all,err+all}"
export DXVK_LOG_LEVEL="${DXVK_LOG_LEVEL:-none}"

if [[ ! -d "$BUNDLE" || ! -f "$BUNDLE/WorldFlipper.exe" ]]; then
    echo "ERROR: bundle not found at $BUNDLE (run ./build.sh first)" >&2
    exit 1
fi

mkdir -p "$WINEPREFIX"
cd "$BUNDLE"
rm -f wf_windows.log

if [[ "${1:-}" == "--direct" ]]; then
    shift
    if grep -q '^dxvk_hud=1' starpoint.ini 2>/dev/null; then
        export DXVK_HUD="${DXVK_HUD:-api,fps}"
    fi
    echo "Launching $BUNDLE/WorldFlipper.exe directly (Vulkan/DXVK) ..."
    exec wine "$BUNDLE/WorldFlipper.exe" "$@"
fi

echo "Launching $BUNDLE/WorldFlipperLauncher.exe (Vulkan/DXVK) ..."
exec wine "$BUNDLE/WorldFlipperLauncher.exe" "$@"
