#!/usr/bin/env bash
# Shared environment and path defaults for wf-windows build scripts.
# Override any variable via environment or an optional gitignored $WF_ROOT/build.env file.

WF_ENV_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WF_ROOT="${WF_ROOT:-$(cd "$WF_ENV_DIR/.." && pwd)}"

if [[ -f "$WF_ROOT/build.env" ]]; then
    # shellcheck disable=SC1090
    source "$WF_ROOT/build.env"
fi

BUILD_DIR="${BUILD_DIR:-$WF_ROOT/build}"
EXT_DIR="${EXT_DIR:-$BUILD_DIR/ext}"
OUT_DIR="${OUT_DIR:-$BUILD_DIR/WorldFlipper}"
APK_EXTRACT_DIR="${APK_EXTRACT_DIR:-$BUILD_DIR/apk-extract}"
ICONS_DIR="${ICONS_DIR:-$BUILD_DIR/icons}"
WINEPREFIX="${WINEPREFIX:-$BUILD_DIR/wineprefix}"
DIST_ROOT="${DIST_ROOT:-$BUILD_DIR/dist}"

# AIR SDK & APK (user-supplied; auto-detected from ./input/ if omitted)
AIR_SDK="${AIR_SDK:-}"
APK="${APK:-}"

# Server mode: "multiplayer" (dns.worldfp.com) or "local" (http://127.0.0.1:8000)
SERVER_MODE="${SERVER_MODE:-multiplayer}"
DEFAULT_MULTIPLAYER_SERVER="https://dns.worldfp.com"
DEFAULT_MULTIPLAYER_CDN="https://dns.worldfp.com/patch/Live/2.0.0"
DEFAULT_LOCAL_SERVER="http://127.0.0.1:8000"
DEFAULT_LOCAL_CDN="http://127.0.0.1:8000/patch/Live/2.0.0"

if [[ -z "${SERVER_URL:-}" ]]; then
    if [[ "$SERVER_MODE" == "local" ]]; then
        SERVER_URL="$DEFAULT_LOCAL_SERVER"
    else
        SERVER_URL="$DEFAULT_MULTIPLAYER_SERVER"
    fi
fi
if [[ -z "${CDN_URL:-}" ]]; then
    if [[ "$SERVER_MODE" == "local" ]]; then
        CDN_URL="$DEFAULT_LOCAL_CDN"
    else
        CDN_URL="$DEFAULT_MULTIPLAYER_CDN"
    fi
fi

# Public Google Drive CDN mirror (Android EN)
GDRIVE_CDN_URL="${GDRIVE_CDN_URL:-https://drive.google.com/drive/folders/1PgGPYsh5q2cBZ2wZpCAZD6SWE0PTKARq}"

# Toolchain defaults
CC64="${CC64:-x86_64-w64-mingw32-gcc}"
WINDRES64="${WINDRES64:-x86_64-w64-mingw32-windres}"
NM64="${NM64:-x86_64-w64-mingw32-nm}"

wf_is_windows_shell() {
    case "$(uname -s 2>/dev/null || echo unknown)" in
        MINGW*|MSYS*|CYGWIN*) return 0 ;;
        *) return 1 ;;
    esac
}

wf_require_cmd() {
    local cmd="$1"
    local hint="${2:-}"
    if ! command -v "$cmd" >/dev/null 2>&1; then
        echo "ERROR: required command not found: $cmd${hint:+ ($hint)}" >&2
        return 1
    fi
}

wf_detect_air_sdk() {
    if [[ -n "$AIR_SDK" ]]; then
        return 0
    fi
    local candidate
    for candidate in "$WF_ROOT"/input/air-* "$WF_ROOT"/air-*; do
        if [[ -d "$candidate" && -f "$candidate/include/FlashRuntimeExtensions.h" ]]; then
            AIR_SDK="$candidate"
            return 0
        fi
    done
    return 1
}

wf_detect_apk() {
    if [[ -n "$APK" ]]; then
        return 0
    fi
    local candidate
    for candidate in "$WF_ROOT"/input/*.apk "$WF_ROOT"/*.apk; do
        if [[ -f "$candidate" ]]; then
            APK="$candidate"
            return 0
        fi
    done
    return 1
}

wf_resolve_icons_dir() {
    # Prefer freshly extracted icons in $ICONS_DIR, fall back to legacy $WF_ROOT/app/icons.
    if [[ -f "$ICONS_DIR/worldflipper.ico" ]]; then
        echo "$ICONS_DIR"
    elif [[ -f "$WF_ROOT/app/icons/worldflipper.ico" ]]; then
        echo "$WF_ROOT/app/icons"
    elif [[ -d "$ICONS_DIR" && -n "$(ls -A "$ICONS_DIR" 2>/dev/null)" ]]; then
        echo "$ICONS_DIR"
    elif [[ -d "$WF_ROOT/app/icons" && -n "$(ls -A "$WF_ROOT/app/icons" 2>/dev/null)" ]]; then
        echo "$WF_ROOT/app/icons"
    else
        echo "$ICONS_DIR"
    fi
}

wf_resolve_apk_extract_dir() {
    if [[ -f "$APK_EXTRACT_DIR/assets/worldflipper_android_release.swf" ]]; then
        echo "$APK_EXTRACT_DIR"
    elif [[ -f "$WF_ROOT/apk-extract/assets/worldflipper_android_release.swf" ]]; then
        echo "$WF_ROOT/apk-extract"
    else
        echo "$APK_EXTRACT_DIR"
    fi
}
