# World Flipper — Windows x64 Client (Starpoint)

Native Windows x64 Adobe AIR captive-runtime wrapper for **World Flipper Global (`0.0.81`)**, targeting either the public [Starpoint](https://github.com/mollie2999/starpoint) multiplayer server (`dns.worldfp.com`) or your own local Starpoint server (direct HTTP/HTTPS without mitmproxy or DNS redirection).

> **Disclaimer:** This repository contains **source code, stubs, patchers, and build scripts only**. No copyrighted game assets, SWFs, APKs, extracted icons, Adobe AIR SDK binaries, or prebuilt executables are included. The release kit additionally carries the French language pack, which contains text and pictures from the official French version. You must supply your own legal copy of the Android APK (`com.kakaogames.wdfp` `0.0.81.81`) and Adobe AIR SDK `51.0.1.3`.

## Quickstart

### Option A — Windows GUI Setup (`WorldFlipperSetup.exe`)

For Windows users with zero compilers installed (using a `WorldFlipper-Setup-Kit.zip` built via `./scripts/build-setup-kit.sh`):

1. Extract `WorldFlipper-Setup-Kit.zip` and double-click **`WorldFlipperSetup.exe`**.
2. **Step 1 — APK & Install Folder:** select your **`com.kakaogames.wdfp-0.0.81.81.apk`** and output folder (default: `.\WorldFlipper`).
3. **Step 2 — Adobe AIR SDK 51.0.1.3:** browse to an existing SDK folder, or click **Download AIR SDK 51.0.1.3...** (reads & accepts Wipro's license first, then fetches only the required `win64` files from `airsdk.wxlift.com`).
4. **Step 3 — Server Mode:**
   - **Connect to Megaflipped (`wafuri.duckdns.org:8000`)** — skips straight to **Install** (game downloads assets from the server on first launch).
   - **Custom server** — enter any server/CDN URL, then skips straight to **Install**.
   - **Run locally (`http://127.0.0.1:8000`)** — opens **Step 4 — Local Server & CDN** with a **Download Starpoint** button (`mollie2999/starpoint` from GitHub) and Google Drive EN Android CDN download (`https://drive.google.com/drive/folders/1PgGPYsh5q2cBZ2wZpCAZD6SWE0PTKARq`).
5. Click **Install**, then click **Launch Game**.

*(Python 3 is optional on Windows, but recommended so Setup can run `kit\patch_swf_medium.py` for Medium asset scaling and widescreen UI/story fixes.)*

### Option B — One-Command CLI Build (`./build.sh`, Linux / WSL / MSYS2)

Prerequisites:
- `x86_64-w64-mingw32-gcc`, `x86_64-w64-mingw32-windres`, `x86_64-w64-mingw32-nm`
- `python3`, `zip`, `unzip`
- Optional: Pillow or ImageMagick (`magick`/`convert`) for resized app icons; `wine` for EXE branding & running on Linux

Build everything in one command:

```bash
# Connect to the public multiplayer server (dns.worldfp.com)
./build.sh \
  --apk /path/to/com.kakaogames.wdfp-0.0.81.81.apk \
  --air-sdk /path/to/air-51.0.1.3 \
  --server multiplayer

# Run locally + automatically download EN Android CDN from Google Drive
./build.sh \
  --apk /path/to/com.kakaogames.wdfp-0.0.81.81.apk \
  --air-sdk /path/to/air-51.0.1.3 \
  --server local \
  --download-cdn
```

You can also drop your APK and `air-51.0.1.3/` folder inside `./input/` and just run `./build.sh` — it auto-detects both and prompts you to choose multiplayer vs local server mode.

To override paths persistently without editing any tracked script, create a gitignored `build.env`:

```bash
AIR_SDK=/path/to/air-51.0.1.3
APK=/path/to/com.kakaogames.wdfp-0.0.81.81.apk
BUILD_DIR=/path/to/build
```

### Build an Asset-Free Setup Kit (for sharing with other users)

```bash
AIR_SDK=/path/to/air-51.0.1.3 ./scripts/build-setup-kit.sh
```

This creates `$DIST_ROOT/WorldFlipper-Setup-Kit.zip` containing only our compiled DLLs, `WorldFlipperSetup.exe`, `WorldFlipperLauncher.exe`, `application.xml`, and `patch_swf_medium.py` — **no** APK, SWF, `library.swf`, icons, or AIR SDK files. Set `FRENCH_PACK_DIR` to a folder with the two `FrenchPack*.zip` files to include the French pack, as releases do.

## What's Inside

| Path | Purpose |
| --- | --- |
| `build.sh` | Single-command CLI builder (preflight checks, extract, icons, ANEs, SWF patch, bundle, setup GUI, optional CDN download) |
| `setup/` | Native Win32 GUI installer (`WorldFlipperSetup.exe`) with APK validation, WIC icon generation, ANE assembly, server-mode picker, and WinHTTP Google Drive CDN downloader |
| `launcher/` | Win32 GUI launcher (`WorldFlipperLauncher.exe`) for resolution scaling, borderless fullscreen, DXVK HUD, keyboard controls, and client-side mod management (`mods\*.zip`) |
| `ane-assetdownload/` | Windows x64 replacement for `pinball.assetDownload` (WinHTTP downloader + `miniz`) |
| `ane-kakao/` | Windows x64 replacement for `com.sesisoft.KakaoGameSdk` (guest/device auth directly against Starpoint) |
| `anes-stubs/` | 13 Windows x64 stub ANEs (`InAppBilling`, `screen`, `gxshield`, `PushService`, `SingularSdk`, etc.) |
| `common/` | Shared FRE helpers (`fre_helpers.h`, `fre64.def`, `libfre64.a`) |
| `app/` | `application.xml` descriptor and game executable resource file (`game_res.rc`) |
| `scripts/` | `env.sh`, `extract_apk.py`, `download_cdn.py`, `patch_swf_medium.py`, `package.sh`, `brand_game_exe.sh`, `build-setup-kit.sh`, `build-dist.sh`, `build_win32.sh`, `run-wine.sh` |
| `docs/` | ANE constants and port notes |

## Useful Flags & Scripts

- `./build.sh --help` — see all options (`--out`, `--server-url`, `--cdn-url`, `--cdn-dir`, `--cdn-profile`, `--gdrive-url`, `--skip-brand`, `--zip`).
- `python3 ./scripts/download_cdn.py --dest /path/to/.cdn --list-only` — inspect EN Android CDN archive folders on Google Drive without downloading.
- `./scripts/build-dist.sh` — zip a packaged bundle without personal `starpoint_device.txt` or `wf_windows.log`.
- `./scripts/run-wine.sh` — launch on Linux via Wine + DXVK (`--direct` skips the launcher).

## Configuration (`starpoint.ini`)

```ini
[starpoint]
server_url=https://dns.worldfp.com
cdn_url=https://dns.worldfp.com/patch/Live/2.0.0
app_id=561430
country=us
lang=en
skip_download=0
width=540
height=960
borderless=0
fullscreen=0
french=0
kb_controls=1
portable_cdn=0
```

- **Windows:** Extract the bundle and run `WorldFlipperLauncher.exe`.
- **Launcher look:** the buttons, switches, tabs and icons are the game's own. Setup takes them out of the APK's `bundle.zip` into `launcher_ui.dat` (the launcher does it on first start otherwise); without `bundle.zip` the launcher draws plain controls. Nothing from the game is included in this repository. The font is [Poppins](launcher/fonts/OFL.txt) (SIL OFL).
- **Controls (toggleable in launcher or live with `F1`):**
  - `Space` / `Z` / `X` / `Up` / `Down`: Flip & dash (hold supported)
  - `Q` / `Left`, `E` / `Right`: Left / right side flip
  - `1` / `2` / `3`: Unit skills 1 / 2 / 3 (click + swipe up)
  - Normalized hit positions can be tuned under `[controls]` in `starpoint.ini`.
- **Mods:** Open the `Mods` tab in the launcher to add/enable/reorder Starpoint-format mod `.zip` files (`production/<bucket>/<2hex>/<hash>`). Mods are stored under `mods\` next to `WorldFlipper.exe` and applied client-side with automatic vanilla backups. Backups are kept with the game data they belong to (`%APPDATA%\com.kakaogames.wdfp\mods_backup\`, or `mods\.backup\` when the data is stored next to `WorldFlipper.exe`).
- **Dark mode:** Start the game once and let its download finish, then click `Dark mode` in the launcher. It builds `mods\DarkModeUI.zip` from your own game files (a few seconds) and rebuilds it after game data updates. The data is looked up in `%APPDATA%\com.kakaogames.wdfp\Local Store\asset_download` and next to `WorldFlipper.exe`.
- **French:** Turn on `French (français)` in the launcher. It brings back Kakao's official French (dropped in April 2022): menus, tutorial, the story of worlds 1-7, several events, and their pictures. The rest stays English. Setup installs it as `mods\FrenchPack.zip`; see [scripts/french_ui](scripts/french_ui/README.md).
- **Several windows:** Run `WorldFlipperLauncher.exe` again while the game is open to get another window. Each window has its own account: windows 2 and up keep theirs in `%APPDATA%\com.kakaogames.wdfp.2`, `.3` and so on, start as a new guest, and can sign in under `Server` > `Account / Save`. The game data and mods are shared, so close every window before changing mods, French or dark mode.
- **Account ID & logs:** Stored in `%APPDATA%\com.kakaogames.wdfp\starpoint_device.txt`; runtime log is written to `wf_windows.log` beside `WorldFlipper.exe`.

## Server Compatibility

Works with [mollie2999/starpoint](https://github.com/mollie2999/starpoint) (includes Docker setup, co-op with COM bots on TCP port `18888`, WF JukeBox comics, and practice quests).

## Third-Party Code

- `ane-assetdownload/third_party/miniz.{c,h}` — `miniz` (MIT, see `ane-assetdownload/third_party/LICENSE`).
