#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/env.sh"

wf_detect_air_sdk || {
    echo "ERROR: AIR_SDK not set and none detected in $WF_ROOT/input/air-*" >&2
    exit 1
}

CAPTIVE_DIR="$AIR_SDK/runtimes/air-captive/win"
AIR_INC="$AIR_SDK/include"
COMMON_DIR="$WF_ROOT/common"
EXTRACT_ROOT="$(wf_resolve_apk_extract_dir)"
ORIG_EXT_DIR="$EXTRACT_ROOT/assets/META-INF/AIR/extensions"
SRC_BUNDLE="${SRC_BUNDLE:-$OUT_DIR}"

WORK="${WIN32_BUILD_DIR:-$BUILD_DIR/win32}"
EXT32_DIR="$WORK/ext"
OUT32_DIR="$WORK/WorldFlipper32"
CC="i686-w64-mingw32-gcc"
DLLTOOL="i686-w64-mingw32-dlltool"
NM="i686-w64-mingw32-nm"

rm -rf "$WORK"
mkdir -p "$EXT32_DIR" "$OUT32_DIR/META-INF/AIR/extensions"
TMP="$(mktemp -d "$WORK/tmp.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

echo "=== 1. Generating 32-bit libfre32.a ==="
"$DLLTOOL" -d "$COMMON_DIR/fre64.def" -l "$WORK/libfre32.a"

write_catalog() {
    cat > "$1/catalog.xml" <<'CAT'
<?xml version="1.0" encoding="utf-8"?>
<swc xmlns="http://www.adobe.com/flash/swccatalog/9">
  <versions>
    <swc version="1.2" />
    <flex version="4.6.0" build="23201" minimumSupportedVersion="3.0.0" />
  </versions>
  <features><feature-script-deps /></features>
  <libraries><library path="library.swf"><script name="stub" mod="0" /></library></libraries>
  <files></files>
</swc>
CAT
}

write_ext_xml() {
    local pkg="$1" id="$2" dll="$3" init_sym="$4" final_sym="$5"
    cat > "$pkg/META-INF/ANE/extension.xml" <<EOF
<extension xmlns="http://ns.adobe.com/air/extension/51.0">
  <id>${id}</id>
  <versionNumber>1.0.0</versionNumber>
  <platforms>
    <platform name="Windows-x86">
      <applicationDeployment>
        <nativeLibrary>${dll}</nativeLibrary>
        <initializer>${init_sym}</initializer>
        <finalizer>${final_sym}</finalizer>
      </applicationDeployment>
    </platform>
    <platform name="default">
      <applicationDeployment />
    </platform>
  </platforms>
</extension>
EOF
}

pack_ane() {
    local pkg="$1" id="$2" dll_path="$3" init_sym="$4" final_sym="$5"
    local syms
    syms="$("$NM" -g --defined-only "$dll_path")"
    grep -qw "_${init_sym}\|${init_sym}" <<< "$syms" || { echo "ERROR: missing $init_sym in $dll_path" >&2; exit 1; }
    grep -qw "_${final_sym}\|${final_sym}" <<< "$syms" || { echo "ERROR: missing $final_sym in $dll_path" >&2; exit 1; }
    printf 'application/vnd.adobe.air-application-installer-package+zip' > "$pkg/mimetype"
    rm -f "$EXT32_DIR/${id}.ane"
    ( cd "$pkg" && zip -q -X -0 "$EXT32_DIR/${id}.ane" mimetype && zip -q -X -r "$EXT32_DIR/${id}.ane" catalog.xml library.swf META-INF )
    unzip -q -o "$EXT32_DIR/${id}.ane" -d "$OUT32_DIR/META-INF/AIR/extensions/${id}"
    echo "  OK: ${id} ($(basename "$dll_path"))"
}

echo "=== 2. Copying 32-bit captive AIR runtime + app files ==="
cp -r "$CAPTIVE_DIR/Adobe AIR" "$OUT32_DIR/Adobe AIR"
cp "$CAPTIVE_DIR/Adobe AIR/Versions/1.0/Resources/CaptiveAppEntry.exe" "$OUT32_DIR/WorldFlipper.exe"
cp "$WF_ROOT/app/application.xml" "$OUT32_DIR/META-INF/AIR/application.xml"
cp "$SRC_BUNDLE/worldflipper_android_release.swf" "$OUT32_DIR/worldflipper_android_release.swf"
cp "$SRC_BUNDLE/bundle.zip" "$OUT32_DIR/bundle.zip"
cp "$SRC_BUNDLE/bundle.zip.sha1" "$OUT32_DIR/bundle.zip.sha1"
cp -r "$SRC_BUNDLE/icons" "$OUT32_DIR/icons"

