#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/env.sh"

wf_detect_air_sdk || {
    echo "ERROR: AIR_SDK not set and none detected in $WF_ROOT/input/air-*" >&2
    exit 1
}
wf_detect_apk || {
    echo "ERROR: APK not set and none detected in $WF_ROOT/input/*.apk" >&2
    exit 1
}

CAPTIVE_DIR="$AIR_SDK/runtimes/air-captive/win64"
EXTRACT_ROOT="$(wf_resolve_apk_extract_dir)"
ICON_DIR="$(wf_resolve_icons_dir)"
SRC_SWF="$EXTRACT_ROOT/assets/worldflipper_android_release.swf"

if [[ ! -d "$CAPTIVE_DIR/Adobe AIR" || ! -f "$CAPTIVE_DIR/Adobe AIR/Versions/1.0/Resources/CaptiveAppEntry.exe" ]]; then
    echo "ERROR: AIR captive win64 runtime not found under $CAPTIVE_DIR" >&2
    exit 1
fi
if [[ ! -f "$SRC_SWF" ]]; then
    echo "ERROR: extracted SWF not found: $SRC_SWF (run ./build.sh or extract_apk.py first)" >&2
    exit 1
fi
if [[ ! -d "$EXT_DIR" ]] || ! ls -1 "$EXT_DIR"/*.ane >/dev/null 2>&1; then
    echo "ERROR: no .ane archives found in $EXT_DIR (build ANEs first)" >&2
    exit 1
fi

rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR/META-INF/AIR/extensions"

echo "=== COPYING CAPTIVE AIR RUNTIME (win64) ==="
cp -r "$CAPTIVE_DIR/Adobe AIR" "$OUT_DIR/Adobe AIR"
cp "$CAPTIVE_DIR/Adobe AIR/Versions/1.0/Resources/CaptiveAppEntry.exe" "$OUT_DIR/WorldFlipper.exe"

echo "=== COPYING APP FILES ==="
cp "$WF_ROOT/app/application.xml" "$OUT_DIR/META-INF/AIR/application.xml"
mkdir -p "$OUT_DIR/icons"
if [[ -d "$ICON_DIR" ]] && ls -1 "$ICON_DIR"/icon_*.png >/dev/null 2>&1; then
    cp "$ICON_DIR"/icon_*.png "$OUT_DIR/icons/"
else
    echo "WARNING: icon_*.png not found in $ICON_DIR; icons folder will be empty." >&2
fi

PATCH_ARGS=()
if [[ "${ANY_BEADS:-0}" == "1" || "${SERVER_URL:-}" == *wafuri* || "${SERVER_MODE:-}" == "megaflipped" ]]; then
    PATCH_ARGS+=(--any-beads)
fi
python3 "$WF_ROOT/scripts/patch_swf_medium.py" \
    "$SRC_SWF" \
    "$OUT_DIR/worldflipper_android_release.swf" \
    "${PATCH_ARGS[@]}"

unzip -o -j "$APK" 'assets/bundle.zip' 'assets/bundle.zip.sha1' -d "$OUT_DIR/"

if [[ "${SKIP_BRAND:-0}" != "1" && -f "$WF_ROOT/scripts/brand_game_exe.sh" ]]; then
    "$WF_ROOT/scripts/brand_game_exe.sh" "$OUT_DIR/WorldFlipper.exe"
elif [[ "${SKIP_BRAND:-0}" == "1" ]]; then
    echo "[brand] Skipped (--skip-brand / SKIP_BRAND=1)."
fi

if [[ -f "$WF_ROOT/launcher/build_launcher.sh" ]]; then
    "$WF_ROOT/launcher/build_launcher.sh" "$OUT_DIR/WorldFlipperLauncher.exe"
fi

echo "=== UNPACKING EXTENSIONS ($(ls -1 "$EXT_DIR"/*.ane | wc -l)) ==="
for ane in "$EXT_DIR"/*.ane; do
    id="$(basename "$ane" .ane)"
    dest="$OUT_DIR/META-INF/AIR/extensions/$id"
    mkdir -p "$dest"
    unzip -q -o "$ane" -d "$dest"
done
chmod -R u+rwX,go+rX "$OUT_DIR"

cat > "$OUT_DIR/starpoint.ini" <<EOF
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

echo "=== BUNDLE READY ==="
ls -la "$OUT_DIR"
du -sh "$OUT_DIR"
