#include "fre_helpers.h"

#ifndef WF_ANE_ID
#error "WF_ANE_ID must be defined"
#endif

#ifndef WF_ANE_INIT
#error "WF_ANE_INIT must be defined"
#endif

#ifndef WF_ANE_FINAL
#error "WF_ANE_FINAL must be defined"
#endif

#ifndef WF_STUB_PROFILE
#error "WF_STUB_PROFILE must be defined"
#endif

#define WF_PROFILE_GXSHIELD     1
#define WF_PROFILE_CHECKAPP     2
#define WF_PROFILE_GETBUILD     3
#define WF_PROFILE_SCREEN       4
#define WF_PROFILE_VIBRATION    5
#define WF_PROFILE_PUSHSERVICE  6
#define WF_PROFILE_SINGULARSDK  7
#define WF_PROFILE_GAMESERVICES 8
#define WF_PROFILE_INAPPBILLING 9
#define WF_PROFILE_NOOP         10
#define WF_PROFILE_SHARE        11
#define WF_PROFILE_BATTERY      12

#if WF_STUB_PROFILE == WF_PROFILE_BATTERY
#include <stdio.h>
#include <windows.h>

static FREObject fn_battery_is_supported(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)functionData; (void)argc; (void)argv;
    return fre_bool(1);
}

/* Replies "level|state": level 0..1, state 1 = discharging, 2 = charging, 3 = full.
 * Not logged: menus poll this every 120 frames, twice a second at 240 FPS. */
static FREObject fn_battery_info(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData; (void)argc; (void)argv;
    SYSTEM_POWER_STATUS ps;
    int level = 100, state = 3;
    /* BatteryFlag 128 = no battery (desktop PC), 255 = unknown: both report full */
    if (GetSystemPowerStatus(&ps) && !(ps.BatteryFlag & 128) && ps.BatteryLifePercent <= 100) {
        level = ps.BatteryLifePercent;
        if (ps.ACLineStatus == 0) state = 1;
        else if ((ps.BatteryFlag & 8) || level < 100) state = 2;
    }
    char reply[16];
    snprintf(reply, sizeof(reply), "%d.%02d|%d", level / 100, level % 100, state);
    FREDispatchStatusEventAsync(ctx, (const uint8_t *)"battery:info", (const uint8_t *)reply);
    return NULL;
}
#endif

#if WF_STUB_PROFILE == WF_PROFILE_SHARE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static uint32_t share_crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            if (crc & 1u) crc = (crc >> 1) ^ 0xEDB88320u;
            else crc >>= 1;
        }
    }
    return crc;
}

static void share_put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xff);
    p[1] = (uint8_t)((v >> 16) & 0xff);
    p[2] = (uint8_t)((v >> 8) & 0xff);
    p[3] = (uint8_t)(v & 0xff);
}

static int share_write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t hdr[8];
    share_put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    if (fwrite(hdr, 1, 8, f) != 8) return 0;
    if (len > 0 && fwrite(data, 1, len, f) != len) return 0;
    uint32_t crc = 0xFFFFFFFFu;
    crc = share_crc32_update(crc, (const uint8_t *)type, 4);
    if (len > 0) crc = share_crc32_update(crc, data, len);
    crc ^= 0xFFFFFFFFu;
    uint8_t crc_buf[4];
    share_put_be32(crc_buf, crc);
    return fwrite(crc_buf, 1, 4, f) == 4;
}

static int share_write_png_from_bitmap(const char *path, const FREBitmapData2 *bm) {
    if (!path || !bm || !bm->bits32 || bm->width == 0 || bm->height == 0) return 0;
    uint32_t w = bm->width;
    uint32_t h = bm->height;
    uint32_t stride = bm->lineStride32 ? bm->lineStride32 : w;
    size_t row_bytes = 1u + (size_t)w * 4u;
    if (row_bytes > (size_t)0x7FFFFFFFu / h) return 0;
    size_t raw_size = row_bytes * (size_t)h;

    uint8_t *raw = (uint8_t *)malloc(raw_size);
    if (!raw) return 0;

    for (uint32_t y = 0; y < h; y++) {
        uint32_t sy = bm->isInvertedY ? (h - 1u - y) : y;
        const uint32_t *src = bm->bits32 + (size_t)sy * (size_t)stride;
        uint8_t *dst = raw + (size_t)y * row_bytes;
        *dst++ = 0; /* filter type 0 (None) */
        for (uint32_t x = 0; x < w; x++) {
            uint32_t px = src[x];
            uint32_t a = bm->hasAlpha ? ((px >> 24) & 0xffu) : 255u;
            uint32_t r = (px >> 16) & 0xffu;
            uint32_t g = (px >> 8) & 0xffu;
            uint32_t b = px & 0xffu;
            if (bm->hasAlpha && bm->isPremultiplied && a > 0 && a < 255) {
                r = (r * 255u + a / 2u) / a; if (r > 255u) r = 255u;
                g = (g * 255u + a / 2u) / a; if (g > 255u) g = 255u;
                b = (b * 255u + a / 2u) / a; if (b > 255u) b = 255u;
            }
            dst[0] = (uint8_t)r;
            dst[1] = (uint8_t)g;
            dst[2] = (uint8_t)b;
            dst[3] = (uint8_t)a;
            dst += 4;
        }
    }

    /* Wrap raw scanlines in a valid zlib stream using uncompressed DEFLATE stored blocks. */
    const size_t max_blk = 65535u;
    size_t n_blocks = (raw_size + max_blk - 1u) / max_blk;
    size_t zsize = 2u + n_blocks * 5u + raw_size + 4u;
    uint8_t *zbuf = (uint8_t *)malloc(zsize);
    if (!zbuf) {
        free(raw);
        return 0;
    }

    size_t zp = 0;
    zbuf[zp++] = 0x78; /* CMF: deflate, 32K window */
    zbuf[zp++] = 0x01; /* FLG: no dict, fastest, FCHECK ok */

    uint32_t s1 = 1u, s2 = 0u;
    size_t rem = raw_size;
    size_t off = 0u;
    while (rem > 0u) {
        size_t chunk = rem > max_blk ? max_blk : rem;
        uint8_t bfinal = (chunk == rem) ? 1u : 0u;
        uint16_t len16 = (uint16_t)chunk;
        uint16_t nlen16 = (uint16_t)(~len16);
        zbuf[zp++] = bfinal;
        zbuf[zp++] = (uint8_t)(len16 & 0xffu);
        zbuf[zp++] = (uint8_t)((len16 >> 8) & 0xffu);
        zbuf[zp++] = (uint8_t)(nlen16 & 0xffu);
        zbuf[zp++] = (uint8_t)((nlen16 >> 8) & 0xffu);
        memcpy(zbuf + zp, raw + off, chunk);
        zp += chunk;
        for (size_t i = 0; i < chunk; i++) {
            s1 += raw[off + i];
            if (s1 >= 65521u) s1 -= 65521u;
            s2 += s1;
            if (s2 >= 65521u) s2 -= 65521u;
        }
        off += chunk;
        rem -= chunk;
    }
    share_put_be32(zbuf + zp, (s2 << 16) | s1);
    zp += 4u;
    free(raw);

    FILE *f = fopen(path, "wb");
    if (!f) {
        free(zbuf);
        return 0;
    }

    static const uint8_t png_sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    uint8_t ihdr[13];
    share_put_be32(ihdr + 0, w);
    share_put_be32(ihdr + 4, h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 6;  /* color type: RGBA */
    ihdr[10] = 0; /* compression */
    ihdr[11] = 0; /* filter */
    ihdr[12] = 0; /* interlace */

    int ok = (fwrite(png_sig, 1, 8, f) == 8) &&
             share_write_chunk(f, "IHDR", ihdr, 13) &&
             share_write_chunk(f, "IDAT", zbuf, (uint32_t)zp) &&
             share_write_chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(zbuf);
    return ok;
}

static void share_make_out_path(char *out, size_t cap, int index) {
    char dir[MAX_PATH];
    wf_get_exe_dir(dir, sizeof(dir));
    SYSTEMTIME st;
    GetLocalTime(&st);
    for (int attempt = 0; attempt < 100; attempt++) {
        if (index == 0 && attempt == 0) {
            snprintf(out, cap, "%s\\profile_card_%04u%02u%02u_%02u%02u%02u.png",
                     dir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        } else {
            snprintf(out, cap, "%s\\profile_card_%04u%02u%02u_%02u%02u%02u_%d.png",
                     dir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                     index + attempt);
        }
        if (GetFileAttributesA(out) == INVALID_FILE_ATTRIBUTES) {
            return;
        }
    }
}

static FREObject fn_share_is_supported(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)functionData;
    (void)argv;
    wf_log(WF_ANE_ID, "call isSupported(argc=%u) -> true", argc);
    return fre_bool(1);
}

static FREObject fn_share_set_title(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)functionData;
    char *title = (argc >= 1) ? fre_get_utf8_dup(argv[0]) : NULL;
    wf_log(WF_ANE_ID, "call setTitle(argc=%u, title=\"%s\")", argc, title ? title : "");
    free(title);
    return NULL;
}

