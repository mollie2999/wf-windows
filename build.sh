#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$SCRIPT_DIR/scripts/env.sh"

DOWNLOAD_CDN=0
CDN_DIR_ARG=""
CDN_PROFILE="android_medium"
MAKE_ZIP=0
SKIP_BRAND="${SKIP_BRAND:-0}"
SERVER_MODE_SET=0
SERVER_URL_SET=0
CDN_URL_SET=0

usage() {
    cat <<EOF
Usage: ./build.sh [options]

Builds World Flipper Windows x64 from your own APK and Adobe AIR SDK 51.0.1.3.

Options:
  --apk PATH            Path to com.kakaogames.wdfp-0.0.81.81.apk
  --air-sdk PATH        Path to extracted Adobe AIR SDK 51.0.1.3
  --out PATH            Output bundle directory (default: \$BUILD_DIR/WorldFlipper)
  --server MODE         "multiplayer" (dns.worldfp.com) or "local" (127.0.0.1:8000)
  --server-url URL      Override starpoint.ini server_url
  --cdn-url URL         Override starpoint.ini cdn_url
  --download-cdn        Download EN Android CDN archives from Google Drive
  --cdn-dir PATH        Destination .cdn root directory (default: \$OUT_DIR/.cdn)
  --cdn-profile NAME    android_medium (default) or all
  --gdrive-url URL      Override Google Drive CDN folder URL
  --skip-brand          Skip embedding icon/VERSIONINFO into WorldFlipper.exe
  --zip                 Also create a shareable zip via scripts/build-dist.sh
  -h, --help            Show this help

Environment / build.env overrides:
  AIR_SDK, APK, BUILD_DIR, EXT_DIR, OUT_DIR, ICONS_DIR, WINEPREFIX, DIST_ROOT,
  SERVER_MODE, SERVER_URL, CDN_URL, GDRIVE_CDN_URL

Tip: On Windows, you can also run WorldFlipperSetup.exe (native Win32 GUI).
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --apk)         APK="$2"; shift 2 ;;
        --air-sdk)     AIR_SDK="$2"; shift 2 ;;
        --out)         OUT_DIR="$2"; shift 2 ;;
        --server)      SERVER_MODE="$2"; SERVER_MODE_SET=1; shift 2 ;;
        --server-url)  SERVER_URL="$2"; SERVER_URL_SET=1; shift 2 ;;
        --cdn-url)     CDN_URL="$2"; CDN_URL_SET=1; shift 2 ;;
        --download-cdn) DOWNLOAD_CDN=1; shift ;;
        --cdn-dir)     CDN_DIR_ARG="$2"; shift 2 ;;
        --cdn-profile) CDN_PROFILE="$2"; shift 2 ;;
        --gdrive-url)  GDRIVE_CDN_URL="$2"; shift 2 ;;
        --skip-brand)  SKIP_BRAND=1; shift ;;
        --zip)         MAKE_ZIP=1; shift ;;
        -h|--help)     usage; exit 0 ;;
        *) echo "ERROR: unknown option: $1" >&2; usage >&2; exit 1 ;;
    esac
done

# Validate server mode and recompute URLs if user passed --server without explicit URLs.
if [[ "$SERVER_MODE" != "multiplayer" && "$SERVER_MODE" != "local" ]]; then
    echo "ERROR: --server must be 'multiplayer' or 'local' (got: $SERVER_MODE)" >&2
    exit 1
fi
if [[ "$SERVER_MODE_SET" -eq 1 ]]; then
    if [[ "$SERVER_MODE" == "local" ]]; then
        [[ "$SERVER_URL_SET" -eq 0 ]] && SERVER_URL="$DEFAULT_LOCAL_SERVER"
        [[ "$CDN_URL_SET" -eq 0 ]] && CDN_URL="$DEFAULT_LOCAL_CDN"
    else
        [[ "$SERVER_URL_SET" -eq 0 ]] && SERVER_URL="$DEFAULT_MULTIPLAYER_SERVER"
        [[ "$CDN_URL_SET" -eq 0 ]] && CDN_URL="$DEFAULT_MULTIPLAYER_CDN"
    fi
elif [[ -t 0 && "$SERVER_URL_SET" -eq 0 && "$CDN_URL_SET" -eq 0 ]]; then
    echo "Choose server mode:"
    echo "  1) Connect to multiplayer server (dns.worldfp.com) [default]"
    echo "  2) Run locally (http://127.0.0.1:8000)"
    read -r -p "Selection [1]: " choice
    case "${choice:-1}" in
        2|local|Local)
            SERVER_MODE="local"
            SERVER_URL="$DEFAULT_LOCAL_SERVER"
            CDN_URL="$DEFAULT_LOCAL_CDN"
            read -r -p "Download EN Android CDN from Google Drive now? [y/N]: " dl_choice
            if [[ "${dl_choice,,}" == "y" || "${dl_choice,,}" == "yes" ]]; then
                DOWNLOAD_CDN=1
            fi
            ;;
        *)
            SERVER_MODE="multiplayer"
            SERVER_URL="$DEFAULT_MULTIPLAYER_SERVER"
            CDN_URL="$DEFAULT_MULTIPLAYER_CDN"
            ;;
    esac
