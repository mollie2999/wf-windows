#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/env.sh"

INC_FLAGS=(-I"$WF_ROOT/common")
if wf_detect_air_sdk && [[ -f "$AIR_SDK/include/FlashRuntimeExtensions.h" ]]; then
    INC_FLAGS+=(-I"$AIR_SDK/include")
    echo "[kit] Using AIR SDK headers from $AIR_SDK/include"
else
    echo "[kit] AIR_SDK not set; using clean-room common/fre_compat.h"
fi

KIT_ROOT="${KIT_ROOT:-$DIST_ROOT}"
STAGE="$KIT_ROOT/WorldFlipper-Setup-Kit"
OUT_ZIP="${OUT_ZIP:-$KIT_ROOT/WorldFlipper-Setup-Kit.zip}"
MINIZ_DIR="$WF_ROOT/ane-assetdownload/third_party"
COMMON_DIR="$WF_ROOT/common"

mkdir -p "$KIT_ROOT"
rm -rf "$STAGE" "$OUT_ZIP"
mkdir -p "$STAGE/kit/dlls"

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

echo "=== 1/4 Building asset-free ANE DLLs (x64) ==="
"$CC64" -c -O2 -I"$MINIZ_DIR" "$MINIZ_DIR/miniz.c" -o "$TMP_DIR/miniz.o"
"$CC64" -c -O2 -Wall -Wextra "${INC_FLAGS[@]}" -I"$MINIZ_DIR" \
    "$WF_ROOT/ane-assetdownload/asset_ane.c" -o "$TMP_DIR/asset_ane.o"
"$CC64" -shared -O2 -Wall "$TMP_DIR/asset_ane.o" "$TMP_DIR/miniz.o" \
    -L"$COMMON_DIR" -lfre64 -lwinhttp -static-libgcc \
    -o "$STAGE/kit/dlls/wfassetdownload.dll"

"$CC64" -shared -O2 -Wall -Wextra "${INC_FLAGS[@]}" \
    "$WF_ROOT/ane-kakao/kakao_ane.c" "$WF_ROOT/ane-kakao/news_reader.c" \
    -L"$COMMON_DIR" -lfre64 -lwinhttp -ladvapi32 -lshell32 -lgdi32 -luser32 -static-libgcc \
    -o "$STAGE/kit/dlls/wfkakao.dll"

STUBS=(
    "com.sesisoft.gxshield|wfstubgxshield.dll|WfStubGxShieldInitializer|WfStubGxShieldFinalizer|WF_PROFILE_GXSHIELD"
    "pinball.checkapp|wfstubcheckapp.dll|WfStubCheckAppInitializer|WfStubCheckAppFinalizer|WF_PROFILE_CHECKAPP"
    "pinball.ane.getbuild|wfstubgetbuild.dll|WfStubGetBuildInitializer|WfStubGetBuildFinalizer|WF_PROFILE_GETBUILD"
    "pinball.screen|wfstubscreen.dll|WfStubScreenInitializer|WfStubScreenFinalizer|WF_PROFILE_SCREEN"
    "pinball.vibration|wfstubvibration.dll|WfStubVibrationInitializer|WfStubVibrationFinalizer|WF_PROFILE_VIBRATION"
    "com.sesisoft.PushService|wfstubpushservice.dll|WfStubPushServiceInitializer|WfStubPushServiceFinalizer|WF_PROFILE_PUSHSERVICE"
    "com.sesisoft.SingularSdk|wfstubsingularsdk.dll|WfStubSingularSdkInitializer|WfStubSingularSdkFinalizer|WF_PROFILE_SINGULARSDK"
    "com.distriqt.GameServices|wfstubgameservices.dll|WfStubGameServicesInitializer|WfStubGameServicesFinalizer|WF_PROFILE_GAMESERVICES"
    "com.distriqt.InAppBilling|wfstubinappbilling.dll|WfStubInAppBillingInitializer|WfStubInAppBillingFinalizer|WF_PROFILE_INAPPBILLING"
    "com.distriqt.Core|wfstubcore.dll|WfStubCoreInitializer|WfStubCoreFinalizer|WF_PROFILE_NOOP"
    "com.distriqt.Battery|wfstubbattery.dll|WfStubBatteryInitializer|WfStubBatteryFinalizer|WF_PROFILE_BATTERY"
    "com.distriqt.Application|wfstubapplication.dll|WfStubApplicationInitializer|WfStubApplicationFinalizer|WF_PROFILE_NOOP"
    "com.digitalstrawberry.ane.share|wfstubshare.dll|WfStubShareInitializer|WfStubShareFinalizer|WF_PROFILE_SHARE"
)
for entry in "${STUBS[@]}"; do
    IFS='|' read -r ANE_ID DLL_NAME INIT_SYM FINAL_SYM PROFILE <<< "$entry"
    "$CC64" -shared -O2 -Wall \
        "${INC_FLAGS[@]}" \
        -DWF_ANE_ID="\"${ANE_ID}\"" \
        -DWF_ANE_INIT="${INIT_SYM}" \
        -DWF_ANE_FINAL="${FINAL_SYM}" \
        -DWF_STUB_PROFILE="${PROFILE}" \
        "$WF_ROOT/anes-stubs/stub_ane.c" \
        -L"$COMMON_DIR" -lfre64 -static-libgcc \
        -o "$STAGE/kit/dlls/${DLL_NAME}"