static FREObject fn_share_save(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData;
    wf_log(WF_ANE_ID, "call share(argc=%u)", argc);
    if (argc < 1 || !argv[0]) {
        FREDispatchStatusEventAsync(ctx, (const uint8_t *)"ShareEvent::error", (const uint8_t *)"No data");
        return NULL;
    }

    uint32_t len = 0;
    if (FREGetArrayLength(argv[0], &len) != FRE_OK || len == 0) {
        wf_log(WF_ANE_ID, "  share: invalid or empty data vector");
        FREDispatchStatusEventAsync(ctx, (const uint8_t *)"ShareEvent::error", (const uint8_t *)"Empty data");
        return NULL;
    }

    int saved = 0;
    char last_path[MAX_PATH + 64] = "";

    for (uint32_t i = 0; i < len; i++) {
        FREObject item = NULL;
        if (FREGetArrayElementAt(argv[0], i, &item) != FRE_OK || !item) continue;

        FREObject data_obj = NULL;
        if (FREGetObjectProperty(item, (const uint8_t *)"data", &data_obj, NULL) != FRE_OK || !data_obj) {
            wf_log(WF_ANE_ID, "  share[%u]: missing data property", i);
            continue;
        }

        FREBitmapData2 bm;
        memset(&bm, 0, sizeof(bm));
        if (FREAcquireBitmapData2(data_obj, &bm) == FRE_OK) {
            wf_log(WF_ANE_ID, "  share[%u]: bitmap %ux%u stride=%u alpha=%u premul=%u invY=%u",
                   i, bm.width, bm.height, bm.lineStride32, bm.hasAlpha, bm.isPremultiplied, bm.isInvertedY);
            if (bm.width == 0 || bm.height == 0 || bm.width > 8192 || bm.height > 8192) {
                FREReleaseBitmapData(data_obj);
                wf_log(WF_ANE_ID, "  share[%u]: rejected invalid bitmap dimensions", i);
                continue;
            }
            char out_path[MAX_PATH + 64];
            share_make_out_path(out_path, sizeof(out_path), saved);
            int ok = share_write_png_from_bitmap(out_path, &bm);
            FREReleaseBitmapData(data_obj);
            if (ok) {
                wf_log(WF_ANE_ID, "  share[%u]: saved %ux%u PNG -> %s", i, bm.width, bm.height, out_path);
                snprintf(last_path, sizeof(last_path), "%s", out_path);
                saved++;
            } else {
                wf_log(WF_ANE_ID, "  share[%u]: FAILED saving %ux%u PNG -> %s", i, bm.width, bm.height, out_path);
            }
            continue;
        }

        char *str = fre_get_utf8_dup(data_obj);
        if (str) {
            uint32_t is_local = 0;
            FREObject local_obj = NULL;
            if (FREGetObjectProperty(item, (const uint8_t *)"isLocalFileUrl", &local_obj, NULL) == FRE_OK && local_obj) {
                FREGetObjectAsBool(local_obj, &is_local);
            }
            wf_log(WF_ANE_ID, "  share[%u]: string (isLocalFileUrl=%u) \"%s\"", i, is_local, str);
            if (is_local) {
                const char *src = str;
                if (_strnicmp(src, "file:///", 8) == 0) src += 8;
                else if (_strnicmp(src, "file://", 7) == 0) src += 7;
                char out_path[MAX_PATH + 64];
                share_make_out_path(out_path, sizeof(out_path), saved);
                if (CopyFileA(src, out_path, FALSE)) {
                    wf_log(WF_ANE_ID, "  share[%u]: copied local file -> %s", i, out_path);
                    snprintf(last_path, sizeof(last_path), "%s", out_path);
                    saved++;
                }
            }
            free(str);
        }
    }

    if (saved > 0) {
        FREDispatchStatusEventAsync(ctx, (const uint8_t *)"ShareEvent::complete", (const uint8_t *)last_path);
    } else {
        FREDispatchStatusEventAsync(ctx, (const uint8_t *)"ShareEvent::error", (const uint8_t *)"Save failed");
    }
    return NULL;
}
#endif

#if WF_STUB_PROFILE == WF_PROFILE_GXSHIELD || \
    WF_STUB_PROFILE == WF_PROFILE_VIBRATION || \
    WF_STUB_PROFILE == WF_PROFILE_PUSHSERVICE || \
    WF_STUB_PROFILE == WF_PROFILE_SINGULARSDK
static FREObject fn_ret_null(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> null", functionData ? (const char *)functionData : "?", argc);
    return NULL;
}
#endif

#if WF_STUB_PROFILE == WF_PROFILE_CHECKAPP || \
    WF_STUB_PROFILE == WF_PROFILE_PUSHSERVICE || \
    WF_STUB_PROFILE == WF_PROFILE_GAMESERVICES || \
    WF_STUB_PROFILE == WF_PROFILE_INAPPBILLING
static FREObject fn_ret_false(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> false", functionData ? (const char *)functionData : "?", argc);
    return fre_bool(0);
}
#endif

#if WF_STUB_PROFILE == WF_PROFILE_GETBUILD
static FREObject fn_ret_str_14(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> \"14\"", functionData ? (const char *)functionData : "?", argc);
    return fre_str("14");
}

static FREObject fn_ret_str_desktop(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> \"Desktop\"", functionData ? (const char *)functionData : "?", argc);
    return fre_str("Desktop");
}
#endif

#if WF_STUB_PROFILE == WF_PROFILE_SCREEN
#include <winnt.h>
#include <wchar.h>

static int g_port_w = 540;
static int g_port_h = 960;
static int g_fullscreen = 0;
static int g_hooks_installed = 0;
static int g_kb_enabled = 1;
static int g_resized_once = 0;

/* Keyboard control config (normalized 0.0..1.0 client coordinates). */
static double g_kb_center_x = 0.50;
static double g_kb_left_x   = 0.25;
static double g_kb_right_x  = 0.75;
static double g_kb_flip_y   = 0.55;
static double g_kb_skill_x[3] = { 0.20, 0.50, 0.80 };
static double g_kb_skill_y    = 0.90;
static double g_kb_skill_dy   = 0.18;

/* Hold state bitmasks so overlapping presses stay held smoothly. */
static unsigned g_flip_center_mask = 0;
static unsigned g_flip_left_mask   = 0;
static unsigned g_flip_right_mask  = 0;

/* Timed skill swipe state machine (runs on top-level HWND timer). */
#define WF_SWIPE_TIMER_ID 0x5746
static HWND g_main_hwnd = NULL;
static int g_swipe_active = 0;
static int g_swipe_step = 0;
static int g_swipe_x = 0;
static int g_swipe_y0 = 0;
static int g_swipe_y1 = 0;

