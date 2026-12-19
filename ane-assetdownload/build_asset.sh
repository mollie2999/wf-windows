#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/../scripts/env.sh"

wf_detect_air_sdk || {
    echo "ERROR: AIR_SDK not set and none detected in $WF_ROOT/input/air-*" >&2
    exit 1
}

COMMON_DIR="$WF_ROOT/common"
AIR_INC="$AIR_SDK/include"
EXTRACT_ROOT="$(wf_resolve_apk_extract_dir)"
DEFAULT_SWF="$EXTRACT_ROOT/assets/META-INF/AIR/extensions/pinball.assetDownload/META-INF/ANE/default/library.swf"
OUT_ANE="$EXT_DIR/pinball.assetDownload.ane"

if [[ ! -f "$AIR_INC/FlashRuntimeExtensions.h" ]]; then
    echo "ERROR: FlashRuntimeExtensions.h not found under $AIR_INC" >&2
    exit 1
fi
if [[ ! -f "$DEFAULT_SWF" ]]; then
    echo "ERROR: missing library.swf: $DEFAULT_SWF (run ./build.sh or extract_apk.py first)" >&2
    exit 1
fi

mkdir -p "$BUILD_DIR" "$EXT_DIR"
STAGE_DIR="$(mktemp -d "$BUILD_DIR/asset_ane_stage.XXXXXX")"
trap 'rm -rf "$STAGE_DIR"' EXIT

mkdir -p "$STAGE_DIR/META-INF/ANE/default" "$STAGE_DIR/META-INF/ANE/Windows-x86-64"

echo "[build] Compiling miniz.o..."
"$CC64" -c -O2 -I"$SCRIPT_DIR/third_party" \
    "$SCRIPT_DIR/third_party/miniz.c" \
    -o "$STAGE_DIR/miniz.o"

echo "[build] Compiling asset_ane.o..."
"$CC64" -c -O2 -Wall -Wextra \
    -I"$COMMON_DIR" -I"$AIR_INC" -I"$SCRIPT_DIR/third_party" \
    "$SCRIPT_DIR/asset_ane.c" \
    -o "$STAGE_DIR/asset_ane.o"

echo "[build] Linking wfassetdownload.dll..."
"$CC64" -shared -O2 -Wall \
    "$STAGE_DIR/asset_ane.o" "$STAGE_DIR/miniz.o" \
    -L"$COMMON_DIR" -lfre64 -lwinhttp -static-libgcc \
    -o "$STAGE_DIR/META-INF/ANE/Windows-x86-64/wfassetdownload.dll"

cp "$DEFAULT_SWF" "$STAGE_DIR/META-INF/ANE/default/library.swf"
cp "$DEFAULT_SWF" "$STAGE_DIR/META-INF/ANE/Windows-x86-64/library.swf"
cp "$DEFAULT_SWF" "$STAGE_DIR/library.swf"
cat > "$STAGE_DIR/catalog.xml" <<'CAT'
<?xml version="1.0" encoding="utf-8"?>
<swc xmlns="http://www.adobe.com/flash/swccatalog/9">
  <versions>
    <swc version="1.2" />
    <flex version="4.6.0" build="23201" minimumSupportedVersion="3.0.0" />
  </versions>
  <features>
    <feature-script-deps />
  </features>
  <libraries>
    <library path="library.swf">
      <script name="stub" mod="0" />
    </library>
  </libraries>
  <files>
  </files>
</swc>
CAT

cat > "$STAGE_DIR/META-INF/ANE/extension.xml" <<'EOF'
<extension xmlns="http://ns.adobe.com/air/extension/51.0">
  <id>pinball.assetDownload</id>
  <versionNumber>1.0.0</versionNumber>
  <platforms>
    <platform name="Windows-x86-64">
      <applicationDeployment>
        <nativeLibrary>wfassetdownload.dll</nativeLibrary>
        <initializer>AssetDownloadExtInitializer</initializer>
        <finalizer>AssetDownloadExtFinalizer</finalizer>
      </applicationDeployment>
    </platform>
    <platform name="default">
      <applicationDeployment/>
    </platform>
  </platforms>
</extension>
EOF

echo "[build] Packaging $OUT_ANE..."
rm -f "$OUT_ANE"
(
    cd "$STAGE_DIR"
    zip -q -r -X "$OUT_ANE" library.swf catalog.xml META-INF
)

echo "[verify] Checking exported symbols..."
"$NM64" -g --defined-only "$STAGE_DIR/META-INF/ANE/Windows-x86-64/wfassetdownload.dll" \
    | grep -E "AssetDownloadExt(Initializer|Finalizer)"

echo "[verify] Testing zip integrity..."
unzip -t "$OUT_ANE" >/dev/null
ls -lh "$OUT_ANE" "$STAGE_DIR/META-INF/ANE/Windows-x86-64/wfassetdownload.dll"
