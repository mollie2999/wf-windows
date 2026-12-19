#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/env.sh"

SRC_DIR="${SRC_DIR:-$OUT_DIR}"
STAGE="$DIST_ROOT/WorldFlipper"
OUT_ZIP="${OUT_ZIP:-$DIST_ROOT/WorldFlipper-Windows-x64.zip}"

if [[ ! -d "$SRC_DIR" || ! -f "$SRC_DIR/WorldFlipper.exe" ]]; then
    echo "ERROR: packaged bundle not found at $SRC_DIR (run ./build.sh first)" >&2
    exit 1
fi

mkdir -p "$DIST_ROOT"
rm -rf "$STAGE" "$OUT_ZIP"
mkdir -p "$STAGE"

echo "=== Copying runtime files (excluding local UUID and logs) ==="
cp -a "$SRC_DIR/Adobe AIR" "$STAGE/"
cp -a "$SRC_DIR/META-INF" "$STAGE/"
cp -a "$SRC_DIR/icons" "$STAGE/"
cp "$SRC_DIR/WorldFlipper.exe" "$STAGE/"
cp "$SRC_DIR/WorldFlipperLauncher.exe" "$STAGE/"
cp "$SRC_DIR/worldflipper_android_release.swf" "$STAGE/"
cp "$SRC_DIR/bundle.zip" "$STAGE/"
cp "$SRC_DIR/bundle.zip.sha1" "$STAGE/"

# Reset application.xml to clean default 540x960 standard chrome
cp "$WF_ROOT/app/application.xml" "$STAGE/META-INF/AIR/application.xml"

cat > "$STAGE/starpoint.ini" <<EOF
[starpoint]
server_url=${SERVER_URL}
cdn_url=${CDN_URL}
app_id=561430
country=us
lang=en
skip_download=0
width=540
height=960
borderless=0
fullscreen=0
dxvk_hud=0
kb_controls=1
portable_cdn=0

[controls]
center_x=0.50
left_x=0.25
right_x=0.75
flip_y=0.55
skill1_x=0.20
skill2_x=0.50
skill3_x=0.80
skill_y=0.90
skill_swipe_dy=0.18
EOF

cat > "$STAGE/README.txt" <<EOF
World Flipper (Windows x64) - Starpoint Server Edition
======================================================

How to play:
1. Extract this entire folder somewhere (e.g. C:\\Games\\WorldFlipper).
2. Double-click WorldFlipperLauncher.exe.
3. Choose your portrait resolution (540x960 recommended for 1080p, or click "Fit Screen").
4. Click "Launch World Flipper".

Notes:
- First launch creates your own unique account ID in
  %APPDATA%\\com.kakaogames.wdfp\\starpoint_device.txt (stays paired with your
  save even if you move or update this folder) and downloads ~8.8 GB of game
  data from ${CDN_URL}.
- To save space on your C: drive, check "Download game data (CDN) next to
  WorldFlipper.exe" in the launcher (creates an NTFS junction from %APPDATA%
  to .\\asset_download; safe to move later).
- Server & CDN URLs are pre-configured in starpoint.ini (no VPN, DNS, or
  certificate install required).
- Mods: click "Mods..." in the launcher to add, toggle, or reorder
  Starpoint-format mod .zip files (stored in .\\mods\\ with automatic vanilla
  backups in .\\mods\\.backup\\ for clean removal / restore).
- If the game window gets blocked by Windows SmartScreen, click
  "More info" -> "Run anyway".
- Keyboard controls (can be toggled off in the launcher or live with F1):
    Space / Z / X / Up / Down : Flip & Dash (hold supported)
    Q / Left, E / Right       : Left / Right side flip
    1 / 2 / 3                 : Unit skills 1 / 2 / 3 (click + swipe up)
    F1                        : Toggle keyboard controls on/off
  You can tune normalized hit coordinates under [controls] in starpoint.ini.
- Logs are written to wf_windows.log next to WorldFlipper.exe if anything goes wrong.
EOF

echo "=== Sanity check: no personal UUID/log leaked ==="
if [[ -e "$STAGE/starpoint_device.txt" || -e "$STAGE/wf_windows.log" ]]; then
    echo "ERROR: personal state leaked into dist!" >&2
    exit 1
fi

echo "=== Zipping $OUT_ZIP ==="
(
    cd "$DIST_ROOT"
    zip -q -r -9 "$OUT_ZIP" WorldFlipper
)
rm -rf "$STAGE"
ls -lh "$OUT_ZIP"
unzip -t "$OUT_ZIP" > /dev/null
echo "ZIP OK: $OUT_ZIP"