/* Subclass table for main window + direct children (max 16). */
#define WF_MAX_SUBCLASS 16
typedef struct {
    HWND hwnd;
    WNDPROC orig;
} wf_sub_entry_t;
static wf_sub_entry_t g_subs[WF_MAX_SUBCLASS];
static int g_sub_count = 0;

typedef int (WINAPI *pfn_GetSystemMetrics)(int);
typedef BOOL (WINAPI *pfn_GetMonitorInfoW)(HMONITOR, LPMONITORINFO);
typedef BOOL (WINAPI *pfn_EnumDisplaySettingsW)(LPCWSTR, DWORD, DEVMODEW *);
typedef DWORD (WINAPI *pfn_GetFileAttributesW)(LPCWSTR);
typedef BOOL (WINAPI *pfn_GetFileAttributesExW)(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
typedef HANDLE (WINAPI *pfn_CreateFileW)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE (WINAPI *pfn_FindFirstFileW)(LPCWSTR, LPWIN32_FIND_DATAW);

static pfn_GetSystemMetrics g_orig_GetSystemMetrics = NULL;
static pfn_GetMonitorInfoW g_orig_GetMonitorInfoW = NULL;
static pfn_EnumDisplaySettingsW g_orig_EnumDisplaySettingsW = NULL;
static pfn_GetFileAttributesW g_orig_GetFileAttributesW = NULL;
static pfn_GetFileAttributesExW g_orig_GetFileAttributesExW = NULL;
static pfn_CreateFileW g_orig_CreateFileW = NULL;
static pfn_FindFirstFileW g_orig_FindFirstFileW = NULL;

static int g_log_sm = 0, g_log_mi = 0, g_log_eds = 0, g_log_redir = 0;

/* Starpoint's CDN only ships medium_upload (22,081 files) and android_medium_upload (142 files).
 * When the portrait window height is < 1440, World Flipper's get_imageScale() picks "small_" and
 * looks in small_upload / android_small_upload. Fall back transparently to medium_upload /
 * android_medium_upload when the small path is missing (zero extra disk, no admin/symlinks). */
static int wf_rewrite_small_to_medium(LPCWSTR path, WCHAR *out, size_t cap) {
    if (!path || !out || cap == 0) return 0;
    const WCHAR *hit = wcsstr(path, L"small_upload");
    if (!hit) return 0;
    /* Only match path component boundary (\\ or / before small_upload or android_small_upload). */
    const WCHAR *rep_src = hit;
    const WCHAR *rep_dst = L"medium_upload";
    size_t src_len = 12; /* wcslen(L"small_upload") */
    size_t dst_len = 13; /* wcslen(L"medium_upload") */
    if (hit - path >= 8 && wcsncmp(hit - 8, L"android_", 8) == 0) {
        rep_src = hit - 8;
        rep_dst = L"android_medium_upload";
        src_len = 20;
        dst_len = 21;
    }
    if (rep_src > path && rep_src[-1] != L'\\' && rep_src[-1] != L'/') return 0;
    if (rep_src[src_len] != L'\\' && rep_src[src_len] != L'/' && rep_src[src_len] != L'\0') return 0;

    size_t prefix_len = (size_t)(rep_src - path);
    size_t suffix_len = wcslen(rep_src + src_len);
    if (prefix_len + dst_len + suffix_len + 1 > cap) return 0;
    wmemcpy(out, path, prefix_len);
    wmemcpy(out + prefix_len, rep_dst, dst_len);
    wmemcpy(out + prefix_len + dst_len, rep_src + src_len, suffix_len + 1);
    return 1;
}

static DWORD WINAPI hook_GetFileAttributesW(LPCWSTR path) {
    if (!g_orig_GetFileAttributesW) return INVALID_FILE_ATTRIBUTES;
    DWORD r = g_orig_GetFileAttributesW(path);
    if (r == INVALID_FILE_ATTRIBUTES && path) {
        WCHAR alt[MAX_PATH * 2];
        if (wf_rewrite_small_to_medium(path, alt, MAX_PATH * 2)) {
            DWORD r2 = g_orig_GetFileAttributesW(alt);
            if (r2 != INVALID_FILE_ATTRIBUTES) {
                if (g_log_redir < 10) {
                    g_log_redir++;
                    wf_log(WF_ANE_ID, "redir GFA small->medium: %ls", alt);
                }
                return r2;
            }
        }
    }
    return r;
}

static BOOL WINAPI hook_GetFileAttributesExW(LPCWSTR path, GET_FILEEX_INFO_LEVELS lvl, LPVOID info) {
    if (!g_orig_GetFileAttributesExW) return FALSE;
    BOOL ok = g_orig_GetFileAttributesExW(path, lvl, info);
    if (!ok && path) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
            WCHAR alt[MAX_PATH * 2];
            if (wf_rewrite_small_to_medium(path, alt, MAX_PATH * 2)) {
                BOOL ok2 = g_orig_GetFileAttributesExW(alt, lvl, info);
                if (ok2) {
                    if (g_log_redir < 10) {
                        g_log_redir++;
                        wf_log(WF_ANE_ID, "redir GFAE small->medium: %ls", alt);
                    }
                    return TRUE;
                }
            }
        }
        SetLastError(err);
    }
    return ok;
}

static HANDLE WINAPI hook_CreateFileW(
    LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa,
    DWORD disp, DWORD flags, HANDLE tmpl
) {
    if (!g_orig_CreateFileW) return INVALID_HANDLE_VALUE;
    HANDLE h = g_orig_CreateFileW(path, access, share, sa, disp, flags, tmpl);
    if (h == INVALID_HANDLE_VALUE && path && disp == OPEN_EXISTING) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
            WCHAR alt[MAX_PATH * 2];
            if (wf_rewrite_small_to_medium(path, alt, MAX_PATH * 2)) {
                HANDLE h2 = g_orig_CreateFileW(alt, access, share, sa, disp, flags, tmpl);
                if (h2 != INVALID_HANDLE_VALUE) {
                    if (g_log_redir < 10) {
                        g_log_redir++;
                        wf_log(WF_ANE_ID, "redir CF small->medium: %ls", alt);
                    }
                    return h2;
                }
            }
        }
        SetLastError(err);
    }
    return h;
}

static HANDLE WINAPI hook_FindFirstFileW(LPCWSTR path, LPWIN32_FIND_DATAW fd) {
    if (!g_orig_FindFirstFileW) return INVALID_HANDLE_VALUE;
    HANDLE h = g_orig_FindFirstFileW(path, fd);
    if (h == INVALID_HANDLE_VALUE && path) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
            WCHAR alt[MAX_PATH * 2];
            if (wf_rewrite_small_to_medium(path, alt, MAX_PATH * 2)) {
                HANDLE h2 = g_orig_FindFirstFileW(alt, fd);
                if (h2 != INVALID_HANDLE_VALUE) {
                    if (g_log_redir < 10) {
                        g_log_redir++;
                        wf_log(WF_ANE_ID, "redir FFF small->medium: %ls", alt);
                    }
                    return h2;
                }
            }
        }
        SetLastError(err);
    }
    return h;
}

static void wf_screen_get_target(int *out_w, int *out_h) {
    *out_w = g_port_w;
    *out_h = g_port_h;
}