done

echo "=== 2/4 Building asset-free WorldFlipperLauncher.exe & WorldFlipperSetup.exe ==="
WF_NO_ICON=1 "$WF_ROOT/launcher/build_launcher.sh" "$STAGE/kit/WorldFlipperLauncher.exe"
WF_NO_ICON=1 "$WF_ROOT/setup/build_setup.sh" "$STAGE/WorldFlipperSetup.exe"

STRIP64="${STRIP64:-x86_64-w64-mingw32-strip}"
if command -v "$STRIP64" >/dev/null 2>&1; then
    echo "[kit] Stripping PE symbol tables..."
    "$STRIP64" --strip-unneeded "$STAGE/kit/dlls/"*.dll
    "$STRIP64" "$STAGE/kit/WorldFlipperLauncher.exe" "$STAGE/WorldFlipperSetup.exe"
fi

echo "=== 3/4 Copying descriptor and SWF patcher ==="
cp "$WF_ROOT/app/application.xml" "$STAGE/kit/application.xml"
cp "$WF_ROOT/scripts/patch_swf_medium.py" "$STAGE/kit/patch_swf_medium.py"
cp "$WF_ROOT/launcher/fonts/OFL.txt" "$STAGE/kit/Poppins-OFL.txt"

# The launcher's French switch needs FrenchPack.zip and FrenchPack-Dark.zip. They hold game text and pictures, so they are
# not in the repository: put them in FRENCH_PACK_DIR (see scripts/french_ui/README.md). Without them the kit is asset-free.
if [[ -n "${FRENCH_PACK_DIR:-}" ]]; then
    mkdir -p "$STAGE/kit/mods"
    cp "$FRENCH_PACK_DIR/FrenchPack.zip" "$FRENCH_PACK_DIR/FrenchPack-Dark.zip" "$STAGE/kit/mods/"
    KIT_NOTE="Includes the French language pack (game text and pictures) in kit\\mods."
else
    KIT_NOTE="No game assets included."
fi

cat > "$STAGE/README.txt" <<'EOF'
World Flipper (Windows x64) - Setup Kit
=======================================

This kit contains open-source binaries and scripts (no APK, SWF, icons,
library.swf, or Adobe AIR SDK files).

How to build your playable game (step-by-step wizard):
1. Extract this folder anywhere and double-click WorldFlipperSetup.exe.
2. Step 1 - APK & Install Folder: select your com.kakaogames.wdfp-0.0.81.81.apk and output folder.
3. Step 2 - Adobe AIR SDK: browse to an extracted AIR SDK 51.0.1.3 folder, or click
   "Download AIR SDK 51.0.1.3..." (asks you to accept Wipro's license first).
4. Step 3 - Server Mode:
   - Connect to Megaflipped (wafuri.duckdns.org:8000) -> skips straight to Install.
   - Custom server -> enter any server/CDN URL, then skips straight to Install.
   - Run locally (http://127.0.0.1:8000) -> opens Step 4 to download the Starpoint
     server from GitHub and optionally download the EN Android CDN from Google Drive.
5. Final step: click Install, then click "Launch Game".

Notes:
- Python 3 (optional but recommended) lets Setup run kit\patch_swf_medium.py
  for Medium asset scaling and widescreen UI/story fixes.
- When "Download EN Android CDN from Google Drive" is enabled, files are saved
  into <CDN Folder>\en\... (resumable; re-running skips already-downloaded files).
EOF
printf -- '- %s\n' "$KIT_NOTE" >> "$STAGE/README.txt"

echo "=== 4/4 Zipping $OUT_ZIP ==="
(
    cd "$KIT_ROOT"
    zip -q -r -9 "$OUT_ZIP" WorldFlipper-Setup-Kit
)
rm -rf "$STAGE"
ls -lh "$OUT_ZIP"
unzip -l "$OUT_ZIP"