fi

echo "=== Preflight Checks ==="
wf_require_cmd python3 "install Python 3"
wf_require_cmd zip "install zip"
wf_require_cmd unzip "install unzip"
wf_require_cmd "$CC64" "install mingw-w64"
wf_require_cmd "$WINDRES64" "install mingw-w64"
wf_require_cmd "$NM64" "install mingw-w64"

if ! wf_detect_apk; then
    if [[ -t 0 ]]; then
        read -r -p "Path to com.kakaogames.wdfp-0.0.81.81.apk: " APK
    else
        echo "ERROR: APK not specified. Pass --apk /path/to/com.kakaogames.wdfp-0.0.81.81.apk or place it in ./input/." >&2
        exit 1
    fi
fi

if ! wf_detect_air_sdk; then
    if [[ -t 0 ]]; then
        read -r -p "Path to extracted Adobe AIR SDK 51.0.1.3: " AIR_SDK
    else
        echo "ERROR: AIR SDK not specified. Pass --air-sdk /path/to/air-51.0.1.3 or place it in ./input/air-51.0.1.3." >&2
        exit 1
    fi
fi

if [[ ! -f "$AIR_SDK/include/FlashRuntimeExtensions.h" ]]; then
    echo "ERROR: Invalid AIR SDK (missing include/FlashRuntimeExtensions.h): $AIR_SDK" >&2
    exit 1
fi
if [[ ! -d "$AIR_SDK/runtimes/air-captive/win64" ]]; then
    echo "ERROR: Invalid AIR SDK (missing runtimes/air-captive/win64): $AIR_SDK" >&2
    exit 1
fi
if [[ -f "$AIR_SDK/air-sdk-description.xml" ]]; then
    AIR_VER="$(python3 -c '
import xml.etree.ElementTree as ET, sys
try:
    r = ET.parse(sys.argv[1]).getroot()
    v = (r.findtext("version") or "").strip()
    b = (r.findtext("build") or "").strip()
    print(f"{v}.{b}" if b else v)
except Exception:
    print("")
' "$AIR_SDK/air-sdk-description.xml")"
    if [[ -n "$AIR_VER" && "$AIR_VER" != "51.0.1.3" ]]; then
        echo "WARNING: Expected AIR SDK 51.0.1.3, detected '$AIR_VER'. Continuing anyway." >&2
    else
        echo "[sdk] AIR SDK $AIR_VER OK ($AIR_SDK)"
    fi
fi

export AIR_SDK APK BUILD_DIR EXT_DIR OUT_DIR APK_EXTRACT_DIR ICONS_DIR WINEPREFIX DIST_ROOT
export SERVER_MODE SERVER_URL CDN_URL GDRIVE_CDN_URL SKIP_BRAND

echo "=== 1/5 Extract & Validate APK ==="
python3 "$WF_ROOT/scripts/extract_apk.py" \
    --apk "$APK" \
    --extract-dir "$APK_EXTRACT_DIR" \
    --icons-dir "$ICONS_DIR"

echo "=== 2/5 Build Windows x64 ANEs ==="
"$WF_ROOT/ane-assetdownload/build_asset.sh"
"$WF_ROOT/ane-kakao/build_kakao.sh"
"$WF_ROOT/anes-stubs/build_stubs.sh"

echo "=== 3/5 Package Bundle & Launcher ==="
"$WF_ROOT/scripts/package.sh"

if [[ -f "$WF_ROOT/setup/build_setup.sh" ]]; then
    echo "=== 4/5 Build Setup GUI (WorldFlipperSetup.exe) ==="
    "$WF_ROOT/setup/build_setup.sh" "$BUILD_DIR/WorldFlipperSetup.exe" || \
        echo "WARNING: Failed to build WorldFlipperSetup.exe (continuing)." >&2
fi

if [[ "$DOWNLOAD_CDN" -eq 1 ]]; then
    CDN_DEST="${CDN_DIR_ARG:-$OUT_DIR/.cdn}"
    echo "=== 5/5 Download EN Android CDN from Google Drive ==="
    python3 "$WF_ROOT/scripts/download_cdn.py" \
        --url "$GDRIVE_CDN_URL" \
        --dest "$CDN_DEST" \
        --profile "$CDN_PROFILE"
fi

if [[ "$MAKE_ZIP" -eq 1 ]]; then
    echo "=== Creating Shareable Zip ==="
    SRC_DIR="$OUT_DIR" "$WF_ROOT/scripts/build-dist.sh"
fi

echo ""
echo "=== BUILD COMPLETE ==="
echo "  Output:      $OUT_DIR"
echo "  Server mode: $SERVER_MODE ($SERVER_URL)"
echo "  CDN URL:     $CDN_URL"
if [[ "$DOWNLOAD_CDN" -eq 1 ]]; then
    echo "  Local CDN:   ${CDN_DIR_ARG:-$OUT_DIR/.cdn}"
fi
if wf_is_windows_shell; then
    echo "  Launch:      run $OUT_DIR\\WorldFlipperLauncher.exe"
else
    echo "  Launch:      OUT_DIR=\"$OUT_DIR\" ./scripts/run-wine.sh"
fi