static double wf_read_ini_double(const char *section, const char *key, double def_val) {
    char dir[MAX_PATH], path[MAX_PATH + 32], def_str[32], buf[64];
    wf_get_exe_dir(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s\\starpoint.ini", dir);
    snprintf(def_str, sizeof(def_str), "%.4f", def_val);
    GetPrivateProfileStringA(section, key, def_str, buf, (DWORD)sizeof(buf), path);
    char *end = NULL;
    double v = strtod(buf, &end);
    if (end == buf) return def_val;
    return v;
}

static WNDPROC wf_find_orig_wndproc(HWND hwnd) {
    for (int i = 0; i < g_sub_count; i++) {
        if (g_subs[i].hwnd == hwnd) return g_subs[i].orig;
    }
    return NULL;
}

static void wf_post_mouse_at(HWND top, UINT msg, WPARAM wp, int cx, int cy) {
    if (!top || !IsWindow(top)) return;
    POINT pt = { cx, cy };
    HWND target = ChildWindowFromPointEx(top, pt, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED);
    if (!target || target == top) {
        target = top;
    } else {
        MapWindowPoints(top, target, &pt, 1);
    }
    PostMessageW(target, msg, wp, MAKELPARAM((short)pt.x, (short)pt.y));
}

static void wf_get_client_wh(HWND hwnd, int *w, int *h) {
    RECT rc;
    if (hwnd && GetClientRect(hwnd, &rc) && (rc.right - rc.left) > 0 && (rc.bottom - rc.top) > 0) {
        *w = rc.right - rc.left;
        *h = rc.bottom - rc.top;
    } else {
        *w = g_port_w;
        *h = g_port_h;
    }
}

/* Map normalized x (0..1) into the centered 9:16 play column when wider than 9:16. */
static int wf_kb_x(double nx, int w, int h) {
    if (w * 16 > h * 9) {
        double play_w = (double)h * 9.0 / 16.0;
        double off_x = ((double)w - play_w) * 0.5;
        return (int)(off_x + nx * play_w);
    }
    return (int)(nx * w);
}

static void wf_start_skill_swipe(HWND top, int slot) {
    if (!top || slot < 0 || slot > 2) return;
    int w, h;
    wf_get_client_wh(top, &w, &h);
    if (g_swipe_active) {
        KillTimer(top, WF_SWIPE_TIMER_ID);
        wf_post_mouse_at(top, WM_LBUTTONUP, 0, g_swipe_x, g_swipe_y1);
        g_swipe_active = 0;
    }
    g_swipe_x = wf_kb_x(g_kb_skill_x[slot], w, h);
    g_swipe_y0 = (int)(g_kb_skill_y * h);
    g_swipe_y1 = (int)((g_kb_skill_y - g_kb_skill_dy) * h);
    if (g_swipe_y1 < 1) g_swipe_y1 = 1;
    g_swipe_step = 0;
    g_swipe_active = 1;
    wf_post_mouse_at(top, WM_LBUTTONDOWN, MK_LBUTTON, g_swipe_x, g_swipe_y0);
    SetTimer(top, WF_SWIPE_TIMER_ID, 16, NULL);
}

static void wf_release_all_holds(HWND top) {
    int w, h;
    wf_get_client_wh(top, &w, &h);
    if (g_flip_center_mask) {
        g_flip_center_mask = 0;
        wf_post_mouse_at(top, WM_LBUTTONUP, 0, wf_kb_x(g_kb_center_x, w, h), (int)(g_kb_flip_y * h));
    }
    if (g_flip_left_mask) {
        g_flip_left_mask = 0;
        wf_post_mouse_at(top, WM_LBUTTONUP, 0, wf_kb_x(g_kb_left_x, w, h), (int)(g_kb_flip_y * h));
    }
    if (g_flip_right_mask) {
        g_flip_right_mask = 0;
        wf_post_mouse_at(top, WM_LBUTTONUP, 0, wf_kb_x(g_kb_right_x, w, h), (int)(g_kb_flip_y * h));
    }
    if (g_swipe_active) {
        KillTimer(top, WF_SWIPE_TIMER_ID);
        wf_post_mouse_at(top, WM_LBUTTONUP, 0, g_swipe_x, g_swipe_y1);
        g_swipe_active = 0;
    }
}

static int wf_handle_key(HWND top, UINT msg, WPARAM vk, LPARAM lp) {
    if (!top) return 0;
    if (msg == WM_KEYDOWN && vk == VK_F1 && !(lp & (1L << 30))) {
        g_kb_enabled = !g_kb_enabled;
        if (!g_kb_enabled) wf_release_all_holds(top);
        wf_log(WF_ANE_ID, "keyboard controls toggled -> %s", g_kb_enabled ? "ON" : "OFF");
        return 1;
    }
    if (!g_kb_enabled) return 0;

    int is_down = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
    if (is_down && (lp & (1L << 30))) return 0; /* ignore key repeat */

    int w, h;
    wf_get_client_wh(top, &w, &h);

    /* Center flip/dash: Space, Z, X, Up, Down */
    unsigned cbit = 0;
    if (vk == VK_SPACE) cbit = 1u << 0;
    else if (vk == 'Z') cbit = 1u << 1;
    else if (vk == 'X') cbit = 1u << 2;
    else if (vk == VK_UP) cbit = 1u << 3;
    else if (vk == VK_DOWN) cbit = 1u << 4;
    if (cbit) {
        int x = wf_kb_x(g_kb_center_x, w, h), y = (int)(g_kb_flip_y * h);
        if (is_down) {
            unsigned prev = g_flip_center_mask;
            g_flip_center_mask |= cbit;
            if (!prev) wf_post_mouse_at(top, WM_LBUTTONDOWN, MK_LBUTTON, x, y);
        } else {
            g_flip_center_mask &= ~cbit;
            if (!g_flip_center_mask) wf_post_mouse_at(top, WM_LBUTTONUP, 0, x, y);
        }
        return 1;
    }

    /* Left side flip: Left, Q */
    unsigned lbit = 0;
    if (vk == VK_LEFT) lbit = 1u << 0;
    else if (vk == 'Q') lbit = 1u << 1;
    if (lbit) {
        int x = wf_kb_x(g_kb_left_x, w, h), y = (int)(g_kb_flip_y * h);
        if (is_down) {
            unsigned prev = g_flip_left_mask;
            g_flip_left_mask |= lbit;
            if (!prev) wf_post_mouse_at(top, WM_LBUTTONDOWN, MK_LBUTTON, x, y);
        } else {
            g_flip_left_mask &= ~lbit;
            if (!g_flip_left_mask) wf_post_mouse_at(top, WM_LBUTTONUP, 0, x, y);
        }
        return 1;
    }

    /* Right side flip: Right, E */
    unsigned rbit = 0;
    if (vk == VK_RIGHT) rbit = 1u << 0;
    else if (vk == 'E') rbit = 1u << 1;
    if (rbit) {
        int x = wf_kb_x(g_kb_right_x, w, h), y = (int)(g_kb_flip_y * h);
        if (is_down) {
            unsigned prev = g_flip_right_mask;
            g_flip_right_mask |= rbit;
            if (!prev) wf_post_mouse_at(top, WM_LBUTTONDOWN, MK_LBUTTON, x, y);
        } else {
            g_flip_right_mask &= ~rbit;
            if (!g_flip_right_mask) wf_post_mouse_at(top, WM_LBUTTONUP, 0, x, y);
        }
        return 1;
    }

    /* Skills 1 / 2 / 3 (click + upward swipe) */
    if (is_down) {
        if (vk == '1' || vk == VK_NUMPAD1) { wf_start_skill_swipe(top, 0); return 1; }
        if (vk == '2' || vk == VK_NUMPAD2) { wf_start_skill_swipe(top, 1); return 1; }
        if (vk == '3' || vk == VK_NUMPAD3) { wf_start_skill_swipe(top, 2); return 1; }
    }
    return 0;
}

static LRESULT CALLBACK wf_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC orig = wf_find_orig_wndproc(hwnd);
    if (msg == WM_TIMER && wp == WF_SWIPE_TIMER_ID && hwnd == g_main_hwnd && g_swipe_active) {
        g_swipe_step++;
        if (g_swipe_step <= 3) {
            int y = g_swipe_y0 + (g_swipe_y1 - g_swipe_y0) * g_swipe_step / 3;
            wf_post_mouse_at(g_main_hwnd, WM_MOUSEMOVE, MK_LBUTTON, g_swipe_x, y);
        } else {
            KillTimer(g_main_hwnd, WF_SWIPE_TIMER_ID);
            wf_post_mouse_at(g_main_hwnd, WM_LBUTTONUP, 0, g_swipe_x, g_swipe_y1);
            g_swipe_active = 0;
        }
        return 0;
    }
    if (msg == WM_KILLFOCUS && hwnd == g_main_hwnd) {
        wf_release_all_holds(g_main_hwnd);
    }
    if (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) {
        if (wf_handle_key(g_main_hwnd ? g_main_hwnd : hwnd, msg, wp, lp)) {
            return 0;
        }
    }
    return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

static void wf_subclass_hwnd(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd) || wf_find_orig_wndproc(hwnd) || g_sub_count >= WF_MAX_SUBCLASS) return;
    WNDPROC prev = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)wf_wndproc);
    if (prev && prev != wf_wndproc) {
        g_subs[g_sub_count].hwnd = hwnd;
        g_subs[g_sub_count].orig = prev;
        g_sub_count++;
    }
}

