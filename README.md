# World Flipper — Windows x64 Client (Starpoint)

Native Windows x64 Adobe AIR captive-runtime wrapper for **World Flipper Global (`0.0.81`)**, targeting a self-hosted [Starpoint](https://github.com/mollie2999/starpoint) server (including direct HTTP/HTTPS without mitmproxy or DNS redirection).

> **Disclaimer:** This repository contains **source code, stubs, patchers, and build scripts only**. No copyrighted game assets, SWFs, APKs, extracted icons, Adobe AIR SDK binaries, or prebuilt executables are included. You must supply your own legal copy of the Android APK (`com.kakaogames.wdfp` `0.0.81.81`) and Adobe AIR SDK `51.0.1.3`.

## What's Inside

| Path | Purpose |
| --- | --- |
| `ane-assetdownload/` | Windows x64 replacement for `pinball.assetDownload` (WinHTTP downloader + `miniz`) |
| `ane-kakao/` | Windows x64 replacement for `com.sesisoft.KakaoGameSdk` (guest/device auth directly against Starpoint) |
| `anes-stubs/` | 13 Windows x64 stub ANEs (`InAppBilling`, `screen`, `gxshield`, `PushService`, `SingularSdk`, etc.) |
| `common/` | Shared FRE helpers (`fre_helpers.h`, `fre64.def`, `libfre64.a`) |
| `app/` | `application.xml` descriptor and game executable resource file (`game_res.rc`) |
| `launcher/` | Win32 GUI launcher (`WorldFlipperLauncher.exe`) for resolution scaling, borderless fullscreen, DXVK HUD, keyboard controls, and client-side mod management (`mods\*.zip`) |
| `scripts/` | SWF patcher (`patch_swf_medium.py`), packaging (`package.sh`), EXE branding (`brand_game_exe.sh`, `patch_exe_res.c`), Wine runner (`run-wine.sh`), and friend-zip builder (`build-dist.sh`) |
| `docs/` | ANE constants and port notes |

## Prerequisites (Linux Cross-Build)

- `x86_64-w64-mingw32-gcc`, `x86_64-w64-mingw32-windres`, `x86_64-w64-mingw32-nm` (MinGW-w64 toolchain)
- `python3`, `zip`, `unzip`
- Adobe AIR SDK **`51.0.1.3`** (Harman) extracted locally
- `com.kakaogames.wdfp-0.0.81.81.apk`
- For running on Linux: `wine` (tested on Wine 11.x) + `dxvk` (Vulkan/D3D11)

## Setup & Build

The build scripts currently point at the following default paths — update them at the top of each script to match your machine:
- `AIR_SDK`: `/mnt/sdb1/wf-windows-sdk/air-51.0.1.3`
- `APK`: `/home/theo/Téléchargements/com.kakaogames.wdfp-0.0.81.81.apk`
- `OUT_DIR`: `/home/theo/wf-windows-build/WorldFlipper`
- `EXT_DIR`: `/home/theo/wf-windows-build/ext`
- `WF_ROOT`: `/home/theo/wf-windows`

### 1. Extract APK assets & icons

Extract the main SWF and original ANE `library.swf` files into `apk-extract/assets/`:

```bash
mkdir -p apk-extract/assets
unzip -q /path/to/com.kakaogames.wdfp-0.0.81.81.apk \
  'assets/worldflipper_android_release.swf' \
  'assets/META-INF/AIR/extensions/*' \
  -d apk-extract/
```

Provide app icons under `app/icons/` (`icon_16.png`, `icon_32.png`, `icon_48.png`, `icon_128.png`, `icon_256.png`, and `worldflipper.ico`) — e.g. resized from the APK's launcher icon using ImageMagick.

### 2. Build the Windows x64 ANEs

```bash
./ane-assetdownload/build_asset.sh
./ane-kakao/build_kakao.sh
./anes-stubs/build_stubs.sh
```

This outputs all 15 `.ane` archives into `/home/theo/wf-windows-build/ext/`.

### 3. Package the Windows bundle

```bash
./scripts/package.sh
```

This copies the captive AIR `win64` runtime, applies `scripts/patch_swf_medium.py` (selects `ImageScale.Medium`, keeps widescreen native aspect ratio without portrait swap, centers story portraits/dialogue balloons, and widens clipped widescreen UI/backgrounds), brands `WorldFlipper.exe`, builds `WorldFlipperLauncher.exe`, unpacks all ANEs, and writes a default `starpoint.ini`.

### 4. Build a shareable zip (optional)

```bash
./scripts/build-dist.sh
```

Edit `server_url` / `cdn_url` inside `scripts/build-dist.sh` to point to your public Starpoint HTTPS endpoint. The script omits local UUID/logs (`starpoint_device.txt`, `wf_windows.log`) so each player gets their own account.

## Configuration (`starpoint.ini`)

```ini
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
fullscreen=0
dxvk_hud=0
kb_controls=1
```

- **Windows:** Extract the bundle and run `WorldFlipperLauncher.exe`.
- **Linux (Wine + DXVK):** Run `./scripts/run-wine.sh` (or `./scripts/run-wine.sh --direct` to skip the launcher).
- **Controls (toggleable in launcher or live with `F1`):**
  - `Space` / `Z` / `X` / `Up` / `Down`: Flip & dash (hold supported)
  - `Q` / `Left`, `E` / `Right`: Left / right side flip
  - `1` / `2` / `3`: Unit skills 1 / 2 / 3 (click + swipe up)
  - Normalized hit positions can be tuned under `[controls]` in `starpoint.ini`.
- **Mods:** Click `Mods...` in the launcher to add/enable/reorder Starpoint-format mod `.zip` files (`production/<bucket>/<2hex>/<hash>`). Mods are stored under `mods\` next to `WorldFlipper.exe` and applied client-side with automatic vanilla backups in `mods\.backup\` so disabling, reordering, or clicking `Restore Vanilla` cleanly reverts them (and base game version updates discard stale backups automatically).
- **Account ID & logs:** Stored in `%APPDATA%\com.kakaogames.wdfp\starpoint_device.txt`; runtime log is written to `wf_windows.log` beside `WorldFlipper.exe`.

## Server Compatibility

Works with [mollie2999/starpoint](https://github.com/mollie2999/starpoint) (includes Docker setup, co-op with COM bots on TCP port `18888`, WF JukeBox comics, and practice quests).

## Third-Party Code

- `ane-assetdownload/third_party/miniz.{c,h}` — `miniz` (MIT, see `ane-assetdownload/third_party/LICENSE`).
