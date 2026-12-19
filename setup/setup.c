#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <objbase.h>
#include <wincodec.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "miniz.h"
#include "gdrive_dl.h"
#include "air_sdk_dl.h"
#include "starpoint_dl.h"

/* Wizard pages */
enum {
    PAGE_APK = 0,
    PAGE_AIR = 1,
    PAGE_SERVER = 2,
    PAGE_LOCAL = 3,
    PAGE_INSTALL = 4,
    NUM_PAGES = 5
};

/* Control IDs */
#define ID_APK_EDIT       301
#define ID_APK_BROWSE     302
#define ID_OUT_EDIT       303
#define ID_OUT_BROWSE     304

#define ID_SDK_EDIT       311
#define ID_SDK_BROWSE     312
#define ID_SDK_DOWNLOAD   313

#define ID_SRV_MULTI      321
#define ID_SRV_CUSTOM     322
#define ID_SRV_LOCAL      323
#define ID_CUSTOM_SRV_URL 324
#define ID_CUSTOM_CDN_URL 325

#define ID_SP_DIR_EDIT    331
#define ID_SP_DIR_BROWSE  332
#define ID_SP_DOWNLOAD    333
#define ID_SRV_URL        334
#define ID_CDN_URL        335
#define ID_DL_CDN         336
#define ID_CDN_DIR_EDIT   337
#define ID_CDN_DIR_BROWSE 338
#define ID_DRIVE_URL      339

#define ID_STATUS         351
#define ID_PROGRESS       352
#define ID_LOG            353

#define ID_BACK           361
#define ID_NEXT           362
#define ID_CANCEL         363
#define ID_OPEN_OUT       364
#define ID_LAUNCH         365

#define IDC_LIC_READ_PDF  401
#define IDC_LIC_OPEN_WEB  402
#define IDC_LIC_AGREE     403
#define IDC_LIC_ACCEPT    404
#define IDC_LIC_CANCEL    405

#define WM_APP_LOG        (WM_APP + 1)
#define WM_APP_STATUS     (WM_APP + 2)
#define WM_APP_PROGRESS   (WM_APP + 3)
#define WM_APP_BUILD_DONE (WM_APP + 4)
#define WM_APP_AIR_DONE   (WM_APP + 5)
#define WM_APP_SP_DONE    (WM_APP + 6)

#define DEFAULT_MULTI_SERVER L"https://dns.worldfp.com"
#define DEFAULT_MULTI_CDN    L"https://dns.worldfp.com/patch/Live/2.0.0"
#define DEFAULT_LOCAL_SERVER L"http://127.0.0.1:8000"
#define DEFAULT_LOCAL_CDN    L"http://127.0.0.1:8000/patch/Live/2.0.0"
#define DEFAULT_DRIVE_URL    L"https://drive.google.com/drive/folders/1PgGPYsh5q2cBZ2wZpCAZD6SWE0PTKARq"

typedef struct {
    const char *ane_id;
    const char *plat;
    const char *dll_name;
    const char *init_sym;
    const char *final_sym;
} ane_spec_t;

static const ane_spec_t g_anes[] = {
    { "pinball.assetDownload",          "default",       "wfassetdownload.dll",     "AssetDownloadExtInitializer",   "AssetDownloadExtFinalizer" },
    { "com.sesisoft.KakaoGameSdk",      "default",       "wfkakao.dll",             "KakaoExtInitializer",           "KakaoExtFinalizer" },
    { "com.sesisoft.gxshield",          "default",       "wfstubgxshield.dll",      "WfStubGxShieldInitializer",     "WfStubGxShieldFinalizer" },
    { "pinball.checkapp",               "default",       "wfstubcheckapp.dll",      "WfStubCheckAppInitializer",     "WfStubCheckAppFinalizer" },
    { "pinball.ane.getbuild",           "default",       "wfstubgetbuild.dll",      "WfStubGetBuildInitializer",     "WfStubGetBuildFinalizer" },
    { "pinball.screen",                 "default",       "wfstubscreen.dll",        "WfStubScreenInitializer",       "WfStubScreenFinalizer" },
    { "pinball.vibration",              "default",       "wfstubvibration.dll",     "WfStubVibrationInitializer",    "WfStubVibrationFinalizer" },
    { "com.sesisoft.PushService",       "default",       "wfstubpushservice.dll",   "WfStubPushServiceInitializer",  "WfStubPushServiceFinalizer" },
    { "com.sesisoft.SingularSdk",       "default",       "wfstubsingularsdk.dll",   "WfStubSingularSdkInitializer",  "WfStubSingularSdkFinalizer" },
    { "com.distriqt.GameServices",      "default",       "wfstubgameservices.dll",  "WfStubGameServicesInitializer", "WfStubGameServicesFinalizer" },
    { "com.distriqt.InAppBilling",      "Android-ARM64", "wfstubinappbilling.dll",  "WfStubInAppBillingInitializer", "WfStubInAppBillingFinalizer" },
    { "com.distriqt.Core",              "default",       "wfstubcore.dll",          "WfStubCoreInitializer",         "WfStubCoreFinalizer" },
    { "com.distriqt.Battery",           "default",       "wfstubbattery.dll",       "WfStubBatteryInitializer",      "WfStubBatteryFinalizer" },
    { "com.distriqt.Application",       "default",       "wfstubapplication.dll",   "WfStubApplicationInitializer",  "WfStubApplicationFinalizer" },
    { "com.digitalstrawberry.ane.share","default",       "wfstubshare.dll",         "WfStubShareInitializer",        "WfStubShareFinalizer" },
};
#define NUM_ANES ((int)(sizeof(g_anes) / sizeof(g_anes[0])))

typedef struct {
    HWND hWnd;
    wchar_t apk_path[MAX_PATH];
    wchar_t sdk_dir[MAX_PATH];
    wchar_t out_dir[MAX_PATH];
    wchar_t server_url[512];
    wchar_t cdn_url[512];
    int download_cdn;
    wchar_t cdn_dir[MAX_PATH];
    wchar_t drive_url[512];
    volatile LONG cancel_flag;
} build_job_t;

typedef struct {
    HANDLE handle;
    mz_uint64 file_size;
} zip_read_ctx_t;

/* Per-page widget list for clean show/hide toggling */
#define MAX_PAGE_CTRLS 24
static HWND g_page_ctrls[NUM_PAGES][MAX_PAGE_CTRLS];
static int g_page_nctrls[NUM_PAGES];

static wchar_t g_exe_dir[MAX_PATH];
static wchar_t g_last_out_dir[MAX_PATH];
static wchar_t g_dl_target_dir[MAX_PATH];

static int g_page = PAGE_APK;
static int g_srv_mode = 0;  /* 0=multiplayer, 1=custom, 2=local */
static int g_busy = 0;      /* 0=idle, 1=air_dl, 2=sp_dl, 3=build */
static int g_build_done = 0;
static int g_sp_dir_touched = 0;
static int g_cdn_dir_touched = 0;
static int g_custom_cdn_touched = 0;
static volatile LONG g_task_cancel = 0;

static build_job_t *g_active_job = NULL;
static HANDLE g_worker = NULL;

/* Key handles */
static HWND g_hWnd, g_hHdrTitle, g_hHdrSub;
static HWND g_hApk, g_hOut;
static HWND g_hSdk, g_hSdkBrowse, g_hSdkDl, g_hSdkStatus, g_hSdkProg;
static HWND g_hSrvMulti, g_hSrvCustom, g_hSrvLocal, g_hCustomSrvUrl, g_hCustomCdnUrl;
static HWND g_hSpDir, g_hSpBrowse, g_hSpStatus, g_hSpDl, g_hSpProg;
static HWND g_hSrvUrl, g_hCdnUrl, g_hDlCdn, g_hCdnDir, g_hCdnBrowse, g_hDriveUrl;
static HWND g_hSummary, g_hStatus, g_hProgress, g_hLog;
static HWND g_hBack, g_hNext, g_hCancel, g_hOpenOut, g_hLaunch;

/* ------------------------------------------------------------------------- */
/* UI messaging helpers                                                      */
/* ------------------------------------------------------------------------- */

static void post_log(HWND hwnd, const wchar_t *text) {
    if (!text) return;
    size_t n = wcslen(text) + 1;
    wchar_t *copy = (wchar_t *)malloc(n * sizeof(wchar_t));
    if (!copy) return;
    memcpy(copy, text, n * sizeof(wchar_t));
    PostMessageW(hwnd, WM_APP_LOG, 0, (LPARAM)copy);
}

static void post_logf(HWND hwnd, const wchar_t *fmt, ...) {
    wchar_t buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnwprintf(buf, sizeof(buf) / sizeof(wchar_t), fmt, ap);
    va_end(ap);
    post_log(hwnd, buf);
}

static void post_status(HWND hwnd, const wchar_t *text) {
    if (!text) return;
    size_t n = wcslen(text) + 1;
    wchar_t *copy = (wchar_t *)malloc(n * sizeof(wchar_t));
    if (!copy) return;
    memcpy(copy, text, n * sizeof(wchar_t));
    PostMessageW(hwnd, WM_APP_STATUS, 0, (LPARAM)copy);
}

static void post_progress(HWND hwnd, int pct_1000) {
    if (pct_1000 < 0) pct_1000 = 0;
    if (pct_1000 > 1000) pct_1000 = 1000;
    PostMessageW(hwnd, WM_APP_PROGRESS, (WPARAM)pct_1000, 0);
}

static void log_bridge(void *ctx, const wchar_t *line) {
    post_log((HWND)ctx, line);
}

static void progress_bridge(void *ctx, int pct_1000, const wchar_t *status) {
    post_progress((HWND)ctx, pct_1000);
    if (status) post_status((HWND)ctx, status);
}

/* ------------------------------------------------------------------------- */
/* Filesystem helpers                                                        */
/* ------------------------------------------------------------------------- */