static BOOL CALLBACK wf_enum_child_sub(HWND hwnd, LPARAM lp) {
    (void)lp;
    wf_subclass_hwnd(hwnd);
    return TRUE;
}

static BOOL CALLBACK wf_find_main_cb(HWND hwnd, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    if (!IsWindowVisible(hwnd)) return TRUE;
    wchar_t title[128] = {0};
    GetWindowTextW(hwnd, title, 127);
    if (wcsstr(title, L"World Flipper") != NULL) {
        *(HWND *)lp = hwnd;
        return FALSE;
    }
    if (!*(HWND *)lp) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        if ((rc.right - rc.left) >= 200 && (rc.bottom - rc.top) >= 300) {
            *(HWND *)lp = hwnd;
        }
    }
    return TRUE;
}

static void wf_ensure_window_setup(void) {
    HWND hwnd = g_main_hwnd;
    if (!hwnd || !IsWindow(hwnd)) {
        hwnd = NULL;
        EnumWindows(wf_find_main_cb, (LPARAM)&hwnd);
        if (!hwnd) return;
        g_main_hwnd = hwnd;
    }

    if (!g_resized_once) {
        if (g_fullscreen) {
            MONITORINFO mi;
            memset(&mi, 0, sizeof(mi));
            mi.cbSize = sizeof(mi);
            HMONITOR hm = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
            int mx = 0, my = 0, mw = g_port_w, mh = g_port_h;
            BOOL got = g_orig_GetMonitorInfoW ? g_orig_GetMonitorInfoW(hm, &mi) : GetMonitorInfoW(hm, &mi);
            if (got) {
                mx = mi.rcMonitor.left;
                my = mi.rcMonitor.top;
                mw = mi.rcMonitor.right - mi.rcMonitor.left;
                mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
            }
            LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            style &= ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_BORDER);
            style |= (LONG_PTR)(WS_POPUP | WS_VISIBLE);
            SetWindowLongPtrW(hwnd, GWL_STYLE, style);
            SetWindowPos(hwnd, HWND_TOP, mx, my, mw, mh, SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
            wf_log(WF_ANE_ID, "snapped borderless fullscreen to monitor (%d,%d %dx%d)", mx, my, mw, mh);
            g_resized_once = 1;
        } else {
            RECT cr;
            if (GetClientRect(hwnd, &cr)) {
                int cw = cr.right - cr.left;
                int ch = cr.bottom - cr.top;
                if (cw != g_port_w || ch != g_port_h) {
                    DWORD style = (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE);
                    DWORD exstyle = (DWORD)GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
                    RECT wr = { 0, 0, g_port_w, g_port_h };
                    if (AdjustWindowRectEx(&wr, style, FALSE, exstyle)) {
                        int ow = wr.right - wr.left;
                        int oh = wr.bottom - wr.top;
                        SetWindowPos(hwnd, NULL, 0, 0, ow, oh, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                        wf_log(WF_ANE_ID, "resized window client %dx%d -> %dx%d (outer %dx%d)",
                               cw, ch, g_port_w, g_port_h, ow, oh);
                    }
                }
                g_resized_once = 1;
            }
        }
    }

    int prev_subs = g_sub_count;
    wf_subclass_hwnd(hwnd);
    EnumChildWindows(hwnd, wf_enum_child_sub, 0);
    if (g_sub_count != prev_subs) {
        HMODULE hSelf = GetModuleHandleW(NULL);
        HICON hBig = (HICON)LoadImageW(hSelf, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                       GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
        HICON hSmall = (HICON)LoadImageW(hSelf, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                         GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
        if (hBig) SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hBig);
        if (hSmall) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hSmall);
        wf_log(WF_ANE_ID, "keyboard subclass attached (hwnds=%d, enabled=%d, icon=%d/%d)",
               g_sub_count, g_kb_enabled, hBig != NULL, hSmall != NULL);
    }
}

static int WINAPI hook_GetSystemMetrics(int nIndex) {
    int orig = g_orig_GetSystemMetrics ? g_orig_GetSystemMetrics(nIndex) : 0;
    int w, h;
    wf_screen_get_target(&w, &h);
    int ret = orig;
    switch (nIndex) {
        case SM_CXSCREEN:
        case SM_CXFULLSCREEN:
        case SM_CXVIRTUALSCREEN:
        case SM_CXMAXIMIZED:
            ret = w;
            break;
        case SM_CYSCREEN:
        case SM_CYFULLSCREEN:
        case SM_CYVIRTUALSCREEN:
        case SM_CYMAXIMIZED:
            ret = h;
            break;
        default:
            return orig;
    }
    if (g_log_sm < 10) {
        g_log_sm++;
        wf_log(WF_ANE_ID, "hook GetSystemMetrics(%d): %d -> %d", nIndex, orig, ret);
    }
    return ret;
}

static BOOL WINAPI hook_GetMonitorInfoW(HMONITOR hMonitor, LPMONITORINFO lpmi) {
    if (!g_orig_GetMonitorInfoW) return FALSE;
    BOOL ok = g_orig_GetMonitorInfoW(hMonitor, lpmi);
    if (ok && lpmi && lpmi->cbSize >= sizeof(MONITORINFO)) {
        int w, h;
        wf_screen_get_target(&w, &h);
        if (g_log_mi < 10) {
            g_log_mi++;
            wf_log(WF_ANE_ID, "hook GetMonitorInfoW: (%ld,%ld,%ld,%ld) -> (0,0,%d,%d)",
                   lpmi->rcMonitor.left, lpmi->rcMonitor.top,
                   lpmi->rcMonitor.right, lpmi->rcMonitor.bottom, w, h);
        }
        lpmi->rcMonitor.left = 0;
        lpmi->rcMonitor.top = 0;
        lpmi->rcMonitor.right = w;
        lpmi->rcMonitor.bottom = h;
        lpmi->rcWork.left = 0;
        lpmi->rcWork.top = 0;
        lpmi->rcWork.right = w;
        lpmi->rcWork.bottom = h;
    }
    return ok;
}

static BOOL WINAPI hook_EnumDisplaySettingsW(LPCWSTR dev, DWORD mode, DEVMODEW *dm) {
    if (!g_orig_EnumDisplaySettingsW) return FALSE;
    BOOL ok = g_orig_EnumDisplaySettingsW(dev, mode, dm);
    if (ok && dm && mode == ENUM_CURRENT_SETTINGS) {
        int w, h;
        wf_screen_get_target(&w, &h);
        if (g_log_eds < 10) {
            g_log_eds++;
            wf_log(WF_ANE_ID, "hook EnumDisplaySettingsW(CURRENT): %lux%lu -> %dx%d",
                   (unsigned long)dm->dmPelsWidth, (unsigned long)dm->dmPelsHeight, w, h);
        }
        dm->dmPelsWidth = (DWORD)w;
        dm->dmPelsHeight = (DWORD)h;
    }
    return ok;
}

static int wf_iat_patch(HMODULE mod, const char *dll_name, const char *fn_name, void *hook_fn, void **orig_out) {
    if (!mod) return 0;
    uint8_t *base = (uint8_t *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress || !dir.Size) return 0;

    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress);
    for (; imp->Name; imp++) {
        const char *name = (const char *)(base + imp->Name);
        if (_stricmp(name, dll_name) != 0) continue;
        if (!imp->OriginalFirstThunk || !imp->FirstThunk) continue;
        IMAGE_THUNK_DATA *orig_t = (IMAGE_THUNK_DATA *)(base + imp->OriginalFirstThunk);
        IMAGE_THUNK_DATA *iat_t = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; orig_t->u1.AddressOfData; orig_t++, iat_t++) {
            if (IMAGE_SNAP_BY_ORDINAL(orig_t->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + orig_t->u1.AddressOfData);
            if (strcmp((const char *)ibn->Name, fn_name) != 0) continue;
            DWORD old_prot = 0;
            if (!VirtualProtect(&iat_t->u1.Function, sizeof(void *), PAGE_READWRITE, &old_prot)) {
                return 0;
            }
            if (orig_out && !*orig_out) {
                *orig_out = (void *)(uintptr_t)iat_t->u1.Function;
            }
            iat_t->u1.Function = (uintptr_t)hook_fn;
            VirtualProtect(&iat_t->u1.Function, sizeof(void *), old_prot, &old_prot);
            return 1;
        }
    }
    return 0;
}

