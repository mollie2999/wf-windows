#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/../scripts/env.sh"

wf_detect_air_sdk || {
    echo "ERROR: AIR_SDK not set and none detected in $WF_ROOT/input/air-*" >&2
    exit 1
}

COMMON_DIR="$WF_ROOT/common"
AIR_INCLUDE="$AIR_SDK/include"
EXTRACT_ROOT="$(wf_resolve_apk_extract_dir)"
ORIG_EXT_DIR="$EXTRACT_ROOT/assets/META-INF/AIR/extensions"
CONSTANTS_JSON="$WF_ROOT/docs/ane-constants.json"
OUT_EXT_DIR="$EXT_DIR"

if [[ ! -f "$AIR_INCLUDE/FlashRuntimeExtensions.h" ]]; then
    echo "ERROR: FlashRuntimeExtensions.h not found under $AIR_INCLUDE" >&2
    exit 1
fi
if [[ ! -d "$ORIG_EXT_DIR" ]]; then
    echo "ERROR: missing extracted extensions dir: $ORIG_EXT_DIR (run ./build.sh or extract_apk.py first)" >&2
    exit 1
fi

mkdir -p "$BUILD_DIR" "$OUT_EXT_DIR"
WORK_DIR="$(mktemp -d "$BUILD_DIR/tmp-stubs.XXXXXX")"
trap 'rm -rf "$WORK_DIR"' EXIT

# Verify stub_ane.c contains all PushService and SingularSdk constants from ane-constants.json.
python3 - "$CONSTANTS_JSON" "$SCRIPT_DIR/stub_ane.c" <<'PY'
import json, sys
with open(sys.argv[1], "r", encoding="utf-8") as f:
    data = json.load(f)
with open(sys.argv[2], "r", encoding="utf-8") as f:
    src = f.read()
for group in ("Tok_5c70296f", "Vemavij_8db7646d"):
    vals = list(data[group].values())
    missing = [v for v in vals if f'"{v}"' not in src]
    if missing:
        sys.exit(f"Missing constants from {group} in stub_ane.c: {missing}")
    print(f"Verified {len(vals)} constants from {group}")
PY

# Format: id|dll_name|init_sym|final_sym|profile_macro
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
    "com.digitalstrawberry.ane.share|wfstubshare.dll|WfStubShareInitializer|WfStubShareFinalizer|WF_PROFILE_SHARE"
)

for entry in "${ANES[@]}"; do
    IFS='|' read -r ANE_ID DLL_NAME INIT_SYM FINAL_SYM PROFILE <<< "$entry"
    # The default Battery library starts cmd.exe on every query, freezing the game for ~20 ms;
    # the Android one asks the native side.
    if [[ "$ANE_ID" == "com.distriqt.InAppBilling" || "$ANE_ID" == "com.distriqt.Battery" || "$ANE_ID" == "com.digitalstrawberry.ane.share" ]]; then
        ORIG_SWF="${ORIG_EXT_DIR}/${ANE_ID}/META-INF/ANE/Android-ARM64/library.swf"
    else
        ORIG_SWF="${ORIG_EXT_DIR}/${ANE_ID}/META-INF/ANE/default/library.swf"
    fi
    if [[ ! -f "$ORIG_SWF" ]]; then
        echo "ERROR: missing library.swf for ${ANE_ID}: ${ORIG_SWF}" >&2
        exit 1
    fi

    PKG_DIR="${WORK_DIR}/${ANE_ID}"
    mkdir -p "${PKG_DIR}/META-INF/ANE/default" "${PKG_DIR}/META-INF/ANE/Windows-x86-64"

    printf 'application/vnd.adobe.air-extension-package+zip' > "${PKG_DIR}/mimetype"
    cp "$ORIG_SWF" "${PKG_DIR}/library.swf"
    if [[ "$ANE_ID" == "com.digitalstrawberry.ane.share" ]]; then
        python3 - "${PKG_DIR}/library.swf" <<'PY'