static int file_exists_w(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return (a != INVALID_FILE_ATTRIBUTES) && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static int dir_exists_w(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return (a != INVALID_FILE_ATTRIBUTES) && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static void normalize_dir_w(const wchar_t *in, wchar_t *out, int cap) {
    if (!out || cap <= 0) return;
    out[0] = L'\0';
    if (!in) return;
    while (*in == L' ' || *in == L'\t' || *in == L'"') in++;
    wcsncpy(out, in, cap - 1);
    out[cap - 1] = L'\0';
    for (wchar_t *p = out; *p; p++) if (*p == L'/') *p = L'\\';
    size_t n = wcslen(out);
    while (n > 0 && (out[n - 1] == L' ' || out[n - 1] == L'\t' || out[n - 1] == L'"')) out[--n] = L'\0';
    while (n > 3 && out[n - 1] == L'\\') out[--n] = L'\0';
}

static int air_sdk_check_exact(const wchar_t *dir) {
    if (!dir || !dir[0]) return 0;
    wchar_t exe[MAX_PATH + 128];
    swprintf(exe, sizeof(exe) / sizeof(wchar_t),
             L"%ls\\runtimes\\air-captive\\win64\\Adobe AIR\\Versions\\1.0\\Resources\\CaptiveAppEntry.exe", dir);
    return file_exists_w(exe);
}

/* Validates dir (or one nested subfolder deep, e.g. AIRSDK_Windows\AIRSDK_Windows). */
static int air_sdk_resolve(const wchar_t *in_dir, wchar_t *resolved_out, int cap) {
    wchar_t dir[MAX_PATH] = {0};
    normalize_dir_w(in_dir, dir, MAX_PATH);
    if (!dir[0]) return 0;
    if (air_sdk_check_exact(dir)) {
        if (resolved_out) { wcsncpy(resolved_out, dir, cap - 1); resolved_out[cap - 1] = L'\0'; }
        return 1;
    }
    wchar_t pattern[MAX_PATH + 16];
    swprintf(pattern, sizeof(pattern) / sizeof(wchar_t), L"%ls\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        wchar_t child[MAX_PATH + 128];
        swprintf(child, sizeof(child) / sizeof(wchar_t), L"%ls\\%ls", dir, fd.cFileName);
        if (air_sdk_check_exact(child)) {
            if (resolved_out) { wcsncpy(resolved_out, child, cap - 1); resolved_out[cap - 1] = L'\0'; }
            found = 1;
            break;
        }
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
    return found;
}

static int air_sdk_is_valid(const wchar_t *dir) {
    return air_sdk_resolve(dir, NULL, 0);
}

static void ensure_dir_w(const wchar_t *path) {
    wchar_t tmp[MAX_PATH + 128];
    wcsncpy(tmp, path, sizeof(tmp) / sizeof(wchar_t) - 1);
    tmp[sizeof(tmp) / sizeof(wchar_t) - 1] = L'\0';
    for (wchar_t *p = tmp; *p; p++) if (*p == L'/') *p = L'\\';
    size_t len = wcslen(tmp);
    for (size_t i = 0; i < len; i++) {
        if (tmp[i] == L'\\' && i > 0) {
            if (i == 2 && tmp[1] == L':') continue;
            tmp[i] = L'\0';
            CreateDirectoryW(tmp, NULL);
            tmp[i] = L'\\';
        }
    }
    CreateDirectoryW(tmp, NULL);
}

static void ensure_parent_w(const wchar_t *file_path) {
    wchar_t tmp[MAX_PATH + 128];
    wcsncpy(tmp, file_path, sizeof(tmp) / sizeof(wchar_t) - 1);
    tmp[sizeof(tmp) / sizeof(wchar_t) - 1] = L'\0';
    wchar_t *slash = wcsrchr(tmp, L'\\');
    if (slash) { *slash = L'\0'; ensure_dir_w(tmp); }
}

static int copy_dir_recursive(const wchar_t *src, const wchar_t *dst, volatile LONG *cancel_flag) {
    ensure_dir_w(dst);
    wchar_t pattern[MAX_PATH + 128];
    swprintf(pattern, sizeof(pattern) / sizeof(wchar_t), L"%ls\\*", src);
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return 0;

    int ok = 1;
    do {
        if (cancel_flag && InterlockedCompareExchange(cancel_flag, 0, 0)) { ok = 0; break; }
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        wchar_t sc[MAX_PATH + 128], dc[MAX_PATH + 128];
        swprintf(sc, sizeof(sc) / sizeof(wchar_t), L"%ls\\%ls", src, fd.cFileName);
        swprintf(dc, sizeof(dc) / sizeof(wchar_t), L"%ls\\%ls", dst, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!copy_dir_recursive(sc, dc, cancel_flag)) { ok = 0; break; }
        } else {
            if (!CopyFileW(sc, dc, FALSE)) { ok = 0; break; }
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
    return ok;
}

static int write_text_utf8_file(const wchar_t *path, const char *text) {
    ensure_parent_w(path);
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD len = (DWORD)strlen(text), wr = 0;
    BOOL ok = WriteFile(h, text, len, &wr, NULL);
    CloseHandle(h);
    return ok && wr == len;
}

static int find_first_existing(const wchar_t *candidates[], int count, wchar_t *out, int cap) {
    for (int i = 0; i < count; i++) {
        if (file_exists_w(candidates[i]) || dir_exists_w(candidates[i])) {
            wcsncpy(out, candidates[i], cap - 1);
            out[cap - 1] = L'\0';
            return 1;
        }
    }
    return 0;
}

static BYTE *read_entire_file_w(const wchar_t *path, DWORD *size_out) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DWORD sz = GetFileSize(h, NULL);
    if (sz == INVALID_FILE_SIZE || sz == 0 || sz > 32 * 1024 * 1024) {
        CloseHandle(h);
        return NULL;
    }
    BYTE *buf = (BYTE *)malloc(sz);
    if (!buf) { CloseHandle(h); return NULL; }
    DWORD got = 0;
    BOOL ok = ReadFile(h, buf, sz, &got, NULL);
    CloseHandle(h);
    if (!ok || got != sz) { free(buf); return NULL; }
    if (size_out) *size_out = sz;
    return buf;
}

/* ------------------------------------------------------------------------- */
/* miniz wide-path reader helpers                                            */
/* ------------------------------------------------------------------------- */

static size_t zip_read_cb(void *opaque, mz_uint64 offset, void *buf, size_t n) {
    zip_read_ctx_t *ctx = (zip_read_ctx_t *)opaque;
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)offset;
    if (!SetFilePointerEx(ctx->handle, li, NULL, FILE_BEGIN)) return 0;
    DWORD total = 0;
    BYTE *p = (BYTE *)buf;
    while (total < n) {
        DWORD chunk = (DWORD)((n - total > 0x10000000) ? 0x10000000 : (n - total));
        DWORD got = 0;
        if (!ReadFile(ctx->handle, p + total, chunk, &got, NULL) || got == 0) break;
        total += got;
    }
    return (size_t)total;
}

static int zip_extract_entry_to_file(mz_zip_archive *zip, const char *entry_name, const wchar_t *dest_path) {
    int idx = mz_zip_reader_locate_file(zip, entry_name, NULL, 0);
    if (idx < 0) return 0;
    size_t sz = 0;
    void *data = mz_zip_reader_extract_to_heap(zip, (mz_uint)idx, &sz, 0);
    if (!data) return 0;

    ensure_parent_w(dest_path);
    HANDLE h = CreateFileW(dest_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    int ok = 0;
    if (h != INVALID_HANDLE_VALUE) {
        const BYTE *p = (const BYTE *)data;
        size_t rem = sz;
        ok = 1;
        while (rem > 0) {
            DWORD chunk = (rem > 0x10000000) ? 0x10000000 : (DWORD)rem;
            DWORD written = 0;
            if (!WriteFile(h, p, chunk, &written, NULL) || written != chunk) { ok = 0; break; }
            p += written;
            rem -= written;
        }
        CloseHandle(h);
    }
    mz_free(data);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* WIC icon resizing + PNG-in-ICO packer + EXE resource branding             */
/* ------------------------------------------------------------------------- */

#pragma pack(push, 1)
typedef struct { WORD idReserved, idType, idCount; } ico_hdr_t;
typedef struct { BYTE bWidth, bHeight, bColorCount, bReserved; WORD wPlanes, wBitCount; DWORD dwBytesInRes, dwImageOffset; } ico_dir_entry_t;
typedef struct { BYTE bWidth, bHeight, bColorCount, bReserved; WORD wPlanes, wBitCount; DWORD dwBytesInRes; WORD nID; } grp_icon_dir_entry_t;
#pragma pack(pop)

static int generate_icons_wic(const wchar_t *src_png, const wchar_t *icons_dir) {
    static const int sizes[] = { 16, 32, 48, 128, 256 };
    const int n_sizes = 5;
    BYTE *png_data[5] = {0};
    DWORD png_len[5] = {0};
    int wic_ok = 0;

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int did_coinit = SUCCEEDED(hr);

    IWICImagingFactory *factory = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                   &IID_IWICImagingFactory, (void **)&factory)) && factory) {
        IWICBitmapDecoder *decoder = NULL;
        if (SUCCEEDED(IWICImagingFactory_CreateDecoderFromFilename(
                factory, src_png, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) && decoder) {
            IWICBitmapFrameDecode *frame = NULL;
            if (SUCCEEDED(IWICBitmapDecoder_GetFrame(decoder, 0, &frame)) && frame) {
                wic_ok = 1;
                for (int i = 0; i < n_sizes; i++) {
                    int sz = sizes[i];
                    IWICBitmapScaler *scaler = NULL;
                    IWICStream *stream = NULL;
                    IWICBitmapEncoder *encoder = NULL;
                    IWICBitmapFrameEncode *encFrame = NULL;
                    IPropertyBag2 *props = NULL;
                    wchar_t out_png[MAX_PATH + 64];
                    swprintf(out_png, sizeof(out_png) / sizeof(wchar_t), L"%ls\\icon_%d.png", icons_dir, sz);

                    if (SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(factory, &scaler)) &&
                        SUCCEEDED(IWICBitmapScaler_Initialize(scaler, (IWICBitmapSource *)frame, sz, sz, WICBitmapInterpolationModeFant)) &&
                        SUCCEEDED(IWICImagingFactory_CreateStream(factory, &stream)) &&
                        SUCCEEDED(IWICStream_InitializeFromFilename(stream, out_png, GENERIC_WRITE)) &&
                        SUCCEEDED(IWICImagingFactory_CreateEncoder(factory, &GUID_ContainerFormatPng, NULL, &encoder)) &&
                        SUCCEEDED(IWICBitmapEncoder_Initialize(encoder, (IStream *)stream, WICBitmapEncoderNoCache)) &&
                        SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(encoder, &encFrame, &props))) {
                        WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
                        IWICBitmapFrameEncode_Initialize(encFrame, props);
                        IWICBitmapFrameEncode_SetSize(encFrame, sz, sz);
                        IWICBitmapFrameEncode_SetPixelFormat(encFrame, &pf);
                        IWICBitmapFrameEncode_WriteSource(encFrame, (IWICBitmapSource *)scaler, NULL);
                        IWICBitmapFrameEncode_Commit(encFrame);
                        IWICBitmapEncoder_Commit(encoder);
                    } else {
                        wic_ok = 0;
                    }
                    if (props) IPropertyBag2_Release(props);
                    if (encFrame) IWICBitmapFrameEncode_Release(encFrame);
                    if (encoder) IWICBitmapEncoder_Release(encoder);
                    if (stream) IWICStream_Release(stream);
                    if (scaler) IWICBitmapScaler_Release(scaler);

                    if (!wic_ok) break;
                    png_data[i] = read_entire_file_w(out_png, &png_len[i]);
                    if (!png_data[i]) { wic_ok = 0; break; }
                }
                IWICBitmapFrameDecode_Release(frame);
            }
            IWICBitmapDecoder_Release(decoder);
        }
        IWICImagingFactory_Release(factory);
    }
    if (did_coinit) CoUninitialize();

    wchar_t ico_path[MAX_PATH + 64];
    swprintf(ico_path, sizeof(ico_path) / sizeof(wchar_t), L"%ls\\worldflipper.ico", icons_dir);

    if (wic_ok) {
        HANDLE h = CreateFileW(ico_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            ico_hdr_t hdr = { 0, 1, (WORD)n_sizes };
            DWORD wr = 0;
            WriteFile(h, &hdr, sizeof(hdr), &wr, NULL);
            DWORD offset = (DWORD)(sizeof(ico_hdr_t) + sizeof(ico_dir_entry_t) * n_sizes);
            for (int i = 0; i < n_sizes; i++) {
                ico_dir_entry_t e = {0};
                e.bWidth = (sizes[i] >= 256) ? 0 : (BYTE)sizes[i];
                e.bHeight = (sizes[i] >= 256) ? 0 : (BYTE)sizes[i];
                e.wPlanes = 1; e.wBitCount = 32;
                e.dwBytesInRes = png_len[i]; e.dwImageOffset = offset;
                WriteFile(h, &e, sizeof(e), &wr, NULL);
                offset += png_len[i];
            }
            for (int i = 0; i < n_sizes; i++) WriteFile(h, png_data[i], png_len[i], &wr, NULL);
            CloseHandle(h);
        }
    } else {
        DWORD raw_len = 0;
        BYTE *raw = read_entire_file_w(src_png, &raw_len);
        if (raw) {
            for (int i = 0; i < n_sizes; i++) {
                wchar_t out_png[MAX_PATH + 64];
                swprintf(out_png, sizeof(out_png) / sizeof(wchar_t), L"%ls\\icon_%d.png", icons_dir, sizes[i]);
                CopyFileW(src_png, out_png, FALSE);
            }
            HANDLE h = CreateFileW(ico_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                ico_hdr_t hdr = { 0, 1, 1 };
                ico_dir_entry_t e = { 0, 0, 0, 0, 1, 32, raw_len, (DWORD)(sizeof(ico_hdr_t) + sizeof(ico_dir_entry_t)) };
                DWORD wr = 0;
                WriteFile(h, &hdr, sizeof(hdr), &wr, NULL);
                WriteFile(h, &e, sizeof(e), &wr, NULL);
                WriteFile(h, raw, raw_len, &wr, NULL);
                CloseHandle(h);
            }
            free(raw);
        }
    }
    for (int i = 0; i < n_sizes; i++) free(png_data[i]);
    return wic_ok;
}

typedef struct {
    LPCWSTR type;
    LPWSTR  name;
    WORD    lang;
} res_del_entry_t;

typedef struct {
    res_del_entry_t items[256];
    int count;
} res_del_list_t;

static res_del_list_t g_res_dels;

static BOOL CALLBACK res_enum_lang_cb(HMODULE mod, LPCWSTR type, LPCWSTR name, WORD lang, LONG_PTR lp) {
    (void)mod; (void)lp;
    if (g_res_dels.count >= 256) return FALSE;
    res_del_entry_t *e = &g_res_dels.items[g_res_dels.count++];
    e->type = type;
    e->lang = lang;
    if (IS_INTRESOURCE(name)) {
        e->name = (LPWSTR)name;
    } else {
        size_t n = wcslen(name) + 1;
        e->name = (LPWSTR)malloc(n * sizeof(WCHAR));
        if (!e->name) { g_res_dels.count--; return FALSE; }
        wcscpy(e->name, name);
    }
    return TRUE;
}

static BOOL CALLBACK res_enum_name_cb(HMODULE mod, LPCWSTR type, LPWSTR name, LONG_PTR lp) {
    (void)lp;
    EnumResourceLanguagesW(mod, type, name, res_enum_lang_cb, 0);
    return TRUE;
}