static void wf_install_screen_hooks(void) {
    if (g_hooks_installed) return;
    g_hooks_installed = 1;
    char buf[32];
    wf_read_ini("width", "540", buf, sizeof(buf));
    int w = atoi(buf);
    wf_read_ini("height", "960", buf, sizeof(buf));
    int h = atoi(buf);
    if (w >= 240 && w <= 4096) g_port_w = w;
    if (h >= 320 && h <= 4096) g_port_h = h;

    wf_read_ini("fullscreen", "0", buf, sizeof(buf));
    g_fullscreen = (strcmp(buf, "1") == 0);

    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        typedef BOOL (WINAPI *pfnSetDpiCtx)(HANDLE);
        typedef BOOL (WINAPI *pfnSetDpiAware)(void);
        pfnSetDpiCtx fnCtx = (pfnSetDpiCtx)(void *)GetProcAddress(hUser32, "SetProcessDpiAwarenessContext");
        if (!fnCtx || !fnCtx((HANDLE)(INT_PTR)-4)) {
            pfnSetDpiAware fnAware = (pfnSetDpiAware)(void *)GetProcAddress(hUser32, "SetProcessDPIAware");
            if (fnAware) fnAware();
        }
    }

    wf_read_ini("kb_controls", "1", buf, sizeof(buf));
    g_kb_enabled = (strcmp(buf, "0") != 0);

    g_kb_center_x   = wf_read_ini_double("controls", "center_x", 0.50);
    g_kb_left_x     = wf_read_ini_double("controls", "left_x", 0.25);
    g_kb_right_x    = wf_read_ini_double("controls", "right_x", 0.75);
    g_kb_flip_y     = wf_read_ini_double("controls", "flip_y", 0.55);
    g_kb_skill_x[0] = wf_read_ini_double("controls", "skill1_x", 0.20);
    g_kb_skill_x[1] = wf_read_ini_double("controls", "skill2_x", 0.50);
    g_kb_skill_x[2] = wf_read_ini_double("controls", "skill3_x", 0.80);
    g_kb_skill_y    = wf_read_ini_double("controls", "skill_y", 0.90);
    g_kb_skill_dy   = wf_read_ini_double("controls", "skill_swipe_dy", 0.18);

    HMODULE hAir = GetModuleHandleA("Adobe AIR.dll");
    int ok_sm = wf_iat_patch(hAir, "USER32.dll", "GetSystemMetrics", (void *)hook_GetSystemMetrics, (void **)&g_orig_GetSystemMetrics);
    int ok_mi = wf_iat_patch(hAir, "USER32.dll", "GetMonitorInfoW", (void *)hook_GetMonitorInfoW, (void **)&g_orig_GetMonitorInfoW);
    int ok_eds = wf_iat_patch(hAir, "USER32.dll", "EnumDisplaySettingsW", (void *)hook_EnumDisplaySettingsW, (void **)&g_orig_EnumDisplaySettingsW);
    int ok_gfa = wf_iat_patch(hAir, "KERNEL32.dll", "GetFileAttributesW", (void *)hook_GetFileAttributesW, (void **)&g_orig_GetFileAttributesW);
    int ok_gfae = wf_iat_patch(hAir, "KERNEL32.dll", "GetFileAttributesExW", (void *)hook_GetFileAttributesExW, (void **)&g_orig_GetFileAttributesExW);
    int ok_cf = wf_iat_patch(hAir, "KERNEL32.dll", "CreateFileW", (void *)hook_CreateFileW, (void **)&g_orig_CreateFileW);
    int ok_fff = wf_iat_patch(hAir, "KERNEL32.dll", "FindFirstFileW", (void *)hook_FindFirstFileW, (void **)&g_orig_FindFirstFileW);
    wf_log(WF_ANE_ID, "portrait hooks (%dx%d) kb=%d air=%p SM=%d MI=%d EDS=%d GFA=%d GFAE=%d CF=%d FFF=%d",
           g_port_w, g_port_h, g_kb_enabled, (void *)hAir, ok_sm, ok_mi, ok_eds, ok_gfa, ok_gfae, ok_cf, ok_fff);
}

static FREObject fn_ret_vec_zero4(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_ensure_window_setup();
    FREObject vec = fre_vec_zero4();
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> Vector.<Number>[0,0,0,0] (%s)",
           functionData ? (const char *)functionData : "?", argc, vec ? "ok" : "null");
    return vec;
}

static FREObject fn_ret_null(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_ensure_window_setup();
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> null", functionData ? (const char *)functionData : "?", argc);
    return NULL;
}
#endif

#if WF_STUB_PROFILE == WF_PROFILE_SINGULARSDK
static FREObject fn_ret_str_success_json(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> {\"isSuccess\":\"true\"}",
           functionData ? (const char *)functionData : "?", argc);
    return fre_str("{\"isSuccess\":\"true\"}");
}
#endif

#if WF_STUB_PROFILE == WF_PROFILE_INAPPBILLING
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <windows.h>

static FREObject fn_iab_true(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> true", functionData ? (const char *)functionData : "?", argc);
    return fre_bool(1);
}

static FREObject fn_iab_null(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> null", functionData ? (const char *)functionData : "?", argc);
    return NULL;
}

static FREObject fn_iab_empty_array(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)argv;
    FREObject arr = NULL;
    FRENewObject((const uint8_t *)"Array", 0, NULL, &arr, NULL);
    wf_log(WF_ANE_ID, "call %s(argc=%u) -> []", functionData ? (const char *)functionData : "?", argc);
    return arr;
}

static FREObject fn_iab_version(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)functionData; (void)argc; (void)argv;
    wf_log(WF_ANE_ID, "call version -> \"14.0.0\"");
    return fre_str("14.0.0");
}

static FREObject fn_iab_impl(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)functionData; (void)argc; (void)argv;
    wf_log(WF_ANE_ID, "call implementation -> \"Android\"");
    return fre_str("Android");
}

static FREObject fn_iab_setup(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData; (void)argv;
    wf_log(WF_ANE_ID, "call setup(argc=%u) -> dispatch inappbilling:setup:success", argc);
    FREDispatchStatusEventAsync(ctx, (const uint8_t *)"inappbilling:setup:success", (const uint8_t *)"");
    return fre_bool(1);
}

static unsigned long g_iab_tx_seq = 1;
static char g_iab_last_pid[256] = "gs.kg.worldflipper.pakage_monthly";
static char g_iab_last_txid[320] = "";

static void iab_json_escape(const char *in, char *out, size_t out_cap) {
    size_t j = 0;
    for (size_t i = 0; in && in[i] && j + 2 < out_cap; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '"' || c == '\\') {
            out[j++] = '\\';
            out[j++] = (char)c;
        } else if (c >= 0x20 && c < 0x7f) {
            out[j++] = (char)c;
        }
    }
    out[j] = '\0';
}