echo "=== 3. Building 32-bit pinball.assetDownload ==="
PKG="$TMP/pinball.assetDownload"
mkdir -p "$PKG/META-INF/ANE/default" "$PKG/META-INF/ANE/Windows-x86"
SWF="$ORIG_EXT_DIR/pinball.assetDownload/META-INF/ANE/default/library.swf"
cp "$SWF" "$PKG/library.swf"
cp "$SWF" "$PKG/META-INF/ANE/default/library.swf"
cp "$SWF" "$PKG/META-INF/ANE/Windows-x86/library.swf"
write_catalog "$PKG"
write_ext_xml "$PKG" "pinball.assetDownload" "wfassetdownload.dll" "AssetDownloadExtInitializer" "AssetDownloadExtFinalizer"
"$CC" -c -O2 -I"$WF_ROOT/ane-assetdownload/third_party" "$WF_ROOT/ane-assetdownload/third_party/miniz.c" -o "$TMP/miniz.o"
"$CC" -c -O2 -Wall -I"$COMMON_DIR" -I"$AIR_INC" -I"$WF_ROOT/ane-assetdownload/third_party" "$WF_ROOT/ane-assetdownload/asset_ane.c" -o "$TMP/asset_ane.o"
"$CC" -shared -O2 -Wall "$TMP/asset_ane.o" "$TMP/miniz.o" -L"$WORK" -lfre32 -lwinhttp -static-libgcc -Wl,--kill-at -o "$PKG/META-INF/ANE/Windows-x86/wfassetdownload.dll"
pack_ane "$PKG" "pinball.assetDownload" "$PKG/META-INF/ANE/Windows-x86/wfassetdownload.dll" "AssetDownloadExtInitializer" "AssetDownloadExtFinalizer"

echo "=== 4. Building 32-bit com.sesisoft.KakaoGameSdk ==="
PKG="$TMP/com.sesisoft.KakaoGameSdk"
mkdir -p "$PKG/META-INF/ANE/default" "$PKG/META-INF/ANE/Windows-x86"
SWF="$ORIG_EXT_DIR/com.sesisoft.KakaoGameSdk/META-INF/ANE/default/library.swf"
cp "$SWF" "$PKG/library.swf"
cp "$SWF" "$PKG/META-INF/ANE/default/library.swf"
cp "$SWF" "$PKG/META-INF/ANE/Windows-x86/library.swf"
write_catalog "$PKG"
write_ext_xml "$PKG" "com.sesisoft.KakaoGameSdk" "wfkakao.dll" "KakaoExtInitializer" "KakaoExtFinalizer"
"$CC" -shared -O2 -Wall -I"$COMMON_DIR" -I"$AIR_INC" "$WF_ROOT/ane-kakao/kakao_ane.c" -L"$WORK" -lfre32 -lwinhttp -ladvapi32 -static-libgcc -Wl,--kill-at -o "$PKG/META-INF/ANE/Windows-x86/wfkakao.dll"
pack_ane "$PKG" "com.sesisoft.KakaoGameSdk" "$PKG/META-INF/ANE/Windows-x86/wfkakao.dll" "KakaoExtInitializer" "KakaoExtFinalizer"

echo "=== 5. Building 13 32-bit stub ANEs ==="
ANES=(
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
    "com.digitalstrawberry.ane.share|wfstubshare.dll|WfStubShareInitializer|WfStubShareFinalizer|WF_PROFILE_NOOP"
)
for entry in "${ANES[@]}"; do
    IFS='|' read -r ANE_ID DLL_NAME INIT_SYM FINAL_SYM PROFILE <<< "$entry"
    PKG="$TMP/$ANE_ID"
    mkdir -p "$PKG/META-INF/ANE/default" "$PKG/META-INF/ANE/Windows-x86"
    if [[ "$ANE_ID" == "com.distriqt.InAppBilling" ]]; then
        SWF="$ORIG_EXT_DIR/${ANE_ID}/META-INF/ANE/Android-ARM64/library.swf"
    else
        SWF="$ORIG_EXT_DIR/${ANE_ID}/META-INF/ANE/default/library.swf"
    fi
    cp "$SWF" "$PKG/library.swf"
    cp "$SWF" "$PKG/META-INF/ANE/default/library.swf"
    cp "$SWF" "$PKG/META-INF/ANE/Windows-x86/library.swf"
    write_catalog "$PKG"
    write_ext_xml "$PKG" "$ANE_ID" "$DLL_NAME" "$INIT_SYM" "$FINAL_SYM"
    "$CC" -shared -O2 -Wall -I"$COMMON_DIR" -I"$AIR_INC" \
        -DWF_ANE_ID="\"${ANE_ID}\"" \
        -DWF_ANE_INIT="${INIT_SYM}" \
        -DWF_ANE_FINAL="${FINAL_SYM}" \
        -DWF_STUB_PROFILE="${PROFILE}" \
        "$WF_ROOT/anes-stubs/stub_ane.c" \
        -L"$WORK" -lfre32 -static-libgcc -Wl,--kill-at \
        -o "$PKG/META-INF/ANE/Windows-x86/${DLL_NAME}"
    pack_ane "$PKG" "$ANE_ID" "$PKG/META-INF/ANE/Windows-x86/${DLL_NAME}" "$INIT_SYM" "$FINAL_SYM"
done

cat > "$OUT32_DIR/starpoint.ini" <<EOF
[starpoint]
server_url=${SERVER_URL}
cdn_url=${CDN_URL}
app_id=561430
country=us
lang=en
skip_download=0
width=450
height=800
borderless=0
fullscreen=0
dxvk_hud=0
kb_controls=0
portable_cdn=0
EOF

echo "=== DONE ==="
du -sh "$OUT32_DIR"
command -v file >/dev/null 2>&1 && file "$OUT32_DIR/WorldFlipper.exe" "$OUT32_DIR/META-INF/AIR/extensions/pinball.assetDownload/META-INF/ANE/Windows-x86/wfassetdownload.dll" "$OUT32_DIR/META-INF/AIR/extensions/com.sesisoft.KakaoGameSdk/META-INF/ANE/Windows-x86/wfkakao.dll" || true