static int apply_ico_to_exe(const wchar_t *exe_path, const wchar_t *ico_path) {
    DWORD sz = 0;
    BYTE *data = read_entire_file_w(ico_path, &sz);
    if (!data || sz < sizeof(ico_hdr_t)) { free(data); return 0; }
    ico_hdr_t *hdr = (ico_hdr_t *)data;
    if (hdr->idType != 1 || hdr->idCount == 0 ||
        sz < sizeof(ico_hdr_t) + hdr->idCount * sizeof(ico_dir_entry_t)) {
        free(data); return 0;
    }

    /* Collect existing icon resources so we replace cleanly without duplicate IDs. */
    memset(&g_res_dels, 0, sizeof(g_res_dels));
    HMODULE hTgt = LoadLibraryExW(exe_path, NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (hTgt) {
        EnumResourceNamesW(hTgt, RT_ICON, res_enum_name_cb, 0);
        EnumResourceNamesW(hTgt, RT_GROUP_ICON, res_enum_name_cb, 0);
        FreeLibrary(hTgt);
    }

    ico_dir_entry_t *entries = (ico_dir_entry_t *)(data + sizeof(ico_hdr_t));
    size_t grp_sz = sizeof(ico_hdr_t) + hdr->idCount * sizeof(grp_icon_dir_entry_t);
    BYTE *grp = (BYTE *)calloc(1, grp_sz);
    if (!grp) {
        for (int i = 0; i < g_res_dels.count; i++) if (!IS_INTRESOURCE(g_res_dels.items[i].name)) free(g_res_dels.items[i].name);
        free(data);
        return 0;
    }
    ico_hdr_t *gh = (ico_hdr_t *)grp;
    gh->idType = 1; gh->idCount = hdr->idCount;
    grp_icon_dir_entry_t *ge = (grp_icon_dir_entry_t *)(grp + sizeof(ico_hdr_t));

    HANDLE hUpd = BeginUpdateResourceW(exe_path, FALSE);
    if (!hUpd) {
        for (int i = 0; i < g_res_dels.count; i++) if (!IS_INTRESOURCE(g_res_dels.items[i].name)) free(g_res_dels.items[i].name);
        free(grp); free(data);
        return 0;
    }
    for (int i = 0; i < g_res_dels.count; i++) {
        UpdateResourceW(hUpd, g_res_dels.items[i].type, g_res_dels.items[i].name, g_res_dels.items[i].lang, NULL, 0);
        if (!IS_INTRESOURCE(g_res_dels.items[i].name)) free(g_res_dels.items[i].name);
    }
    int ok = 1;
    for (WORD i = 0; i < hdr->idCount; i++) {
        if (entries[i].dwImageOffset + entries[i].dwBytesInRes > sz) { ok = 0; break; }
        WORD id = (WORD)(i + 1);
        ge[i].bWidth = entries[i].bWidth; ge[i].bHeight = entries[i].bHeight;
        ge[i].bColorCount = entries[i].bColorCount; ge[i].bReserved = entries[i].bReserved;
        ge[i].wPlanes = entries[i].wPlanes; ge[i].wBitCount = entries[i].wBitCount;
        ge[i].dwBytesInRes = entries[i].dwBytesInRes; ge[i].nID = id;
        UpdateResourceW(hUpd, RT_ICON, MAKEINTRESOURCEW(id),
                        MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US),
                        data + entries[i].dwImageOffset, entries[i].dwBytesInRes);
    }
    if (ok) {
        UpdateResourceW(hUpd, RT_GROUP_ICON, MAKEINTRESOURCEW(1),
                        MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), grp, (DWORD)grp_sz);
    }
    BOOL end_ok = EndUpdateResourceW(hUpd, !ok);
    free(grp); free(data);
    return ok && end_ok;
}

static int patch_swf_core_c(const wchar_t *src_swf, const wchar_t *dst_swf, HWND hwnd) {
    static const BYTE sig_scale[] = {
        0xd0,0x30,0x5e,0xc7,0xd5,0x01,0x66,0xc7,0xd5,0x01,0x2f,0xa2,0x01,0x0c,0x0b,0x00,0x00,
        0x60,0xf4,0x3e,0x66,0xb0,0x6a,0x48,0x10,0x07,0x00,0x00,0x60,0xf4,0x3e,0x66,0xaf,0x6a,0x48
    };
    static const BYTE sig_noswap[] = {
        0xd1,0xd2,0xaf,0x12,0x09,0x00,0x00,0xd2,0x74,0xd7,0xd1,0x74,0xd6,0xd3,0x74,0xd5
    };
    static const BYTE sig_story_char[] = {
        0x5e,0xc8,0xb8,0x01,0x66,0xc8,0xb8,0x01,0x66,0x84,0xd4,0x01,0x75,
        0x5e,0xc8,0xb8,0x01,0x66,0xc8,0xb8,0x01,0x66,0xfd,0x25,0x75,0xa3,0x75
    };
    static const BYTE sig_story_balloon[] = {
        0x5e,0xc8,0xb8,0x01,0x66,0xc8,0xb8,0x01,0x66,0x84,0xd4,0x01,0x75,
        0x5e,0xc8,0xb8,0x01,0x66,0xc8,0xb8,0x01,0x66,0xfd,0x25,0x75,0xa3,0x68,0xfd,0x32
    };
    const size_t off_scale = 24243365;
    const size_t off_noswap = 24243814;
    const size_t off_story_char = 30797372;
    const size_t off_story_balloon = 30805269;

    DWORD src_sz = 0;
    BYTE *src = read_entire_file_w(src_swf, &src_sz);
    if (!src || src_sz < 16 || src[0] != 'C' || src[1] != 'W' || src[2] != 'S') {
        free(src);
        post_log(hwnd, L"[swf] Built-in patcher: expected CWS-compressed SWF.");
        return 0;
    }
    uint32_t raw_len = 0;
    memcpy(&raw_len, src + 4, 4);
    if (raw_len < 30805300 || raw_len > 128 * 1024 * 1024) {
        free(src);
        post_log(hwnd, L"[swf] Built-in patcher: unexpected SWF size (requires 0.0.81.81).");
        return 0;
    }
    BYTE *raw = (BYTE *)malloc(raw_len);
    if (!raw) { free(src); return 0; }
    memcpy(raw, src, 8);
    mz_ulong dst_len = (mz_ulong)(raw_len - 8);
    int zrc = mz_uncompress(raw + 8, &dst_len, src + 8, (mz_ulong)(src_sz - 8));
    free(src);
    if (zrc != MZ_OK || dst_len != (mz_ulong)(raw_len - 8)) {
        free(raw);
        post_logf(hwnd, L"[swf] Built-in patcher: decompress failed (err %d).", zrc);
        return 0;
    }

    if (memcmp(raw + off_scale, sig_scale, sizeof(sig_scale)) != 0 ||
        memcmp(raw + off_noswap, sig_noswap, sizeof(sig_noswap)) != 0 ||
        memcmp(raw + off_story_char, sig_story_char, sizeof(sig_story_char)) != 0 ||
        memcmp(raw + off_story_balloon, sig_story_balloon, sizeof(sig_story_balloon)) != 0) {
        free(raw);
        post_log(hwnd, L"[swf] Built-in patcher: signature mismatch (expected World Flipper 0.0.81.81).");
        return 0;
    }

    /* 1. Force ImageScale.Medium */
    raw[off_scale + 21] = 0xaf;
    /* 2. Disable width/height swap for widescreen */
    memset(raw + off_noswap, 0x02, sizeof(sig_noswap));
    /* 3. Center story portrait offset */
    raw[off_story_char] = 0x24; raw[off_story_char + 1] = 0x00; raw[off_story_char + 2] = 0x75;
    memset(raw + off_story_char + 3, 0x02, sizeof(sig_story_char) - 3);
    /* 4. Center story dialogue balloon offset */
    raw[off_story_balloon] = 0x24; raw[off_story_balloon + 1] = 0x00; raw[off_story_balloon + 2] = 0x75;
    memset(raw + off_story_balloon + 3, 0x02, 23);

    mz_ulong comp_cap = mz_compressBound((mz_ulong)(raw_len - 8));
    BYTE *out = (BYTE *)malloc(8 + comp_cap);
    if (!out) { free(raw); return 0; }
    memcpy(out, raw, 8);
    mz_ulong comp_len = comp_cap;
    zrc = mz_compress2(out + 8, &comp_len, raw + 8, (mz_ulong)(raw_len - 8), MZ_DEFAULT_COMPRESSION);
    free(raw);
    if (zrc != MZ_OK) {
        free(out);
        post_logf(hwnd, L"[swf] Built-in patcher: compress failed (err %d).", zrc);
        return 0;
    }

    ensure_parent_w(dst_swf);
    HANDLE h = CreateFileW(dst_swf, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    int ok = 0;
    if (h != INVALID_HANDLE_VALUE) {
        DWORD wr = 0, total = (DWORD)(8 + comp_len);
        ok = WriteFile(h, out, total, &wr, NULL) && (wr == total);
        CloseHandle(h);
    }
    free(out);
    if (ok) {
        post_log(hwnd, L"[swf] Applied 4 core patches via built-in C patcher (Medium scale + widescreen + story centering).");
        post_log(hwnd, L"[swf] Tip: install Python 3 and re-run patch_swf_medium.py for the 11 extra widescreen UI background fixes.");
    }
    return ok;
}

static int run_python_patcher(const wchar_t *script_path, const wchar_t *src_swf, const wchar_t *dst_swf, HWND hwnd) {
    /* Try py and python before python3 (Windows 10/11 ships a Store stub python3.exe that exits 9009). */
    static const wchar_t *const py_bins[] = { L"py", L"python", L"python3" };
    for (int i = 0; i < 3; i++) {
        wchar_t cmd[MAX_PATH * 3 + 64];
        swprintf(cmd, sizeof(cmd) / sizeof(wchar_t), L"%ls \"%ls\" \"%ls\" \"%ls\"",
                 py_bins[i], script_path, src_swf, dst_swf);
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si); ZeroMemory(&pi, sizeof(pi));
        if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) continue;
        WaitForSingleObject(pi.hProcess, 120000);
        DWORD exit_code = 1;
        GetExitCodeProcess(pi.hProcess, &exit_code);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        if (exit_code == 0 && file_exists_w(dst_swf)) {
            post_logf(hwnd, L"[swf] Patched fully (Medium scale + widescreen + 11 UI fixes) using %ls.", py_bins[i]);
            return 1;
        }
        post_logf(hwnd, L"[swf] %ls exited with code %lu; trying next Python launcher...", py_bins[i], exit_code);
    }
    post_log(hwnd, L"[swf] Python not available — falling back to built-in C widescreen patcher...");
    return 0;
}

/* ------------------------------------------------------------------------- */
/* AIR SDK License Agreement modal dialog                                    */
/* ------------------------------------------------------------------------- */

typedef struct { int done, accepted; HWND hAgree, hAccept; } air_lic_ctx_t;