static int iab_append(char *buf, size_t cap, size_t *pos, const char *fmt, ...) {
    if (*pos >= cap) return 0;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + *pos, cap - *pos, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= cap - *pos) return 0;
    *pos += (size_t)n;
    return 1;
}

static FREObject fn_iab_get_products(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData;
    static char json[32768];
    size_t pos = 0;
    uint32_t count = 0;
    iab_append(json, sizeof(json), &pos, "{\"products\":[");

    if (argc >= 1 && argv[0] != NULL) {
        uint32_t len = 0;
        if (FREGetArrayLength(argv[0], &len) == FRE_OK) {
            for (uint32_t i = 0; i < len; i++) {
                FREObject elem = NULL;
                if (FREGetArrayElementAt(argv[0], i, &elem) != FRE_OK || elem == NULL) continue;
                uint32_t slen = 0;
                const uint8_t *sptr = NULL;
                if (FREGetObjectAsUTF8(elem, &slen, &sptr) != FRE_OK || !sptr) continue;
                char raw[256], esc[320];
                size_t copy = slen < sizeof(raw) - 1 ? slen : sizeof(raw) - 1;
                memcpy(raw, sptr, copy);
                raw[copy] = '\0';
                iab_json_escape(raw, esc, sizeof(esc));
                wf_log(WF_ANE_ID, "  getProducts[%u] = \"%s\"", i, esc);
                if (count > 0) iab_append(json, sizeof(json), &pos, ",");
                iab_append(json, sizeof(json), &pos,
                    "{\"id\":\"%s\",\"type\":\"inapp\",\"title\":\"%s\","
                    "\"description\":\"Free mock purchase (Starpoint)\","
                    "\"currencyCode\":\"USD\",\"currencySymbol\":\"$\","
                    "\"price\":0,\"priceString\":\"FREE\","
                    "\"locale\":\"en_US\",\"countryCode\":\"US\"}",
                    esc, esc);
                count++;
            }
        }
    }

    iab_append(json, sizeof(json), &pos, "]}");
    wf_log(WF_ANE_ID, "call getProducts(argc=%u) -> dispatch inappbilling:products:loaded (%u items)", argc, count);
    FREDispatchStatusEventAsync(ctx, (const uint8_t *)"inappbilling:products:loaded", (const uint8_t *)json);
    return fre_bool(1);
}

static FREObject fn_iab_make_purchase(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData;
    char pid[256] = "";
    if (argc >= 1 && argv[0] != NULL) {
        FREObject pidObj = NULL;
        uint32_t slen = 0;
        const uint8_t *sptr = NULL;
        if (FREGetObjectProperty(argv[0], (const uint8_t *)"productId", &pidObj, NULL) == FRE_OK &&
            pidObj != NULL && FREGetObjectAsUTF8(pidObj, &slen, &sptr) == FRE_OK && sptr) {
            size_t copy = slen < sizeof(pid) - 1 ? slen : sizeof(pid) - 1;
            memcpy(pid, sptr, copy);
            pid[copy] = '\0';
        } else if (FREGetObjectAsUTF8(argv[0], &slen, &sptr) == FRE_OK && sptr) {
            size_t copy = slen < sizeof(pid) - 1 ? slen : sizeof(pid) - 1;
            memcpy(pid, sptr, copy);
            pid[copy] = '\0';
        }
    }
    if (!pid[0]) {
        snprintf(pid, sizeof(pid), "%s", g_iab_last_pid);
    } else {
        snprintf(g_iab_last_pid, sizeof(g_iab_last_pid), "%s", pid);
    }

    char esc_pid[320];
    iab_json_escape(pid, esc_pid, sizeof(esc_pid));
    unsigned long seq = g_iab_tx_seq++;
    DWORD ticks = GetTickCount();
    snprintf(g_iab_last_txid, sizeof(g_iab_last_txid), "mock:%lu:%s", (unsigned long)ticks + seq, esc_pid);

    char json[2048];
    snprintf(json, sizeof(json),
        "{\"purchases\":[{\"productId\":\"%s\",\"quantity\":1,"
        "\"transactionState\":\"transaction:purchased\","
        "\"transactionId\":\"%s\","
        "\"transactionTimestamp\":%llu,"
        "\"transactionReceipt\":\"starpoint-mock-receipt\","
        "\"originalMessage\":\"{}\","
        "\"signature\":\"starpoint-mock-sig\"}]}",
        esc_pid, g_iab_last_txid, (unsigned long long)time(NULL) * 1000ULL);

    wf_log(WF_ANE_ID, "call makePurchase(pid=\"%s\") -> dispatch purchases:updated (tx=%s)", esc_pid, g_iab_last_txid);
    FREDispatchStatusEventAsync(ctx, (const uint8_t *)"purchases:updated", (const uint8_t *)json);
    return fre_bool(1);
}

static FREObject fn_iab_finish_purchase(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData; (void)argv;
    char json[1024];
    snprintf(json, sizeof(json),
        "{\"purchase\":{\"productId\":\"%s\",\"transactionId\":\"%s\",\"transactionState\":\"transaction:purchased\"}}",
        g_iab_last_pid, g_iab_last_txid);
    wf_log(WF_ANE_ID, "call finishPurchase(argc=%u) -> dispatch inappbilling:finish:success", argc);
    FREDispatchStatusEventAsync(ctx, (const uint8_t *)"inappbilling:finish:success", (const uint8_t *)json);
    return fre_bool(1);
}

static FREObject fn_iab_consume_purchase(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData; (void)argv;
    char json[1024];
    snprintf(json, sizeof(json),
        "{\"purchase\":{\"productId\":\"%s\",\"transactionId\":\"%s\",\"transactionState\":\"transaction:purchased\"}}",
        g_iab_last_pid, g_iab_last_txid);
    wf_log(WF_ANE_ID, "call consumePurchase(argc=%u) -> dispatch inappbilling:consume:success", argc);
    FREDispatchStatusEventAsync(ctx, (const uint8_t *)"inappbilling:consume:success", (const uint8_t *)json);
    return fre_bool(1);
}

static FREObject fn_iab_get_purchases(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData; (void)argv;
    wf_log(WF_ANE_ID, "call getPurchases(argc=%u) -> dispatch get:purchases:complete (empty)", argc);
    FREDispatchStatusEventAsync(ctx, (const uint8_t *)"get:purchases:complete",
                                (const uint8_t *)"{\"purchases\":[]}");
    return fre_bool(1);
}

static FREObject fn_iab_restore_purchases(FREContext ctx, void *functionData, uint32_t argc, FREObject argv[]) {
    (void)functionData; (void)argv;
    wf_log(WF_ANE_ID, "call restorePurchases(argc=%u) -> dispatch inappbilling:restore:purchases:success", argc);
    FREDispatchStatusEventAsync(ctx, (const uint8_t *)"inappbilling:restore:purchases:success",
                                (const uint8_t *)"{\"purchases\":[]}");
    return fre_bool(1);
}
#endif

