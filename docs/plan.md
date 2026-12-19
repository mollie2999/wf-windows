# World Flipper Windows (AIR 51.0.1.3 x64) Port Implementation Plan

> **For agentic workers:** Parallel subagents build the three independent ANE groups against the shared `common/fre_helpers.h` and `common/libfre64.a`. Main session packages the captive-runtime Windows bundle and tests under `wine-11.23`.

**Goal:** Package the unmodified `assets/worldflipper_android_release.swf` (`0.0.81`) into a portrait 64-bit Windows Adobe AIR captive-runtime executable (`WorldFlipper.exe`) that connects directly to the local Starpoint server (`http://127.0.0.1:8000`) over plain HTTP and runs under Wine on Linux.

**Architecture:** Use Wipro Adobe AIR SDK `51.0.1.3` (`-target bundle -arch x64`, `extendedDesktop` profile) with native x86-64 Windows ANE DLLs cross-compiled via `x86_64-w64-mingw32-gcc`. All 13 non-login/non-download ANEs use minimal C stubs; `com.sesisoft.KakaoGameSdk` uses WinHTTP to call Starpoint's `/openapi/service/v4/auth/loginDevice` and supply `gameServerAddress`/`cdnAddress` from `starpoint.ini`; `pinball.assetDownload` downloads and extracts CDN archives with WinHTTP + `miniz` on a background Win32 thread.

**Tech Stack:** Wipro AIR SDK `51.0.1.3` (`adt.jar` on OpenJDK 27), `x86_64-w64-mingw32-gcc`, WinHTTP (`-lwinhttp`), `miniz 3.1.2`, `wine-11.23`.

## Global Constraints
- Target architecture: **`Windows-x86-64`** (`x86_64-w64-mingw32-gcc`), `-target bundle -arch x64`.
- **Disk budget:** `/` has only `6.1G` free — ALL SDK, `.ane`, build bundle, and Wine prefix files live under **`/mnt/sdb1/wf-windows-sdk/`** and **`/mnt/sdb1/wf-windows-build/`**. Small C sources/docs live in **`/home/theo/wf-windows/`**.
- Do **not** modify `worldflipper_android_release.swf` or `/home/theo/starpoint/`.
- Plain HTTP (`http://127.0.0.1:8000`) works natively via `KakaoGameSdk.KGAPPOPTION_GETGAMESERVERADDRESS` — no TLS cert, `/etc/hosts`, or Private DNS required.
- Portrait window: height `>= 1440` (e.g. `810×1440` or `720×1280` — prefer `810×1440` so `get_imageScale()` selects `Medium` assets matching our extracted CDN!).
- Shared import library: `/home/theo/wf-windows/common/libfre64.a` built from `/home/theo/wf-windows/common/fre64.def` against `Adobe AIR.dll`.
- Shared header: `/home/theo/wf-windows/common/fre_helpers.h`.
- Output `.ane` directory: `/mnt/sdb1/wf-windows-build/ext/`.
- All ANEs log init/calls/errors to `wf_windows.log` next to `WorldFlipper.exe`.

## Review Focus
- `KakaoGameSdk` async calls set `satofu = true` until a matching `StatusEvent` fires — every async function (including `KGLOG_WRITE*`) MUST dispatch a `StatusEvent` with matching `code` and valid JSON in `GETLASTRESULT`.
- `serverInfos` in `KGSESSION_LOADAPPINFOS` and `idpProfile` in `KGSESSION_START` MUST be **JSON-encoded strings**, and `isSuccess` / `isLoggedIn` MUST be string `"true"` (not boolean).
- `pinball.screen` `getDisplayCutoutInsets` MUST return a non-null `Vector.<Number>` (length 4 zeros), and `pinball.ane.getbuild` `getModel` MUST return a non-null `String`.
- `com.sesisoft.gxshield` `GXSHIELD_GET_DETECTED` MUST return `NULL`, and `"scanrisk"` MUST never be dispatched.
- `pinball.assetDownload` MUST run HTTP + unzip off the main thread (`CreateThread`) and only call `FREDispatchStatusEventAsync`, preventing ANR/freeze and reporting progress cleanly.

---

