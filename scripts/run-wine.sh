#!/usr/bin/env bash
set -euo pipefail

BUNDLE="/home/theo/wf-windows-build/WorldFlipper"
export WINEPREFIX="/home/theo/wf-windows-build/wineprefix"
export WINEDEBUG="${WINEDEBUG:-fixme-all,err+all}"
export DXVK_LOG_LEVEL="${DXVK_LOG_LEVEL:-none}"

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
