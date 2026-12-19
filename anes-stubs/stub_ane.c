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