static LRESULT CALLBACK air_lic_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    air_lic_ctx_t *ctx = (air_lic_ctx_t *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
            return 0;
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDC_LIC_READ_PDF) {
                ShellExecuteW(hwnd, L"open", WF_AIR_LICENSE_PDF_URL, NULL, NULL, SW_SHOWNORMAL);
            } else if (id == IDC_LIC_OPEN_WEB) {
                ShellExecuteW(hwnd, L"open", WF_AIR_DOWNLOAD_PAGE, NULL, NULL, SW_SHOWNORMAL);
            } else if (id == IDC_LIC_AGREE && ctx) {
                EnableWindow(ctx->hAccept, SendMessageW(ctx->hAgree, BM_GETCHECK, 0, 0) == BST_CHECKED);
            } else if (id == IDC_LIC_ACCEPT && ctx) {
                ctx->accepted = 1; ctx->done = 1;
            } else if (id == IDC_LIC_CANCEL && ctx) {
                ctx->accepted = 0; ctx->done = 1;
            }
            return 0;
        }
        case WM_CLOSE:
            if (ctx) { ctx->accepted = 0; ctx->done = 1; }
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int show_air_license_dialog(HWND owner) {
    static int registered = 0;
    HINSTANCE hInst = GetModuleHandleW(NULL);
    if (!registered) {
        WNDCLASSEXW wc = {0};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = air_lic_wnd_proc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"WFAirLicenseDlg";
        RegisterClassExW(&wc);
        registered = 1;
    }

    air_lic_ctx_t ctx = {0};
    int dw = 480, dh = 264;
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    RECT wr = { 0, 0, dw, dh };
    AdjustWindowRect(&wr, style, FALSE);
    RECT pr; GetWindowRect(owner, &pr);
    int ow = wr.right - wr.left, oh = wr.bottom - wr.top;
    HWND hDlg = CreateWindowExW(0, L"WFAirLicenseDlg", L"Adobe AIR SDK License Agreement", style,
                                pr.left + ((pr.right - pr.left) - ow) / 2,
                                pr.top + ((pr.bottom - pr.top) - oh) / 2,
                                ow, oh, owner, NULL, hInst, &ctx);

    HFONT font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT fontBold = CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    int x = 18, cw = dw - 36, y = 16;
    HWND c;
    c = CreateWindowExW(0, L"STATIC", L"Download Adobe AIR SDK 51.0.1.3 (Windows)", WS_CHILD | WS_VISIBLE, x, y, cw, 22, hDlg, NULL, hInst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)fontBold, TRUE); y += 28;
    c = CreateWindowExW(0, L"STATIC",
                        L"The AIR SDK (~570 MB) will be downloaded directly from Wipro's\r\n"
                        L"official server (airsdk.wxlift.com) and only the required win64\r\n"
                        L"captive runtime files will be extracted next to this setup app.\r\n\r\n"
                        L"Before downloading, please read and accept the official\r\n"
                        L"Wipro / Adobe AIR SDK License Agreement:",
                        WS_CHILD | WS_VISIBLE, x, y, cw, 98, hDlg, NULL, hInst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); y += 104;
    c = CreateWindowExW(0, L"BUTTON", L"Read License (PDF)", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                        x, y, 165, 28, hDlg, (HMENU)(INT_PTR)IDC_LIC_READ_PDF, hInst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    c = CreateWindowExW(0, L"BUTTON", L"Open Official Download Page", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                        x + 175, y, 210, 28, hDlg, (HMENU)(INT_PTR)IDC_LIC_OPEN_WEB, hInst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); y += 40;
    ctx.hAgree = CreateWindowExW(0, L"BUTTON", L"I have read and accept the Adobe AIR SDK License Agreement",
                                 WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
                                 x, y, cw, 22, hDlg, (HMENU)(INT_PTR)IDC_LIC_AGREE, hInst, NULL);
    SendMessageW(ctx.hAgree, WM_SETFONT, (WPARAM)font, TRUE); y += 32;
    ctx.hAccept = CreateWindowExW(0, L"BUTTON", L"Accept && Download", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP,
                                  x + cw - 246, y, 150, 32, hDlg, (HMENU)(INT_PTR)IDC_LIC_ACCEPT, hInst, NULL);
    SendMessageW(ctx.hAccept, WM_SETFONT, (WPARAM)fontBold, TRUE);
    EnableWindow(ctx.hAccept, FALSE);
    c = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                        x + cw - 88, y, 88, 32, hDlg, (HMENU)(INT_PTR)IDC_LIC_CANCEL, hInst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);

    EnableWindow(owner, FALSE);
    ShowWindow(hDlg, SW_SHOW);
    UpdateWindow(hDlg);
    MSG msg;
    while (!ctx.done && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { ctx.accepted = 0; ctx.done = 1; continue; }
        if (!IsDialogMessageW(hDlg, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    EnableWindow(owner, TRUE);
    DestroyWindow(hDlg);
    SetForegroundWindow(owner);
    DeleteObject(font); DeleteObject(fontBold);
    return ctx.accepted;
}

/* ------------------------------------------------------------------------- */
/* Worker threads                                                            */
/* ------------------------------------------------------------------------- */

static DWORD WINAPI air_dl_thread_proc(LPVOID param) {
    HWND hwnd = (HWND)param;
    wchar_t err[512] = {0};
    int ok = air_sdk_download_and_extract(g_dl_target_dir, &g_task_cancel,
                                          log_bridge, progress_bridge, hwnd, err, 512);
    if (!ok) post_status(hwnd, err[0] ? err : L"AIR SDK download failed.");
    else { post_progress(hwnd, 1000); post_status(hwnd, L"Adobe AIR SDK 51.0.1.3 ready!"); }
    PostMessageW(hwnd, WM_APP_AIR_DONE, (WPARAM)ok, 0);
    return ok ? 0 : 1;
}

static DWORD WINAPI sp_dl_thread_proc(LPVOID param) {
    HWND hwnd = (HWND)param;
    wchar_t err[512] = {0};
    int ok = starpoint_download_and_extract(g_dl_target_dir, &g_task_cancel,
                                            log_bridge, progress_bridge, hwnd, err, 512);
    if (!ok) post_status(hwnd, err[0] ? err : L"Starpoint download failed.");
    else { post_progress(hwnd, 1000); post_status(hwnd, L"Starpoint server ready!"); }
    PostMessageW(hwnd, WM_APP_SP_DONE, (WPARAM)ok, 0);
    return ok ? 0 : 1;
}

static DWORD WINAPI build_thread_proc(LPVOID param) {
    build_job_t *job = (build_job_t *)param;
    HWND hwnd = job->hWnd;
    int success = 0;

    post_progress(hwnd, 20);
    post_status(hwnd, L"Validating APK and Adobe AIR SDK...");
    post_log(hwnd, L"=== Starting World Flipper Installation ===");

    wchar_t captive_air[MAX_PATH + 80], captive_exe[MAX_PATH + 128];
    swprintf(captive_air, sizeof(captive_air) / sizeof(wchar_t), L"%ls\\runtimes\\air-captive\\win64\\Adobe AIR", job->sdk_dir);
    swprintf(captive_exe, sizeof(captive_exe) / sizeof(wchar_t), L"%ls\\Versions\\1.0\\Resources\\CaptiveAppEntry.exe", captive_air);

    wchar_t kit_dlls[MAX_PATH + 64] = {0};
    {
        wchar_t c1[MAX_PATH + 64], c2[MAX_PATH + 64];
        swprintf(c1, sizeof(c1) / sizeof(wchar_t), L"%ls\\kit\\dlls", g_exe_dir);
        swprintf(c2, sizeof(c2) / sizeof(wchar_t), L"%ls\\dlls", g_exe_dir);
        const wchar_t *cands[] = { c1, c2 };
        find_first_existing(cands, 2, kit_dlls, sizeof(kit_dlls) / sizeof(wchar_t));
    }

    HANDLE hApk = CreateFileW(job->apk_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hApk == INVALID_HANDLE_VALUE) { post_logf(hwnd, L"ERROR: Failed to open APK (err %lu).", GetLastError()); goto done; }
    LARGE_INTEGER apk_sz; GetFileSizeEx(hApk, &apk_sz);
    zip_read_ctx_t zctx = { hApk, (mz_uint64)apk_sz.QuadPart };
    mz_zip_archive zip; memset(&zip, 0, sizeof(zip));
    zip.m_pRead = zip_read_cb; zip.m_pIO_opaque = &zctx;
    if (!mz_zip_reader_init(&zip, zctx.file_size, 0)) {
        CloseHandle(hApk); post_log(hwnd, L"ERROR: APK is not a valid ZIP archive."); goto done;
    }

    if (mz_zip_reader_locate_file(&zip, "assets/worldflipper_android_release.swf", NULL, 0) < 0 ||
        mz_zip_reader_locate_file(&zip, "assets/bundle.zip", NULL, 0) < 0 ||
        mz_zip_reader_locate_file(&zip, "assets/bundle.zip.sha1", NULL, 0) < 0) {
        mz_zip_reader_end(&zip); CloseHandle(hApk);
        post_log(hwnd, L"ERROR: APK is missing core assets (SWF / bundle.zip / bundle.zip.sha1).");
        goto done;
    }
    for (int i = 0; i < NUM_ANES; i++) {
        char entry[256];
        snprintf(entry, sizeof(entry), "assets/META-INF/AIR/extensions/%s/META-INF/ANE/%s/library.swf",
                 g_anes[i].ane_id, g_anes[i].plat);
        if (mz_zip_reader_locate_file(&zip, entry, NULL, 0) < 0) {
            mz_zip_reader_end(&zip); CloseHandle(hApk);
            wchar_t id_w[128] = {0};
            MultiByteToWideChar(CP_UTF8, 0, g_anes[i].ane_id, -1, id_w, 127);
            post_logf(hwnd, L"ERROR: APK missing ANE library.swf for %ls.", id_w);
            goto done;
        }
    }
    post_log(hwnd, L"[apk] Verified SWF, bundle.zip, bundle.zip.sha1, and all 15 ANEs.");

    post_progress(hwnd, 120);
    post_status(hwnd, L"Copying Adobe AIR win64 runtime...");
    ensure_dir_w(job->out_dir);
    wchar_t out_air[MAX_PATH + 64], out_exe[MAX_PATH + 64];
    swprintf(out_air, sizeof(out_air) / sizeof(wchar_t), L"%ls\\Adobe AIR", job->out_dir);
    swprintf(out_exe, sizeof(out_exe) / sizeof(wchar_t), L"%ls\\WorldFlipper.exe", job->out_dir);
    if (!copy_dir_recursive(captive_air, out_air, &job->cancel_flag) || !CopyFileW(captive_exe, out_exe, FALSE)) {
        mz_zip_reader_end(&zip); CloseHandle(hApk);
        post_log(hwnd, L"ERROR: Failed to copy Adobe AIR runtime.");
        goto done;
    }
    post_log(hwnd, L"[air] Copied captive win64 runtime.");

    post_progress(hwnd, 260);
    post_status(hwnd, L"Extracting game files from APK...");
    wchar_t out_swf[MAX_PATH + 64], raw_swf[MAX_PATH + 80], out_bzip[MAX_PATH + 64], out_bsha[MAX_PATH + 64];
    swprintf(out_swf, sizeof(out_swf) / sizeof(wchar_t), L"%ls\\worldflipper_android_release.swf", job->out_dir);
    swprintf(raw_swf, sizeof(raw_swf) / sizeof(wchar_t), L"%ls\\_raw_worldflipper.swf", job->out_dir);
    swprintf(out_bzip, sizeof(out_bzip) / sizeof(wchar_t), L"%ls\\bundle.zip", job->out_dir);
    swprintf(out_bsha, sizeof(out_bsha) / sizeof(wchar_t), L"%ls\\bundle.zip.sha1", job->out_dir);

    if (!zip_extract_entry_to_file(&zip, "assets/worldflipper_android_release.swf", raw_swf) ||
        !zip_extract_entry_to_file(&zip, "assets/bundle.zip", out_bzip) ||
        !zip_extract_entry_to_file(&zip, "assets/bundle.zip.sha1", out_bsha)) {
        mz_zip_reader_end(&zip); CloseHandle(hApk);
        post_log(hwnd, L"ERROR: Failed to extract core assets from APK.");
        goto done;
    }

    wchar_t icons_dir[MAX_PATH + 64], src_icon[MAX_PATH + 80], ico_path[MAX_PATH + 80];
    swprintf(icons_dir, sizeof(icons_dir) / sizeof(wchar_t), L"%ls\\icons", job->out_dir);
    ensure_dir_w(icons_dir);
    swprintf(src_icon, sizeof(src_icon) / sizeof(wchar_t), L"%ls\\icon.png", icons_dir);
    swprintf(ico_path, sizeof(ico_path) / sizeof(wchar_t), L"%ls\\worldflipper.ico", icons_dir);
    static const char *const icon_cands[] = {
        "res/mipmap-xxxhdpi-v4/icon.png", "res/mipmap-xxhdpi-v4/icon.png",
        "res/mipmap-xhdpi-v4/icon.png", "res/drawable-xxxhdpi-v4/icon.png",
    };
    int got_icon = 0;
    for (int i = 0; i < 4; i++) {
        if (mz_zip_reader_locate_file(&zip, icon_cands[i], NULL, 0) >= 0 &&
            zip_extract_entry_to_file(&zip, icon_cands[i], src_icon)) {
            got_icon = 1; break;
        }
    }
    if (got_icon) {
        generate_icons_wic(src_icon, icons_dir);
        if (apply_ico_to_exe(out_exe, ico_path)) post_log(hwnd, L"[brand] Embedded icon into WorldFlipper.exe.");
    }

    post_progress(hwnd, 380);
    post_status(hwnd, L"Assembling 15 Windows x64 ANEs...");
    int missing_dlls = 0;
    for (int i = 0; i < NUM_ANES; i++) {
        if (InterlockedCompareExchange(&job->cancel_flag, 0, 0)) {
            mz_zip_reader_end(&zip); CloseHandle(hApk);
            post_log(hwnd, L"Cancelled by user."); goto done;
        }
        wchar_t id_w[128] = {0}, dll_w[128] = {0};
        MultiByteToWideChar(CP_UTF8, 0, g_anes[i].ane_id, -1, id_w, 127);
        MultiByteToWideChar(CP_UTF8, 0, g_anes[i].dll_name, -1, dll_w, 127);
        wchar_t ext_root[MAX_PATH + 192];
        swprintf(ext_root, sizeof(ext_root) / sizeof(wchar_t), L"%ls\\META-INF\\AIR\\extensions\\%ls", job->out_dir, id_w);
        char apk_entry[256];
        snprintf(apk_entry, sizeof(apk_entry), "assets/META-INF/AIR/extensions/%s/META-INF/ANE/%s/library.swf",
                 g_anes[i].ane_id, g_anes[i].plat);

        wchar_t p_root[MAX_PATH + 256], p_def[MAX_PATH + 256], p_win[MAX_PATH + 256];
        swprintf(p_root, sizeof(p_root) / sizeof(wchar_t), L"%ls\\library.swf", ext_root);
        swprintf(p_def, sizeof(p_def) / sizeof(wchar_t), L"%ls\\META-INF\\ANE\\default\\library.swf", ext_root);
        swprintf(p_win, sizeof(p_win) / sizeof(wchar_t), L"%ls\\META-INF\\ANE\\Windows-x86-64\\library.swf", ext_root);
        zip_extract_entry_to_file(&zip, apk_entry, p_root);
        ensure_parent_w(p_def); CopyFileW(p_root, p_def, FALSE);
        ensure_parent_w(p_win); CopyFileW(p_root, p_win, FALSE);

        wchar_t cat_path[MAX_PATH + 256], exml_path[MAX_PATH + 256];
        swprintf(cat_path, sizeof(cat_path) / sizeof(wchar_t), L"%ls\\catalog.xml", ext_root);
        write_text_utf8_file(cat_path,
                             "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                             "<swc xmlns=\"http://www.adobe.com/flash/swccatalog/9\">\n"
                             "  <versions><swc version=\"1.2\" /><flex version=\"4.6.0\" build=\"23201\" minimumSupportedVersion=\"3.0.0\" /></versions>\n"
                             "  <features><feature-script-deps /></features>\n"
                             "  <libraries><library path=\"library.swf\"><script name=\"stub\" mod=\"0\" /></library></libraries>\n"
                             "  <files></files>\n</swc>\n");

        char ext_xml[768];
        snprintf(ext_xml, sizeof(ext_xml),
                 "<extension xmlns=\"http://ns.adobe.com/air/extension/51.0\">\n"
                 "  <id>%s</id><versionNumber>1.0.0</versionNumber>\n"
                 "  <platforms>\n"
                 "    <platform name=\"Windows-x86-64\"><applicationDeployment>\n"
                 "      <nativeLibrary>%s</nativeLibrary>\n"
                 "      <initializer>%s</initializer><finalizer>%s</finalizer>\n"
                 "    </applicationDeployment></platform>\n"
                 "    <platform name=\"default\"><applicationDeployment /></platform>\n"
                 "  </platforms>\n</extension>\n",
                 g_anes[i].ane_id, g_anes[i].dll_name, g_anes[i].init_sym, g_anes[i].final_sym);
        swprintf(exml_path, sizeof(exml_path) / sizeof(wchar_t), L"%ls\\META-INF\\ANE\\extension.xml", ext_root);
        write_text_utf8_file(exml_path, ext_xml);

        if (kit_dlls[0]) {
            wchar_t sd[MAX_PATH + 192], dd[MAX_PATH + 256];
            swprintf(sd, sizeof(sd) / sizeof(wchar_t), L"%ls\\%ls", kit_dlls, dll_w);
            swprintf(dd, sizeof(dd) / sizeof(wchar_t), L"%ls\\META-INF\\ANE\\Windows-x86-64\\%ls", ext_root, dll_w);
            if (!CopyFileW(sd, dd, FALSE)) { post_logf(hwnd, L"[ane] WARNING: missing %ls", sd); missing_dlls++; }
        } else { missing_dlls++; }
    }
    mz_zip_reader_end(&zip); CloseHandle(hApk);
    if (missing_dlls == 0) post_log(hwnd, L"[ane] Assembled all 15 ANEs.");
    else post_logf(hwnd, L"[ane] WARNING: %d DLL(s) missing from kit\\dlls\\.", missing_dlls);

    post_progress(hwnd, 480);
    post_status(hwnd, L"Copying application.xml & launcher...");
    {
        wchar_t a1[MAX_PATH + 64], a2[MAX_PATH + 64], a3[MAX_PATH + 64], fa[MAX_PATH + 64] = {0};
        swprintf(a1, sizeof(a1) / sizeof(wchar_t), L"%ls\\kit\\application.xml", g_exe_dir);
        swprintf(a2, sizeof(a2) / sizeof(wchar_t), L"%ls\\app\\application.xml", g_exe_dir);
        swprintf(a3, sizeof(a3) / sizeof(wchar_t), L"%ls\\..\\app\\application.xml", g_exe_dir);
        const wchar_t *ac[] = { a1, a2, a3 };
        if (find_first_existing(ac, 3, fa, sizeof(fa) / sizeof(wchar_t))) {
            wchar_t da[MAX_PATH + 80];
            swprintf(da, sizeof(da) / sizeof(wchar_t), L"%ls\\META-INF\\AIR\\application.xml", job->out_dir);
            ensure_parent_w(da); CopyFileW(fa, da, FALSE);
        }
        wchar_t l1[MAX_PATH + 64], l2[MAX_PATH + 64], fl[MAX_PATH + 64] = {0};
        swprintf(l1, sizeof(l1) / sizeof(wchar_t), L"%ls\\kit\\WorldFlipperLauncher.exe", g_exe_dir);
        swprintf(l2, sizeof(l2) / sizeof(wchar_t), L"%ls\\WorldFlipperLauncher.exe", g_exe_dir);
        const wchar_t *lc[] = { l1, l2 };
        if (find_first_existing(lc, 2, fl, sizeof(fl) / sizeof(wchar_t))) {
            wchar_t dl[MAX_PATH + 80];
            swprintf(dl, sizeof(dl) / sizeof(wchar_t), L"%ls\\WorldFlipperLauncher.exe", job->out_dir);
            if (_wcsicmp(fl, dl) != 0) CopyFileW(fl, dl, FALSE);
            /* Keep WorldFlipperLauncher.exe untouched: EndUpdateResourceW corrupts MinGW COFF metadata if unstripped. */
            post_log(hwnd, L"[launcher] Installed WorldFlipperLauncher.exe.");
        }
    }

    post_progress(hwnd, 530);
    post_status(hwnd, L"Patching SWF...");
    {
        wchar_t p1[MAX_PATH + 64], p2[MAX_PATH + 64], p3[MAX_PATH + 64], fp[MAX_PATH + 64] = {0};
        swprintf(p1, sizeof(p1) / sizeof(wchar_t), L"%ls\\kit\\patch_swf_medium.py", g_exe_dir);
        swprintf(p2, sizeof(p2) / sizeof(wchar_t), L"%ls\\scripts\\patch_swf_medium.py", g_exe_dir);
        swprintf(p3, sizeof(p3) / sizeof(wchar_t), L"%ls\\..\\scripts\\patch_swf_medium.py", g_exe_dir);
        const wchar_t *pc[] = { p1, p2, p3 };
        int patched = 0;
        if (find_first_existing(pc, 3, fp, sizeof(fp) / sizeof(wchar_t))) {
            patched = (run_python_patcher(fp, raw_swf, out_swf, hwnd) == 1);
        }
        if (!patched) {
            patched = patch_swf_core_c(raw_swf, out_swf, hwnd);
        }
        if (patched) {
            DeleteFileW(raw_swf);
        } else {
            MoveFileExW(raw_swf, out_swf, MOVEFILE_REPLACE_EXISTING);
            post_log(hwnd, L"[swf] WARNING: SWF patching failed; copied unpatched SWF.");
        }
    }

    post_progress(hwnd, 580);
    {
        char srv_u8[512] = {0}, cdn_u8[512] = {0}, ini[1600];
        WideCharToMultiByte(CP_UTF8, 0, job->server_url, -1, srv_u8, sizeof(srv_u8) - 1, NULL, NULL);
        WideCharToMultiByte(CP_UTF8, 0, job->cdn_url, -1, cdn_u8, sizeof(cdn_u8) - 1, NULL, NULL);
        snprintf(ini, sizeof(ini),
                 "[starpoint]\r\nserver_url=%s\r\ncdn_url=%s\r\napp_id=561430\r\ncountry=us\r\nlang=en\r\n"
                 "skip_download=0\r\nwidth=540\r\nheight=960\r\nborderless=0\r\nfullscreen=0\r\ndxvk_hud=0\r\n"
                 "kb_controls=1\r\nportable_cdn=0\r\n\r\n[controls]\r\ncenter_x=0.50\r\nleft_x=0.25\r\n"
                 "right_x=0.75\r\nflip_y=0.55\r\nskill1_x=0.20\r\nskill2_x=0.50\r\nskill3_x=0.80\r\nskill_y=0.90\r\n"
                 "skill_swipe_dy=0.18\r\n", srv_u8, cdn_u8);
        wchar_t ini_path[MAX_PATH + 64];
        swprintf(ini_path, sizeof(ini_path) / sizeof(wchar_t), L"%ls\\starpoint.ini", job->out_dir);
        if (!write_text_utf8_file(ini_path, ini)) { post_log(hwnd, L"ERROR: Failed to write starpoint.ini."); goto done; }
        post_logf(hwnd, L"[cfg] Wrote starpoint.ini (%ls).", job->server_url);
    }

    if (job->download_cdn) {
        post_progress(hwnd, 600);
        post_status(hwnd, L"Downloading EN Android CDN from Google Drive...");
        wchar_t cdn_err[512] = {0};
        if (!gdrive_download_cdn(job->drive_url, job->cdn_dir, &job->cancel_flag,
                                 log_bridge, progress_bridge, hwnd, cdn_err, 512)) {
            post_logf(hwnd, L"ERROR: CDN download failed: %ls", cdn_err[0] ? cdn_err : L"Unknown error");
            goto done;
        }
    }

    post_progress(hwnd, 1000);
    post_status(hwnd, L"Done! World Flipper is installed and ready.");
    post_logf(hwnd, L"=== Complete! Output: %ls ===", job->out_dir);
    success = 1;

done:
    if (!success) post_status(hwnd, L"Installation stopped — see log for details.");
    PostMessageW(hwnd, WM_APP_BUILD_DONE, (WPARAM)success, 0);
    return success ? 0 : 1;
}

/* ------------------------------------------------------------------------- */
/* Browse & wizard navigation helpers                                        */
/* ------------------------------------------------------------------------- */

static void browse_file(HWND owner, HWND hEdit, const wchar_t *title, const wchar_t *filter) {
    wchar_t buf[MAX_PATH] = {0};
    GetWindowTextW(hEdit, buf, MAX_PATH - 1);
    OPENFILENAMEW ofn; ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = owner;
    ofn.lpstrTitle = title; ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf; ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn)) SetWindowTextW(hEdit, buf);
}

