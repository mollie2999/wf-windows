#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMMON_DIR="/home/theo/wf-windows/common"
AIR_INCLUDE="/mnt/sdb1/wf-windows-sdk/air-51.0.1.3/include"
ORIG_EXT_DIR="/home/theo/wf-windows/apk-extract/assets/META-INF/AIR/extensions"
CONSTANTS_JSON="/home/theo/wf-windows/docs/ane-constants.json"
OUT_EXT_DIR="/home/theo/wf-windows-build/ext"
WORK_DIR="/home/theo/wf-windows-build/tmp-stubs"
CC="x86_64-w64-mingw32-gcc"
NM="x86_64-w64-mingw32-nm"

mkdir -p "$OUT_EXT_DIR"
rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"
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
    "com.distriqt.Battery|wfstubbattery.dll|WfStubBatteryInitializer|WfStubBatteryFinalizer|WF_PROFILE_NOOP"
    "com.distriqt.Application|wfstubapplication.dll|WfStubApplicationInitializer|WfStubApplicationFinalizer|WF_PROFILE_NOOP"
    "com.digitalstrawberry.ane.share|wfstubshare.dll|WfStubShareInitializer|WfStubShareFinalizer|WF_PROFILE_NOOP"
)

for entry in "${ANES[@]}"; do
    IFS='|' read -r ANE_ID DLL_NAME INIT_SYM FINAL_SYM PROFILE <<< "$entry"
    if [[ "$ANE_ID" == "com.distriqt.InAppBilling" ]]; then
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
    cp "$ORIG_SWF" "${PKG_DIR}/META-INF/ANE/default/library.swf"
    cp "$ORIG_SWF" "${PKG_DIR}/META-INF/ANE/Windows-x86-64/library.swf"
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
    "$CC" -shared -O2 -Wall \
        -I"$COMMON_DIR" \
        -I"$AIR_INCLUDE" \
        -DWF_ANE_ID="\"${ANE_ID}\"" \
        -DWF_ANE_INIT="${INIT_SYM}" \
        -DWF_ANE_FINAL="${FINAL_SYM}" \
        -DWF_STUB_PROFILE="${PROFILE}" \
        "$SCRIPT_DIR/stub_ane.c" \
        -o "$DLL_OUT" \
        -L"$COMMON_DIR" -lfre64 -static-libgcc

    # Verify exported symbols exist in the compiled DLL.
    SYMS="$("$NM" -g --defined-only "$DLL_OUT")"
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