import struct, sys, zlib
path = sys.argv[1]
data = open(path, "rb").read()
if data[:3] != b"CWS":
    sys.exit("Expected CWS library.swf for share ANE")
raw = bytearray(data[:8] + zlib.decompress(data[8:]))
# In Share.cinit, force ANDROID = true instead of Capabilities.manufacturer.indexOf("Android") > -1
needle = bytes.fromhex("6035f03066362c6646370124ffaf")
repl   = bytes.fromhex("26" + "02" * (len(needle) - 1))
idx = raw.find(needle)
if idx == -1:
    sys.exit("Could not find ANDROID manufacturer check in share library.swf")
raw[idx:idx+len(needle)] = repl
struct.pack_into("<I", raw, 4, len(raw))
out = bytes(raw[:8]) + zlib.compress(bytes(raw[8:]), 9)
open(path, "wb").write(out)
print(f"  patched share library.swf ANDROID=true at offset {idx}")
PY
    fi
    cp "${PKG_DIR}/library.swf" "${PKG_DIR}/META-INF/ANE/default/library.swf"
    cp "${PKG_DIR}/library.swf" "${PKG_DIR}/META-INF/ANE/Windows-x86-64/library.swf"
    cat > "${PKG_DIR}/catalog.xml" <<'CAT'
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

    cat > "${PKG_DIR}/META-INF/ANE/extension.xml" <<EOF
<extension xmlns="http://ns.adobe.com/air/extension/51.0">
  <id>${ANE_ID}</id>
  <versionNumber>1.0.0</versionNumber>
  <platforms>
    <platform name="Windows-x86-64">
      <applicationDeployment>
        <nativeLibrary>${DLL_NAME}</nativeLibrary>
        <initializer>${INIT_SYM}</initializer>
        <finalizer>${FINAL_SYM}</finalizer>
      </applicationDeployment>
    </platform>
    <platform name="default">
      <applicationDeployment />
    </platform>
  </platforms>
</extension>
EOF

    DLL_OUT="${PKG_DIR}/META-INF/ANE/Windows-x86-64/${DLL_NAME}"
    echo "Building ${ANE_ID} -> ${DLL_NAME} (${INIT_SYM} / ${FINAL_SYM})"
    "$CC64" -shared -O2 -Wall \
        -I"$COMMON_DIR" \
        -I"$AIR_INCLUDE" \
        -DWF_ANE_ID="\"${ANE_ID}\"" \
        -DWF_ANE_INIT="${INIT_SYM}" \
        -DWF_ANE_FINAL="${FINAL_SYM}" \
        -DWF_STUB_PROFILE="${PROFILE}" \
        "$SCRIPT_DIR/stub_ane.c" \
        -o "$DLL_OUT" \
        -L"$COMMON_DIR" -lfre64 -static-libgcc

    SYMS="$("$NM64" -g --defined-only "$DLL_OUT")"
    if ! grep -qw "$INIT_SYM" <<< "$SYMS"; then
        echo "ERROR: ${DLL_NAME} missing exported initializer ${INIT_SYM}" >&2
        exit 1
    fi
    if ! grep -qw "$FINAL_SYM" <<< "$SYMS"; then
        echo "ERROR: ${DLL_NAME} missing exported finalizer ${FINAL_SYM}" >&2
        exit 1
    fi
    echo "  exports OK: ${INIT_SYM}, ${FINAL_SYM}"

    OUT_ANE="${OUT_EXT_DIR}/${ANE_ID}.ane"
    rm -f "$OUT_ANE"
    (
        cd "$PKG_DIR"
        zip -q -X -0 "$OUT_ANE" mimetype
        zip -q -X -r "$OUT_ANE" catalog.xml library.swf META-INF
    )
    unzip -t "$OUT_ANE" > /dev/null
    echo "  packaged OK: ${OUT_ANE}"
done

echo "Done! Built ${#ANES[@]} stub ANEs in ${OUT_EXT_DIR}."