static void browse_folder(HWND owner, HWND hEdit, const wchar_t *title) {
    wchar_t buf[MAX_PATH] = {0};
    BROWSEINFOW bi; ZeroMemory(&bi, sizeof(bi));
    bi.hwndOwner = owner; bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        if (SHGetPathFromIDListW(pidl, buf)) SetWindowTextW(hEdit, buf);
        CoTaskMemFree(pidl);
    }
}

static void append_log_line(const wchar_t *line) {
    int len = GetWindowTextLengthW(g_hLog);
    SendMessageW(g_hLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(g_hLog, EM_REPLACESEL, FALSE, (LPARAM)line);
    SendMessageW(g_hLog, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
}

static void refresh_air_status(void) {
    wchar_t dir[MAX_PATH] = {0}, resolved[MAX_PATH] = {0};
    GetWindowTextW(g_hSdk, dir, MAX_PATH - 1);
    if (air_sdk_resolve(dir, resolved, MAX_PATH)) {
        wchar_t msg[MAX_PATH + 80];
        swprintf(msg, sizeof(msg) / sizeof(wchar_t), L"Status: Ready (%ls).", resolved);
        SetWindowTextW(g_hSdkStatus, msg);
    } else if (dir[0]) {
        wchar_t msg[MAX_PATH + 96];
        swprintf(msg, sizeof(msg) / sizeof(wchar_t),
                 L"Status: Missing runtimes\\air-captive\\win64 in %ls", dir);
        SetWindowTextW(g_hSdkStatus, msg);
    } else {
        SetWindowTextW(g_hSdkStatus, L"Status: Not selected. Browse to an extracted SDK or click Download.");
    }
}

static void refresh_sp_status(void) {
    wchar_t dir[MAX_PATH] = {0};
    GetWindowTextW(g_hSpDir, dir, MAX_PATH - 1);
    if (starpoint_is_present(dir)) {
        SetWindowTextW(g_hSpStatus, L"Status: Starpoint server detected.");
        SetWindowTextW(g_hSpDl, L"Re-download Starpoint");
    } else {
        SetWindowTextW(g_hSpStatus, L"Status: Not found — click Download to fetch from GitHub.");
        SetWindowTextW(g_hSpDl, L"Download Starpoint");
    }
}

static void update_cdn_controls_enabled(void) {
    int chk = (SendMessageW(g_hDlCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
    int idle = (g_busy == 0);
    EnableWindow(g_hCdnDir, chk && idle);
    EnableWindow(g_hCdnBrowse, chk && idle);
    EnableWindow(g_hDriveUrl, chk && idle);
}

static void sync_local_defaults(void) {
    wchar_t out[MAX_PATH] = {0}, sp[MAX_PATH + 32];
    GetWindowTextW(g_hOut, out, MAX_PATH - 1);
    if (!g_sp_dir_touched && out[0]) {
        swprintf(sp, sizeof(sp) / sizeof(wchar_t), L"%ls\\starpoint", out);
        SetWindowTextW(g_hSpDir, sp);
    }
    GetWindowTextW(g_hSpDir, sp, MAX_PATH - 1);
    if (!g_cdn_dir_touched && sp[0]) {
        wchar_t cdn[MAX_PATH + 16];
        swprintf(cdn, sizeof(cdn) / sizeof(wchar_t), L"%ls\\.cdn", sp);
        SetWindowTextW(g_hCdnDir, cdn);
    }
    refresh_sp_status();
}

static void update_custom_server_controls(void) {
    int custom = (g_srv_mode == 1);
    int idle = (g_busy == 0);
    EnableWindow(g_hCustomSrvUrl, custom && idle);
    EnableWindow(g_hCustomCdnUrl, custom && idle);
}

static void sync_custom_cdn_url(void) {
    if (g_custom_cdn_touched) return;
    wchar_t srv[512] = {0}, cdn[576];
    GetWindowTextW(g_hCustomSrvUrl, srv, 511);
    size_t n = wcslen(srv);
    while (n > 0 && srv[n - 1] == L'/') srv[--n] = L'\0';
    if (n == 0) {
        SetWindowTextW(g_hCustomCdnUrl, L"");
        return;
    }
    swprintf(cdn, sizeof(cdn) / sizeof(wchar_t), L"%ls/patch/Live/2.0.0", srv);
    SetWindowTextW(g_hCustomCdnUrl, cdn);
}

static void update_install_summary(void) {
    wchar_t apk[MAX_PATH] = {0}, out[MAX_PATH] = {0}, srv[512] = {0};
    GetWindowTextW(g_hApk, apk, MAX_PATH - 1);
    GetWindowTextW(g_hOut, out, MAX_PATH - 1);
    const wchar_t *apk_name = wcsrchr(apk, L'\\');
    apk_name = apk_name ? (apk_name + 1) : apk;

    int dl_cdn = 0;
    const wchar_t *mode_label = L"Multiplayer";
    const wchar_t *cdn_label = L"Auto (from dns.worldfp.com)";
    if (g_srv_mode == 2) {
        mode_label = L"Local Server";
        GetWindowTextW(g_hSrvUrl, srv, 511);
        dl_cdn = (SendMessageW(g_hDlCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
        cdn_label = dl_cdn ? L"Yes (Google Drive)" : L"No";
    } else if (g_srv_mode == 1) {
        mode_label = L"Custom Server";
        GetWindowTextW(g_hCustomSrvUrl, srv, 511);
        cdn_label = L"From custom CDN URL";
    } else {
        wcscpy(srv, DEFAULT_MULTI_SERVER);
    }
    wchar_t sum[1024];
    swprintf(sum, sizeof(sum) / sizeof(wchar_t),
             L"APK: %ls    |    Mode: %ls (%ls)\r\nOutput: %ls    |    CDN Download: %ls",
             apk_name, mode_label, srv, out, cdn_label);
    SetWindowTextW(g_hSummary, sum);
}

static void update_header_and_buttons(void) {
    int total = (g_srv_mode == 2) ? 5 : 4;
    int step = 1;
    const wchar_t *title = L"";
    const wchar_t *sub = L"";

    if (g_page == PAGE_APK) {
        step = 1;
        title = L"Step %d of %d — Select Game APK & Install Folder";
        sub = L"Choose your World Flipper 0.0.81.81 APK and where to build the Windows game.";
    } else if (g_page == PAGE_AIR) {
        step = 2;
        title = L"Step %d of %d — Adobe AIR SDK 51.0.1.3";
        sub = L"Select an existing AIR SDK folder, or download it automatically from Wipro.";
    } else if (g_page == PAGE_SERVER) {
        step = 3;
        title = L"Step %d of %d — Server Mode";
        sub = L"Connect to the public multiplayer server or run your own local Starpoint server.";
    } else if (g_page == PAGE_LOCAL) {
        step = 4;
        title = L"Step %d of %d — Local Server & EN Android CDN";
        sub = L"Download the Starpoint server from GitHub and the EN Android CDN from Google Drive.";
    } else {
        step = total;
        title = L"Step %d of %d — Install World Flipper";
        sub = g_build_done ? L"Installation complete! You can now launch the game."
                           : L"Review your choices and click Install to build your game folder.";
    }

    wchar_t tbuf[160];
    swprintf(tbuf, sizeof(tbuf) / sizeof(wchar_t), title, step, total);
    SetWindowTextW(g_hHdrTitle, tbuf);
    SetWindowTextW(g_hHdrSub, sub);

    int idle = (g_busy == 0);
    EnableWindow(g_hBack, idle && g_page > PAGE_APK);
    EnableWindow(g_hNext, idle);
    if (g_page == PAGE_INSTALL) {
        SetWindowTextW(g_hNext, g_build_done ? L"Finish" : L"Install");
    } else {
        SetWindowTextW(g_hNext, L"Next >");
    }
    SetWindowTextW(g_hCancel, g_busy ? L"Cancel" : L"Close");
    ShowWindow(g_hOpenOut, (g_page == PAGE_INSTALL && g_build_done) ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hLaunch, (g_page == PAGE_INSTALL && g_build_done) ? SW_SHOW : SW_HIDE);
}

static void show_page(int page) {
    g_page = page;
    for (int p = 0; p < NUM_PAGES; p++) {
        int show = (p == page) ? SW_SHOW : SW_HIDE;
        for (int i = 0; i < g_page_nctrls[p]; i++) {
            ShowWindow(g_page_ctrls[p][i], show);
        }
    }
    if (page == PAGE_AIR) {
        ShowWindow(g_hSdkProg, (g_busy == 1) ? SW_SHOW : SW_HIDE);
        refresh_air_status();
    } else if (page == PAGE_SERVER) {
        update_custom_server_controls();
    } else if (page == PAGE_LOCAL) {
        sync_local_defaults();
        ShowWindow(g_hSpProg, (g_busy == 2) ? SW_SHOW : SW_HIDE);
        update_cdn_controls_enabled();
    } else if (page == PAGE_INSTALL) {
        update_install_summary();
    }
    update_header_and_buttons();
}

static void set_busy(int mode) {
    g_busy = mode;
    int idle = (mode == 0);
    EnableWindow(g_hSdk, idle);
    EnableWindow(g_hSdkBrowse, idle);
    EnableWindow(g_hSdkDl, idle);
    EnableWindow(g_hSpDir, idle);
    EnableWindow(g_hSpBrowse, idle);
    EnableWindow(g_hSpDl, idle);
    EnableWindow(g_hSrvUrl, idle);
    EnableWindow(g_hCdnUrl, idle);
    EnableWindow(g_hDlCdn, idle);
    update_custom_server_controls();
    update_cdn_controls_enabled();
    if (g_page == PAGE_AIR) ShowWindow(g_hSdkProg, (mode == 1) ? SW_SHOW : SW_HIDE);
    if (g_page == PAGE_LOCAL) ShowWindow(g_hSpProg, (mode == 2) ? SW_SHOW : SW_HIDE);
    update_header_and_buttons();
}

static void start_air_download(HWND hwnd) {
    if (g_busy) return;
    if (!show_air_license_dialog(hwnd)) return;
    /* Download directly next to WorldFlipperSetup.exe (shown clearly on Step 2). */
    swprintf(g_dl_target_dir, sizeof(g_dl_target_dir) / sizeof(wchar_t), L"%ls\\air-51.0.1.3", g_exe_dir);
    InterlockedExchange(&g_task_cancel, 0);
    SendMessageW(g_hSdkProg, PBM_SETPOS, 0, 0);
    {
        wchar_t msg[MAX_PATH + 96];
        swprintf(msg, sizeof(msg) / sizeof(wchar_t), L"Downloading to %ls ...", g_dl_target_dir);
        SetWindowTextW(g_hSdkStatus, msg);
    }
    set_busy(1);
    g_worker = CreateThread(NULL, 0, air_dl_thread_proc, hwnd, 0, NULL);
    if (!g_worker) { set_busy(0); MessageBoxW(hwnd, L"Failed to start download thread.", L"Error", MB_ICONERROR); }
}

static void start_sp_download(HWND hwnd) {
    if (g_busy) return;
    GetWindowTextW(g_hSpDir, g_dl_target_dir, MAX_PATH - 1);
    if (!g_dl_target_dir[0]) {
        MessageBoxW(hwnd, L"Please choose a Starpoint server folder first.", L"Missing Folder", MB_ICONWARNING);
        return;
    }
    InterlockedExchange(&g_task_cancel, 0);
    SendMessageW(g_hSpProg, PBM_SETPOS, 0, 0);
    SetWindowTextW(g_hSpStatus, L"Downloading Starpoint server from GitHub...");
    set_busy(2);
    g_worker = CreateThread(NULL, 0, sp_dl_thread_proc, hwnd, 0, NULL);
    if (!g_worker) { set_busy(0); MessageBoxW(hwnd, L"Failed to start download thread.", L"Error", MB_ICONERROR); }
}

static void start_install(HWND hwnd) {
    if (g_busy) return;
    build_job_t *job = (build_job_t *)calloc(1, sizeof(build_job_t));
    if (!job) return;
    job->hWnd = hwnd;
        GetWindowTextW(g_hApk, job->apk_path, MAX_PATH - 1);
        {
            wchar_t raw_sdk[MAX_PATH] = {0};
            GetWindowTextW(g_hSdk, raw_sdk, MAX_PATH - 1);
            if (!air_sdk_resolve(raw_sdk, job->sdk_dir, MAX_PATH)) {
                wcscpy(job->sdk_dir, raw_sdk);
            }
        }
        GetWindowTextW(g_hOut, job->out_dir, MAX_PATH - 1);

    if (g_srv_mode == 2) {
        GetWindowTextW(g_hSrvUrl, job->server_url, 511);
        GetWindowTextW(g_hCdnUrl, job->cdn_url, 511);
        job->download_cdn = (SendMessageW(g_hDlCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
        GetWindowTextW(g_hCdnDir, job->cdn_dir, MAX_PATH - 1);
        GetWindowTextW(g_hDriveUrl, job->drive_url, 511);
    } else if (g_srv_mode == 1) {
        GetWindowTextW(g_hCustomSrvUrl, job->server_url, 511);
        GetWindowTextW(g_hCustomCdnUrl, job->cdn_url, 511);
        job->download_cdn = 0;
    } else {
        wcscpy(job->server_url, DEFAULT_MULTI_SERVER);
        wcscpy(job->cdn_url, DEFAULT_MULTI_CDN);
        job->download_cdn = 0;
    }

    g_build_done = 0;
    SetWindowTextW(g_hLog, L"");
    SendMessageW(g_hProgress, PBM_SETPOS, 0, 0);
    g_active_job = job;
    set_busy(3);
    g_worker = CreateThread(NULL, 0, build_thread_proc, job, 0, NULL);
    if (!g_worker) {
        free(job); g_active_job = NULL; set_busy(0);
        MessageBoxW(hwnd, L"Failed to start installer thread.", L"Error", MB_ICONERROR);
    }
}

static void handle_next(HWND hwnd) {
    if (g_busy) return;
    if (g_page == PAGE_APK) {
        wchar_t apk[MAX_PATH] = {0}, out[MAX_PATH] = {0};
        GetWindowTextW(g_hApk, apk, MAX_PATH - 1);
        GetWindowTextW(g_hOut, out, MAX_PATH - 1);
        if (!apk[0] || !file_exists_w(apk)) {
            MessageBoxW(hwnd, L"Please select a valid com.kakaogames.wdfp-0.0.81.81.apk file.", L"APK Required", MB_ICONWARNING);
            return;
        }
        const wchar_t *ext = wcsrchr(apk, L'.');
        if (ext && (_wcsicmp(ext, L".xapk") == 0 || _wcsicmp(ext, L".apks") == 0 || _wcsicmp(ext, L".apkm") == 0)) {
            MessageBoxW(hwnd, L"Split archives (.xapk / .apks / .apkm) are not supported.\nUnzip it first and select the base .apk file.", L"Unsupported Archive", MB_ICONWARNING);
            return;
        }
        if (!out[0]) {
            MessageBoxW(hwnd, L"Please choose an install folder.", L"Output Folder Required", MB_ICONWARNING);
            return;
        }
        show_page(PAGE_AIR);
    } else if (g_page == PAGE_AIR) {
        wchar_t sdk[MAX_PATH] = {0};
        GetWindowTextW(g_hSdk, sdk, MAX_PATH - 1);
        if (!air_sdk_is_valid(sdk)) {
            int ans = MessageBoxW(hwnd,
                                  L"Adobe AIR SDK 51.0.1.3 is required.\n\n"
                                  L"Download it automatically from Wipro (airsdk.wxlift.com) now?\n"
                                  L"(You will be asked to accept the license agreement first.)",
                                  L"AIR SDK Required", MB_YESNO | MB_ICONQUESTION);
            if (ans == IDYES) start_air_download(hwnd);
            return;
        }
        show_page(PAGE_SERVER);
    } else if (g_page == PAGE_SERVER) {
        if (SendMessageW(g_hSrvLocal, BM_GETCHECK, 0, 0) == BST_CHECKED) g_srv_mode = 2;
        else if (SendMessageW(g_hSrvCustom, BM_GETCHECK, 0, 0) == BST_CHECKED) g_srv_mode = 1;
        else g_srv_mode = 0;

        if (g_srv_mode == 1) {
            wchar_t srv[512] = {0}, cdn[512] = {0};
            GetWindowTextW(g_hCustomSrvUrl, srv, 511);
            GetWindowTextW(g_hCustomCdnUrl, cdn, 511);
            if (!srv[0]) {
                MessageBoxW(hwnd, L"Please enter your custom server URL (e.g. https://your-server.example).",
                            L"Server URL Required", MB_ICONWARNING);
                return;
            }
            if (!cdn[0]) {
                sync_custom_cdn_url();
            }
        }
        g_build_done = 0;
        /* Skip Local Server & CDN step for both Multiplayer and Custom Server! */
        show_page((g_srv_mode == 2) ? PAGE_LOCAL : PAGE_INSTALL);
    } else if (g_page == PAGE_LOCAL) {
        wchar_t srv[512] = {0}, cdn[512] = {0}, cdndir[MAX_PATH] = {0}, drv[512] = {0};
        GetWindowTextW(g_hSrvUrl, srv, 511);
        GetWindowTextW(g_hCdnUrl, cdn, 511);
        if (!srv[0] || !cdn[0]) {
            MessageBoxW(hwnd, L"Please enter both Server URL and CDN URL.", L"Missing URL", MB_ICONWARNING);
            return;
        }
        if (SendMessageW(g_hDlCdn, BM_GETCHECK, 0, 0) == BST_CHECKED) {
            GetWindowTextW(g_hCdnDir, cdndir, MAX_PATH - 1);
            GetWindowTextW(g_hDriveUrl, drv, 511);
            if (!cdndir[0] || !drv[0]) {
                MessageBoxW(hwnd, L"Please specify both the CDN folder and Google Drive URL.", L"Missing CDN Settings", MB_ICONWARNING);
                return;
            }
        }
        g_build_done = 0;
        show_page(PAGE_INSTALL);
    } else if (g_page == PAGE_INSTALL) {
        if (g_build_done) DestroyWindow(hwnd);
        else start_install(hwnd);
    }
}

static void handle_back(void) {
    if (g_busy) return;
    if (g_page == PAGE_AIR) show_page(PAGE_APK);
    else if (g_page == PAGE_SERVER) show_page(PAGE_AIR);
    else if (g_page == PAGE_LOCAL) show_page(PAGE_SERVER);
    else if (g_page == PAGE_INSTALL) show_page((g_srv_mode == 2) ? PAGE_LOCAL : PAGE_SERVER);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_APP_LOG: {
            wchar_t *s = (wchar_t *)lp;
            if (s) { append_log_line(s); free(s); }
            return 0;
        }
        case WM_APP_STATUS: {
            wchar_t *s = (wchar_t *)lp;
            if (s) {
                if (g_busy == 1) SetWindowTextW(g_hSdkStatus, s);
                else if (g_busy == 2) SetWindowTextW(g_hSpStatus, s);
                else SetWindowTextW(g_hStatus, s);
                free(s);
            }
            return 0;
        }
        case WM_APP_PROGRESS:
            if (g_busy == 1) SendMessageW(g_hSdkProg, PBM_SETPOS, wp, 0);
            else if (g_busy == 2) SendMessageW(g_hSpProg, PBM_SETPOS, wp, 0);
            else SendMessageW(g_hProgress, PBM_SETPOS, wp, 0);
            return 0;
        case WM_APP_AIR_DONE: {
            int ok = (int)wp;
            if (g_worker) { WaitForSingleObject(g_worker, 2000); CloseHandle(g_worker); g_worker = NULL; }
            set_busy(0);
            if (ok) {
                SetWindowTextW(g_hSdk, g_dl_target_dir);
                refresh_air_status();
            }
            return 0;
        }
        case WM_APP_SP_DONE: {
            int ok = (int)wp;
            if (g_worker) { WaitForSingleObject(g_worker, 2000); CloseHandle(g_worker); g_worker = NULL; }
            set_busy(0);
            if (ok) refresh_sp_status();
            return 0;
        }
        case WM_APP_BUILD_DONE: {
            int ok = (int)wp;
            if (g_worker) { WaitForSingleObject(g_worker, 2000); CloseHandle(g_worker); g_worker = NULL; }
            if (g_active_job) {
                wcsncpy(g_last_out_dir, g_active_job->out_dir, MAX_PATH - 1);
                free(g_active_job); g_active_job = NULL;
            }
            g_build_done = ok ? 1 : 0;
            set_busy(0);
            if (ok) {
                wchar_t ln[MAX_PATH + 64];
                swprintf(ln, sizeof(ln) / sizeof(wchar_t), L"%ls\\WorldFlipperLauncher.exe", g_last_out_dir);
                EnableWindow(g_hLaunch, file_exists_w(ln));
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp), code = HIWORD(wp);
            if (id == ID_APK_BROWSE) {
                browse_file(hwnd, g_hApk, L"Select World Flipper 0.0.81.81 APK",
                            L"Android APK (*.apk)\0*.apk\0All Files (*.*)\0*.*\0");
            } else if (id == ID_OUT_BROWSE) {
                browse_folder(hwnd, g_hOut, L"Select install folder for World Flipper");
            } else if (id == ID_SDK_BROWSE) {
                browse_folder(hwnd, g_hSdk, L"Select extracted Adobe AIR SDK 51.0.1.3 folder");
                {
                    wchar_t picked[MAX_PATH] = {0}, resolved[MAX_PATH] = {0};
                    GetWindowTextW(g_hSdk, picked, MAX_PATH - 1);
                    if (air_sdk_resolve(picked, resolved, MAX_PATH) && _wcsicmp(picked, resolved) != 0) {
                        SetWindowTextW(g_hSdk, resolved);
                    }
                }
                refresh_air_status();
            } else if (id == ID_SDK_EDIT && code == EN_CHANGE) {
                refresh_air_status();
            } else if (id == ID_SDK_DOWNLOAD) {
                start_air_download(hwnd);
            } else if (id == ID_SRV_MULTI || id == ID_SRV_CUSTOM || id == ID_SRV_LOCAL) {
                if (SendMessageW(g_hSrvLocal, BM_GETCHECK, 0, 0) == BST_CHECKED) g_srv_mode = 2;
                else if (SendMessageW(g_hSrvCustom, BM_GETCHECK, 0, 0) == BST_CHECKED) g_srv_mode = 1;
                else g_srv_mode = 0;
                update_custom_server_controls();
                update_header_and_buttons();
            } else if (id == ID_CUSTOM_SRV_URL && code == EN_CHANGE) {
                sync_custom_cdn_url();
            } else if (id == ID_CUSTOM_CDN_URL && code == EN_CHANGE && GetFocus() == g_hCustomCdnUrl) {
                g_custom_cdn_touched = 1;
            } else if (id == ID_SP_DIR_BROWSE) {
                g_sp_dir_touched = 1;
                browse_folder(hwnd, g_hSpDir, L"Select Starpoint server folder");
                sync_local_defaults();
            } else if (id == ID_SP_DIR_EDIT && code == EN_CHANGE) {
                if (GetFocus() == g_hSpDir) g_sp_dir_touched = 1;
                refresh_sp_status();
            } else if (id == ID_SP_DOWNLOAD) {
                start_sp_download(hwnd);
            } else if (id == ID_DL_CDN) {
                update_cdn_controls_enabled();
            } else if (id == ID_CDN_DIR_BROWSE) {
                g_cdn_dir_touched = 1;
                browse_folder(hwnd, g_hCdnDir, L"Select destination .cdn folder");
            } else if (id == ID_CDN_DIR_EDIT && code == EN_CHANGE && GetFocus() == g_hCdnDir) {
                g_cdn_dir_touched = 1;
            } else if (id == ID_BACK) {
                handle_back();
            } else if (id == ID_NEXT) {
                handle_next(hwnd);
            } else if (id == ID_OPEN_OUT && g_last_out_dir[0]) {
                ShellExecuteW(hwnd, L"open", g_last_out_dir, NULL, NULL, SW_SHOWNORMAL);
            } else if (id == ID_LAUNCH && g_last_out_dir[0]) {
                wchar_t ln[MAX_PATH + 64];
                swprintf(ln, sizeof(ln) / sizeof(wchar_t), L"%ls\\WorldFlipperLauncher.exe", g_last_out_dir);
                ShellExecuteW(hwnd, L"open", ln, NULL, g_last_out_dir, SW_SHOWNORMAL);
            } else if (id == ID_CANCEL) {
                if (g_busy) {
                    InterlockedExchange(&g_task_cancel, 1);
                    if (g_active_job) InterlockedExchange(&g_active_job->cancel_flag, 1);
                    if (g_busy == 1) SetWindowTextW(g_hSdkStatus, L"Cancelling...");
                    else if (g_busy == 2) SetWindowTextW(g_hSpStatus, L"Cancelling...");
                    else SetWindowTextW(g_hStatus, L"Cancelling...");
                } else {
                    DestroyWindow(hwnd);
                }
            }
            return 0;
        }
        case WM_CLOSE:
            if (g_busy) {
                if (MessageBoxW(hwnd, L"An operation is still running. Cancel and close?",
                                L"World Flipper Setup", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
                InterlockedExchange(&g_task_cancel, 1);
                if (g_active_job) InterlockedExchange(&g_active_job->cancel_flag, 1);
                if (g_worker) { WaitForSingleObject(g_worker, 5000); CloseHandle(g_worker); g_worker = NULL; }
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND add_ctrl(int page, HWND parent, HFONT font, const wchar_t *cls, const wchar_t *text,
                     DWORD style, DWORD exstyle, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(exstyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (c && font) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    if (c && page >= 0 && page < NUM_PAGES && g_page_nctrls[page] < MAX_PAGE_CTRLS) {
        g_page_ctrls[page][g_page_nctrls[page]++] = c;
    }
    return c;
}

static void init_exe_dir(void) {
    DWORD n = GetModuleFileNameW(NULL, g_exe_dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) wcscpy(g_exe_dir, L".");
    else { wchar_t *s = wcsrchr(g_exe_dir, L'\\'); if (s) *s = L'\0'; }
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev; (void)lpCmdLine;
    init_exe_dir();

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc); wc.lpfnWndProc = wnd_proc; wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"WFStarpointSetupWizard";
    RegisterClassExW(&wc);

    int win_w = 580, win_h = 468;
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr = { 0, 0, win_w, win_h };
    AdjustWindowRect(&wr, style, FALSE);
    int ow = wr.right - wr.left, oh = wr.bottom - wr.top;
    g_hWnd = CreateWindowExW(0, wc.lpszClassName, L"World Flipper - Setup Wizard", style,
                             (GetSystemMetrics(SM_CXSCREEN) - ow) / 2,
                             (GetSystemMetrics(SM_CYSCREEN) - oh) / 2,
                             ow, oh, NULL, NULL, hInst, NULL);

    HFONT font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT fontBold = CreateFontW(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT fontHdr = CreateFontW(-17, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT fontMono = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

    int x = 22, cw = win_w - 44, lw = 104, bw = 88, ew = cw - lw - bw - 10;

    /* Shared Header & Dividers */
    g_hHdrTitle = add_ctrl(-1, g_hWnd, fontHdr, L"STATIC", L"", 0, 0, x, 14, cw, 24, 0);
    g_hHdrSub   = add_ctrl(-1, g_hWnd, font, L"STATIC", L"", 0, 0, x, 40, cw, 20, 0);
    add_ctrl(-1, g_hWnd, NULL, L"STATIC", L"", SS_ETCHEDHORZ, 0, 0, 68, win_w, 2, 0);
    add_ctrl(-1, g_hWnd, NULL, L"STATIC", L"", SS_ETCHEDHORZ, 0, 0, 410, win_w, 2, 0);

    /* PAGE 0: APK & Install Folder */
    add_ctrl(PAGE_APK, g_hWnd, font, L"STATIC",
             L"This wizard builds a native Windows x64 copy of World Flipper Global (0.0.81)\r\n"
             L"from your own Android APK. No game assets are included in this installer.",
             0, 0, x, 92, cw, 40, 0);
    add_ctrl(PAGE_APK, g_hWnd, fontBold, L"STATIC", L"World Flipper APK", 0, 0, x, 150, cw, 20, 0);
    add_ctrl(PAGE_APK, g_hWnd, font, L"STATIC", L"APK File:", 0, 0, x, 180, lw, 20, 0);
    g_hApk = add_ctrl(PAGE_APK, g_hWnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + lw, 176, ew, 24, ID_APK_EDIT);
    add_ctrl(PAGE_APK, g_hWnd, font, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 0, x + lw + ew + 10, 175, bw, 26, ID_APK_BROWSE);
    add_ctrl(PAGE_APK, g_hWnd, font, L"STATIC", L"Expected: com.kakaogames.wdfp-0.0.81.81.apk (unzip .xapk / .apks first).",
             0, 0, x + lw, 204, cw - lw, 20, 0);

    add_ctrl(PAGE_APK, g_hWnd, fontBold, L"STATIC", L"Destination", 0, 0, x, 246, cw, 20, 0);
    add_ctrl(PAGE_APK, g_hWnd, font, L"STATIC", L"Install Folder:", 0, 0, x, 276, lw, 20, 0);
    g_hOut = add_ctrl(PAGE_APK, g_hWnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + lw, 272, ew, 24, ID_OUT_EDIT);
    add_ctrl(PAGE_APK, g_hWnd, font, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 0, x + lw + ew + 10, 271, bw, 26, ID_OUT_BROWSE);

    /* PAGE 1: Adobe AIR SDK 51.0.1.3 */
    add_ctrl(PAGE_AIR, g_hWnd, font, L"STATIC",
             L"World Flipper needs the Windows x64 Adobe AIR 51.0.1.3 captive runtime.\r\n"
             L"You can select an already-extracted SDK folder, or download only the required\r\n"
             L"files directly from Wipro's official server (airsdk.wxlift.com).",
             0, 0, x, 92, cw, 58, 0);
    add_ctrl(PAGE_AIR, g_hWnd, font, L"STATIC", L"AIR SDK Dir:", 0, 0, x, 172, lw, 20, 0);
    g_hSdk = add_ctrl(PAGE_AIR, g_hWnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + lw, 168, ew, 24, ID_SDK_EDIT);
    g_hSdkBrowse = add_ctrl(PAGE_AIR, g_hWnd, font, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 0, x + lw + ew + 10, 167, bw, 26, ID_SDK_BROWSE);
    g_hSdkDl = add_ctrl(PAGE_AIR, g_hWnd, fontBold, L"BUTTON", L"Download AIR SDK 51.0.1.3...", BS_PUSHBUTTON | WS_TABSTOP, 0, x, 214, 240, 32, ID_SDK_DOWNLOAD);
    add_ctrl(PAGE_AIR, g_hWnd, font, L"STATIC", L"(~570 MB; asks you to accept Wipro's license first)", 0, 0, x + 252, 221, cw - 252, 20, 0);
    {
        wchar_t dl_hint[MAX_PATH + 64];
        swprintf(dl_hint, sizeof(dl_hint) / sizeof(wchar_t), L"Download destination: %ls\\air-51.0.1.3", g_exe_dir);
        add_ctrl(PAGE_AIR, g_hWnd, font, L"STATIC", dl_hint, 0, 0, x, 250, cw, 18, 0);
    }
    g_hSdkStatus = add_ctrl(PAGE_AIR, g_hWnd, font, L"STATIC", L"", 0, 0, x, 272, cw, 38, 0);
    g_hSdkProg = add_ctrl(PAGE_AIR, g_hWnd, NULL, PROGRESS_CLASSW, L"", PBS_SMOOTH, 0, x, 314, cw, 20, 0);
    SendMessageW(g_hSdkProg, PBM_SETRANGE, 0, MAKELPARAM(0, 1000));

    /* PAGE 2: Server Mode */
    g_hSrvMulti = add_ctrl(PAGE_SERVER, g_hWnd, fontBold, L"BUTTON",
                           L"Connect to multiplayer server (dns.worldfp.com)",
                           BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 0, x, 92, cw, 24, ID_SRV_MULTI);
    add_ctrl(PAGE_SERVER, g_hWnd, font, L"STATIC",
             L"Recommended. Game downloads assets automatically — skips local server & CDN step.",
             0, 0, x + 24, 118, cw - 24, 22, 0);

    g_hSrvCustom = add_ctrl(PAGE_SERVER, g_hWnd, fontBold, L"BUTTON",
                            L"Custom server (e.g. megaflipped or another private server)",
                            BS_AUTORADIOBUTTON | WS_TABSTOP, 0, x, 158, cw, 24, ID_SRV_CUSTOM);
    add_ctrl(PAGE_SERVER, g_hWnd, font, L"STATIC", L"Server URL:", 0, 0, x + 24, 190, 82, 20, 0);
    g_hCustomSrvUrl = add_ctrl(PAGE_SERVER, g_hWnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + 108, 186, cw - 108, 24, ID_CUSTOM_SRV_URL);
    add_ctrl(PAGE_SERVER, g_hWnd, font, L"STATIC", L"CDN URL:", 0, 0, x + 24, 222, 82, 20, 0);
    g_hCustomCdnUrl = add_ctrl(PAGE_SERVER, g_hWnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + 108, 218, cw - 108, 24, ID_CUSTOM_CDN_URL);
    add_ctrl(PAGE_SERVER, g_hWnd, font, L"STATIC",
             L"CDN URL auto-fills as <Server URL>/patch/Live/2.0.0 — edit if your server uses another path.",
             0, 0, x + 108, 246, cw - 108, 20, 0);

    g_hSrvLocal = add_ctrl(PAGE_SERVER, g_hWnd, fontBold, L"BUTTON",
                           L"Run locally (http://127.0.0.1:8000)",
                           BS_AUTORADIOBUTTON | WS_TABSTOP, 0, x, 286, cw, 24, ID_SRV_LOCAL);
    add_ctrl(PAGE_SERVER, g_hWnd, font, L"STATIC",
             L"Self-host Starpoint on your PC. Next step lets you download Starpoint and the\r\n"
             L"EN Android CDN from Google Drive.",
             0, 0, x + 24, 312, cw - 24, 40, 0);

    /* PAGE 3: Local Server & EN Android CDN (skipped for multiplayer!) */
    add_ctrl(PAGE_LOCAL, g_hWnd, fontBold, L"STATIC", L"Starpoint Server (mollie2999/starpoint)", 0, 0, x, 84, cw, 20, 0);
    add_ctrl(PAGE_LOCAL, g_hWnd, font, L"STATIC", L"Server Folder:", 0, 0, x, 112, lw, 20, 0);
    g_hSpDir = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + lw, 108, ew, 24, ID_SP_DIR_EDIT);
    g_hSpBrowse = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 0, x + lw + ew + 10, 107, bw, 26, ID_SP_DIR_BROWSE);
    g_hSpStatus = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"STATIC", L"", 0, 0, x, 142, cw - 178, 22, 0);
    g_hSpDl = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"BUTTON", L"Download Starpoint", BS_PUSHBUTTON | WS_TABSTOP, 0, x + cw - 168, 138, 168, 26, ID_SP_DOWNLOAD);
    g_hSpProg = add_ctrl(PAGE_LOCAL, g_hWnd, NULL, PROGRESS_CLASSW, L"", PBS_SMOOTH, 0, x, 168, cw, 16, 0);
    SendMessageW(g_hSpProg, PBM_SETRANGE, 0, MAKELPARAM(0, 1000));

    add_ctrl(PAGE_LOCAL, g_hWnd, font, L"STATIC", L"Server URL:", 0, 0, x, 196, 78, 20, 0);
    g_hSrvUrl = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"EDIT", DEFAULT_LOCAL_SERVER, ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + 78, 192, 180, 24, ID_SRV_URL);
    add_ctrl(PAGE_LOCAL, g_hWnd, font, L"STATIC", L"CDN URL:", 0, 0, x + 268, 196, 68, 20, 0);
    g_hCdnUrl = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"EDIT", DEFAULT_LOCAL_CDN, ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + 336, 192, cw - 336, 24, ID_CDN_URL);

    add_ctrl(PAGE_LOCAL, g_hWnd, fontBold, L"STATIC", L"EN Android CDN (Google Drive)", 0, 0, x, 232, cw, 20, 0);
    g_hDlCdn = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"BUTTON", L"Download EN Android CDN from Google Drive (~8.8 GB)",
                        BS_AUTOCHECKBOX | WS_TABSTOP, 0, x, 256, cw, 22, ID_DL_CDN);
    add_ctrl(PAGE_LOCAL, g_hWnd, font, L"STATIC", L"CDN Folder:", 0, 0, x, 286, lw, 20, 0);
    g_hCdnDir = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + lw, 282, ew, 24, ID_CDN_DIR_EDIT);
    g_hCdnBrowse = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 0, x + lw + ew + 10, 281, bw, 26, ID_CDN_DIR_BROWSE);
    add_ctrl(PAGE_LOCAL, g_hWnd, font, L"STATIC", L"Drive URL:", 0, 0, x, 318, lw, 20, 0);
    g_hDriveUrl = add_ctrl(PAGE_LOCAL, g_hWnd, font, L"EDIT", DEFAULT_DRIVE_URL, ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + lw, 314, cw - lw, 24, ID_DRIVE_URL);
    add_ctrl(PAGE_LOCAL, g_hWnd, font, L"STATIC", L"Files are saved into <CDN Folder>\\en\\... (resumable; skips already-downloaded files).",
             0, 0, x, 348, cw, 20, 0);

    /* PAGE 4: Install & Progress */
    g_hSummary = add_ctrl(PAGE_INSTALL, g_hWnd, font, L"STATIC", L"", 0, WS_EX_STATICEDGE, x, 84, cw, 44, 0);
    g_hStatus  = add_ctrl(PAGE_INSTALL, g_hWnd, font, L"STATIC", L"Ready. Click Install to begin.", 0, 0, x, 138, cw, 20, ID_STATUS);
    g_hProgress = add_ctrl(PAGE_INSTALL, g_hWnd, NULL, PROGRESS_CLASSW, L"", PBS_SMOOTH, 0, x, 162, cw, 20, ID_PROGRESS);
    SendMessageW(g_hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 1000));
    g_hLog = add_ctrl(PAGE_INSTALL, g_hWnd, fontMono, L"EDIT", L"",
                      ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL | WS_TABSTOP,
                      WS_EX_CLIENTEDGE, x, 192, cw, 204, ID_LOG);

    /* Shared Footer Buttons */
    g_hOpenOut = add_ctrl(-1, g_hWnd, font, L"BUTTON", L"Open Folder", BS_PUSHBUTTON | WS_TABSTOP, 0, x, 424, 104, 30, ID_OPEN_OUT);
    g_hLaunch  = add_ctrl(-1, g_hWnd, fontBold, L"BUTTON", L"Launch Game", BS_PUSHBUTTON | WS_TABSTOP, 0, x + 112, 424, 110, 30, ID_LAUNCH);
    g_hBack    = add_ctrl(-1, g_hWnd, font, L"BUTTON", L"< Back", BS_PUSHBUTTON | WS_TABSTOP, 0, win_w - 22 - 284, 424, 88, 30, ID_BACK);
    g_hNext    = add_ctrl(-1, g_hWnd, fontBold, L"BUTTON", L"Next >", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, win_w - 22 - 188, 424, 92, 30, ID_NEXT);
    g_hCancel  = add_ctrl(-1, g_hWnd, font, L"BUTTON", L"Close", BS_PUSHBUTTON | WS_TABSTOP, 0, win_w - 22 - 88, 424, 88, 30, ID_CANCEL);
    EnableWindow(g_hLaunch, FALSE);

    /* Defaults */
    wchar_t def_out[MAX_PATH + 32];
    swprintf(def_out, sizeof(def_out) / sizeof(wchar_t), L"%ls\\WorldFlipper", g_exe_dir);
    SetWindowTextW(g_hOut, def_out);

    wchar_t def_sdk[MAX_PATH + 64];
    swprintf(def_sdk, sizeof(def_sdk) / sizeof(wchar_t), L"%ls\\air-51.0.1.3", g_exe_dir);
    if (air_sdk_is_valid(def_sdk)) SetWindowTextW(g_hSdk, def_sdk);

    SendMessageW(g_hSrvMulti, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(g_hDlCdn, BM_SETCHECK, BST_CHECKED, 0);
    g_srv_mode = 0;
    update_custom_server_controls();

    show_page(PAGE_APK);
    ShowWindow(g_hWnd, nCmdShow);
    UpdateWindow(g_hWnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_hWnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    DeleteObject(font); DeleteObject(fontBold); DeleteObject(fontHdr); DeleteObject(fontMono);
    return 0;
}