#if WF_STUB_PROFILE == WF_PROFILE_GXSHIELD
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"GXSHIELD_GET_DETECTED", "GXSHIELD_GET_DETECTED", fn_ret_null },
};
#elif WF_STUB_PROFILE == WF_PROFILE_CHECKAPP
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"isRootUser", "isRootUser", fn_ret_false },
};
#elif WF_STUB_PROFILE == WF_PROFILE_GETBUILD
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"getVersionRelease", "getVersionRelease", fn_ret_str_14 },
    { (const uint8_t *)"getModel",          "getModel",          fn_ret_str_desktop },
};
#elif WF_STUB_PROFILE == WF_PROFILE_SCREEN
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"setLayoutInDisplayCutoutMode", "setLayoutInDisplayCutoutMode", fn_ret_null },
    { (const uint8_t *)"resetFullscreen",              "resetFullscreen",              fn_ret_null },
    { (const uint8_t *)"getDisplayCutoutInsets",       "getDisplayCutoutInsets",       fn_ret_vec_zero4 },
};
#elif WF_STUB_PROFILE == WF_PROFILE_VIBRATION
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"vibrate", "vibrate", fn_ret_null },
};
#elif WF_STUB_PROFILE == WF_PROFILE_PUSHSERVICE
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"scheduleLocalNotificationByMsec", "scheduleLocalNotificationByMsec", fn_ret_null },
    { (const uint8_t *)"cancelLocalNotification",         "cancelLocalNotification",         fn_ret_null },
    { (const uint8_t *)"cancelAllLocalNotification",      "cancelAllLocalNotification",      fn_ret_null },
    { (const uint8_t *)"focus",                           "focus",                           fn_ret_null },
    { (const uint8_t *)"IS_PUSH_INITIALIZED",             "IS_PUSH_INITIALIZED",             fn_ret_false },
    { (const uint8_t *)"TRY_INITIALIZE_PUSH",             "TRY_INITIALIZE_PUSH",             fn_ret_null },
};
#elif WF_STUB_PROFILE == WF_PROFILE_SINGULARSDK
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"GETLASTRESULT",                  "GETLASTRESULT",                  fn_ret_str_success_json },
    { (const uint8_t *)"SINGULAR_INIT",                  "SINGULAR_INIT",                  fn_ret_null },
    { (const uint8_t *)"SINGULAR_STARTSESSION",          "SINGULAR_STARTSESSION",          fn_ret_null },
    { (const uint8_t *)"SINGULAR_START",                 "SINGULAR_START",                 fn_ret_null },
    { (const uint8_t *)"SINGULAR_SETCUSTOMUSERID",       "SINGULAR_SETCUSTOMUSERID",       fn_ret_null },
    { (const uint8_t *)"SINGULAR_UNSETCUSTOMUSERID",     "SINGULAR_UNSETCUSTOMUSERID",     fn_ret_null },
    { (const uint8_t *)"SINGULAR_EVENT",                 "SINGULAR_EVENT",                 fn_ret_null },
    { (const uint8_t *)"SINGULAR_EVENTWITHARGS",         "SINGULAR_EVENTWITHARGS",         fn_ret_null },
    { (const uint8_t *)"SINGULAR_EVENTJSON",             "SINGULAR_EVENTJSON",             fn_ret_null },
    { (const uint8_t *)"SINGULAR_REVENUE",               "SINGULAR_REVENUE",               fn_ret_null },
    { (const uint8_t *)"SINGULAR_CUSTOMREVENUE",         "SINGULAR_CUSTOMREVENUE",         fn_ret_null },
    { (const uint8_t *)"SINGULAR_INITWITHSINGULARLINK",  "SINGULAR_INITWITHSINGULARLINK",  fn_ret_null },
    { (const uint8_t *)"SINGULAR_STARTSESSIONANDLAUNCHURL", "SINGULAR_STARTSESSIONANDLAUNCHURL", fn_ret_null },
};
#elif WF_STUB_PROFILE == WF_PROFILE_GAMESERVICES
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"isSupported", "isSupported", fn_ret_false },
};
#elif WF_STUB_PROFILE == WF_PROFILE_INAPPBILLING
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"isSupported",              "isSupported",              fn_iab_true },
    { (const uint8_t *)"isServiceSupported",       "isServiceSupported",       fn_iab_true },
    { (const uint8_t *)"isGetPurchasesSupported",  "isGetPurchasesSupported",  fn_iab_true },
    { (const uint8_t *)"isChangePurchaseSupported","isChangePurchaseSupported",fn_ret_false },
    { (const uint8_t *)"isProductOverlaySupported","isProductOverlaySupported",fn_ret_false },
    { (const uint8_t *)"isProductViewSupported",   "isProductViewSupported",   fn_ret_false },
    { (const uint8_t *)"canMakePayments",          "canMakePayments",          fn_iab_true },
    { (const uint8_t *)"shouldAddPurchase",        "shouldAddPurchase",        fn_ret_false },
    { (const uint8_t *)"version",                  "version",                  fn_iab_version },
    { (const uint8_t *)"implementation",           "implementation",           fn_iab_impl },
    { (const uint8_t *)"setup",                    "setup",                    fn_iab_setup },
    { (const uint8_t *)"getProducts",              "getProducts",              fn_iab_get_products },
    { (const uint8_t *)"getPurchases",             "getPurchases",             fn_iab_get_purchases },
    { (const uint8_t *)"restorePurchases",         "restorePurchases",         fn_iab_restore_purchases },
    { (const uint8_t *)"activeProductIds",         "activeProductIds",         fn_iab_empty_array },
    { (const uint8_t *)"activeProducts",           "activeProducts",           fn_iab_empty_array },
    { (const uint8_t *)"getPendingPurchases",      "getPendingPurchases",      fn_iab_empty_array },
    { (const uint8_t *)"makePurchase",             "makePurchase",             fn_iab_make_purchase },
    { (const uint8_t *)"changePurchase",           "changePurchase",           fn_ret_false },
    { (const uint8_t *)"finishPurchase",           "finishPurchase",           fn_iab_finish_purchase },
    { (const uint8_t *)"consumePurchase",          "consumePurchase",          fn_iab_consume_purchase },
    { (const uint8_t *)"showProductOverlay",       "showProductOverlay",       fn_iab_null },
    { (const uint8_t *)"showProductView",          "showProductView",          fn_iab_null },
    { (const uint8_t *)"dismissProductOverlay",    "dismissProductOverlay",    fn_iab_null },
    { (const uint8_t *)"getUserData",              "getUserData",              fn_iab_null },
    { (const uint8_t *)"cleanup",                  "cleanup",                  fn_iab_null },
};
#elif WF_STUB_PROFILE == WF_PROFILE_SHARE
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"isSupported", "isSupported", fn_share_is_supported },
    { (const uint8_t *)"share",       "share",       fn_share_save },
    { (const uint8_t *)"setTitle",    "setTitle",    fn_share_set_title },
};
#elif WF_STUB_PROFILE == WF_PROFILE_BATTERY
static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"isSupported",    "isSupported",    fn_battery_is_supported },
    { (const uint8_t *)"getBatteryInfo", "getBatteryInfo", fn_battery_info },
};
#elif WF_STUB_PROFILE == WF_PROFILE_NOOP
/* No exported AS functions. */
#else
#error "Unknown WF_STUB_PROFILE"
#endif

static void wf_stub_ctx_initializer(
    void *extData,
    const uint8_t *ctxType,
    FREContext ctx,
    uint32_t *numFunctionsToSet,
    const FRENamedFunction **functionsToSet
) {
    (void)extData;
    (void)ctx;
#if WF_STUB_PROFILE == WF_PROFILE_NOOP
    *numFunctionsToSet = 0;
    *functionsToSet = NULL;
#else
    *numFunctionsToSet = (uint32_t)(sizeof(g_functions) / sizeof(g_functions[0]));
    *functionsToSet = g_functions;
#endif
    wf_log(WF_ANE_ID, "ctx_init type=%s functions=%u", ctxType ? (const char *)ctxType : "(null)", *numFunctionsToSet);
}

static void wf_stub_ctx_finalizer(FREContext ctx) {
    (void)ctx;
    wf_log(WF_ANE_ID, "ctx_final");
}

__declspec(dllexport) void WF_ANE_INIT(
    void **extDataToSet,
    FREContextInitializer *ctxInitializerToSet,
    FREContextFinalizer *ctxFinalizerToSet
) {
    *extDataToSet = NULL;
    *ctxInitializerToSet = wf_stub_ctx_initializer;
    *ctxFinalizerToSet = wf_stub_ctx_finalizer;
    wf_log(WF_ANE_ID, "ext_init");
#if WF_STUB_PROFILE == WF_PROFILE_SCREEN
    wf_install_screen_hooks();
#endif
}

__declspec(dllexport) void WF_ANE_FINAL(void *extData) {
    (void)extData;
    wf_log(WF_ANE_ID, "ext_final");
}