### Task 0: Shared FRE Import Library & Helpers (Main Session)
**Files:**
- Create: `/home/theo/wf-windows/common/fre64.def`
- Create: `/home/theo/wf-windows/common/libfre64.a`
- Create: `/home/theo/wf-windows/common/fre_helpers.h`
**Done when:** `libfre64.a` builds cleanly via `x86_64-w64-mingw32-dlltool` and exports all 38 `FRE*` symbols.

### Task 1: Stub ANEs (`anes-stubs`) — Parallel Subagent 1
**Files:**
- Create: `/home/theo/wf-windows/anes-stubs/stub_ane.c`
- Create: `/home/theo/wf-windows/anes-stubs/build_stubs.sh`
- Output: 13 `.ane` files in `/mnt/sdb1/wf-windows-build/ext/`:
  `com.sesisoft.gxshield.ane`, `pinball.checkapp.ane`, `pinball.ane.getbuild.ane`, `pinball.screen.ane`, `pinball.vibration.ane`, `com.sesisoft.PushService.ane`, `com.sesisoft.SingularSdk.ane`, `com.distriqt.GameServices.ane`, `com.distriqt.InAppBilling.ane`, `com.distriqt.Core.ane`, `com.distriqt.Battery.ane`, `com.distriqt.Application.ane`, `com.digitalstrawberry.ane.share.ane`.
**Interfaces:** Consumes `common/fre_helpers.h`, `common/libfre64.a`, `docs/ane-constants.json`, `apk-extract/assets/META-INF/AIR/extensions/<id>/`.
**Done when:** All 13 `.ane` zips exist with `Windows-x86-64` DLL + `default/library.swf` + valid `extension.xml` and zero compiler errors.

### Task 2: `com.sesisoft.KakaoGameSdk` Windows ANE (`ane-kakao`) — Parallel Subagent 2
**Files:**
- Create: `/home/theo/wf-windows/ane-kakao/kakao_ane.c`
- Create: `/home/theo/wf-windows/ane-kakao/build_kakao.sh`
- Output: `/mnt/sdb1/wf-windows-build/ext/com.sesisoft.KakaoGameSdk.ane`.
**Interfaces:** Consumes `common/fre_helpers.h`, `common/libfre64.a`, `docs/ane-constants.json` (all 56 `Fiqez_1e6edd89` constants). Calls `POST <server_url>/openapi/service/v4/auth/loginDevice` via WinHTTP.
**Done when:** Compiles cleanly with `-lwinhttp`, exports initializer/finalizer, handles all 56 functions + `starpoint.ini` + persistent `starpoint_device.txt`, and produces valid `.ane`.

### Task 3: `pinball.assetDownload` Windows ANE (`ane-assetdownload`) — Parallel Subagent 3
**Files:**
- Create: `/home/theo/wf-windows/ane-assetdownload/asset_ane.c`
- Create: `/home/theo/wf-windows/ane-assetdownload/build_asset.sh`
- Fetch: `miniz` (`miniz.c`/`miniz.h` 3.1.2) into `/home/theo/wf-windows/ane-assetdownload/third_party/`
- Output: `/mnt/sdb1/wf-windows-build/ext/pinball.assetDownload.ane`.
**Interfaces:** Consumes `common/fre_helpers.h`, `common/libfre64.a`. Implements `setMessageTexts`, `setTimeout`, `setDebugOauthKey`, `startDownload`, `getProgressRatio`, `finishDownload` and dispatches `completed`, `progress`, `error`, `ioError`, `timeout`, `cancel`. Also respects `skip_download=1` in `starpoint.ini` for rapid smoke testing.
**Done when:** Compiles cleanly with `-lwinhttp`, exports initializer/finalizer, and produces valid `.ane`.

### Task 4: Package & Test Under Wine (Main Session)
**Files:**
- Create: `/home/theo/wf-windows/app/application.xml`
- Create: `/home/theo/wf-windows/scripts/package.sh`
- Create: `/home/theo/wf-windows/scripts/run-wine.sh`
- Output: `/mnt/sdb1/wf-windows-build/WorldFlipper/WorldFlipper.exe` + `starpoint.ini`.
**Done when:** `adt -package -target bundle -arch x64` succeeds, `WorldFlipper.exe` launches under `wine-11.23`, `wf_windows.log` shows ANE init + Kakao login hitting `http://127.0.0.1:8000`, and we inspect visual output / errors live.
