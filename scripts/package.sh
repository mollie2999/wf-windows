#!/usr/bin/env bash
set -euo pipefail

SDK_DIR="/mnt/sdb1/wf-windows-sdk/air-51.0.1.3"
CAPTIVE_DIR="$SDK_DIR/runtimes/air-captive/win64"
EXT_DIR="/home/theo/wf-windows-build/ext"
OUT_DIR="/home/theo/wf-windows-build/WorldFlipper"
APK="/home/theo/Téléchargements/com.kakaogames.wdfp-0.0.81.81.apk"

rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR/META-INF/AIR/extensions"

echo "=== COPYING CAPTIVE AIR RUNTIME (win64) ==="
cp -r "$CAPTIVE_DIR/Adobe AIR" "$OUT_DIR/Adobe AIR"
cp "$CAPTIVE_DIR/Adobe AIR/Versions/1.0/Resources/CaptiveAppEntry.exe" "$OUT_DIR/WorldFlipper.exe"

echo "=== COPYING APP FILES ==="
cp /home/theo/wf-windows/app/application.xml "$OUT_DIR/META-INF/AIR/application.xml"
cp -r /home/theo/wf-windows/app/icons "$OUT_DIR/icons"
rm -f "$OUT_DIR/icons/worldflipper.ico" "$OUT_DIR/icons/icon.png"
python3 /home/theo/wf-windows/scripts/patch_swf_medium.py \
    /home/theo/wf-windows/apk-extract/assets/worldflipper_android_release.swf \
    "$OUT_DIR/worldflipper_android_release.swf"
unzip -o -j "$APK" 'assets/bundle.zip' 'assets/bundle.zip.sha1' -d "$OUT_DIR/"
if [[ -f /home/theo/wf-windows/scripts/brand_game_exe.sh ]]; then
    /home/theo/wf-windows/scripts/brand_game_exe.sh "$OUT_DIR/WorldFlipper.exe"
fi
if [[ -f /home/theo/wf-windows/launcher/build_launcher.sh ]]; then
    /home/theo/wf-windows/launcher/build_launcher.sh
fi

echo "=== UNPACKING EXTENSIONS ($(ls -1 "$EXT_DIR"/*.ane | wc -l)) ==="
for ane in "$EXT_DIR"/*.ane; do
    id="$(basename "$ane" .ane)"
    dest="$OUT_DIR/META-INF/AIR/extensions/$id"
    mkdir -p "$dest"
    unzip -q -o "$ane" -d "$dest"
done
chmod -R u+rwX,go+rX "$OUT_DIR"

cat > "$OUT_DIR/starpoint.ini" <<'EOF'
[starpoint]
server_url=http://127.0.0.1:8000
cdn_url=http://127.0.0.1:8000/patch/Live/2.0.0
app_id=561430
country=us
lang=en
skip_download=0
width=540
height=960
borderless=0
dxvk_hud=0
kb_controls=1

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
