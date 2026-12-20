#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/../scripts/env.sh"

wf_detect_air_sdk || {
    echo "ERROR: AIR_SDK not set and none detected in $WF_ROOT/input/air-*" >&2
    exit 1
}

AIR_INC="$AIR_SDK/include"
EXTRACT_ROOT="$(wf_resolve_apk_extract_dir)"
DEFAULT_SWF="$EXTRACT_ROOT/assets/META-INF/AIR/extensions/com.sesisoft.KakaoGameSdk/META-INF/ANE/default/library.swf"
OUT_ANE="$EXT_DIR/com.sesisoft.KakaoGameSdk.ane"

if [[ ! -f "$AIR_INC/FlashRuntimeExtensions.h" ]]; then
    echo "ERROR: FlashRuntimeExtensions.h not found under $AIR_INC" >&2
    exit 1
fi
if [[ ! -f "$DEFAULT_SWF" ]]; then
    echo "ERROR: missing library.swf: $DEFAULT_SWF (run ./build.sh or extract_apk.py first)" >&2
    exit 1
fi

mkdir -p "$BUILD_DIR" "$EXT_DIR"
STAGE_DIR="$(mktemp -d "$BUILD_DIR/.kakao-stage.XXXXXX")"
trap 'rm -rf "$STAGE_DIR"' EXIT

mkdir -p "$STAGE_DIR/META-INF/ANE/default"
mkdir -p "$STAGE_DIR/META-INF/ANE/Windows-x86-64"

echo "[kakao] Compiling wfkakao.dll..."
"$CC64" -shared -O2 -Wall -Wextra \
    -I"$WF_ROOT/common" \
    -I"$AIR_INC" \
    "$SCRIPT_DIR/kakao_ane.c" "$SCRIPT_DIR/news_reader.c" \
    -o "$STAGE_DIR/META-INF/ANE/Windows-x86-64/wfkakao.dll" \
    -L"$WF_ROOT/common" -lfre64 -lwinhttp -ladvapi32 -lshell32 -lgdi32 -luser32 -static-libgcc

echo "[kakao] Staging library.swf, catalog.xml, and extension.xml..."
cp "$DEFAULT_SWF" "$STAGE_DIR/library.swf"
cp "$DEFAULT_SWF" "$STAGE_DIR/META-INF/ANE/default/library.swf"
cp "$DEFAULT_SWF" "$STAGE_DIR/META-INF/ANE/Windows-x86-64/library.swf"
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
	<id>com.sesisoft.KakaoGameSdk</id>
	<versionNumber>1.0.0</versionNumber>
	<platforms>
		<platform name="Windows-x86-64">
			<applicationDeployment>
				<nativeLibrary>wfkakao.dll</nativeLibrary>
				<initializer>KakaoExtInitializer</initializer>
				<finalizer>KakaoExtFinalizer</finalizer>
			</applicationDeployment>
		</platform>
		<platform name="default">
			<applicationDeployment />
		</platform>
	</platforms>
</extension>
EOF

echo "[kakao] Packaging $OUT_ANE..."
rm -f "$OUT_ANE"
(
    cd "$STAGE_DIR"
    zip -q -r -X "$OUT_ANE" META-INF library.swf catalog.xml
)

echo "[kakao] Verifying exports and archive..."
"$NM64" -g --defined-only "$STAGE_DIR/META-INF/ANE/Windows-x86-64/wfkakao.dll" | grep -E "KakaoExt(Initializer|Finalizer)"
unzip -t "$OUT_ANE" >/dev/null
ls -lh "$OUT_ANE"
