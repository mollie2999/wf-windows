#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mods.h"
#include "dark_ui.h"
#include "reflipped.h"
#include "theme.h"

#define DEF_SERVER_URL "http://127.0.0.1:8000"
#define DEF_CDN_URL    "http://127.0.0.1:8000/patch/Live/2.0.0"

/* Tab indices */
#define TAB_PLAY    0
#define TAB_DISPLAY 1
#define TAB_MODS    2
#define TAB_SERVER  3
#define NUM_TABS    4

/* Control IDs */
#define ID_NAV_BASE     100
#define ID_LAUNCH       110
#define ID_QUIT         111
#define ID_FOOTER_INFO  112

/* Play page */
#define ID_PLAY_GO_DISPLAY 120
#define ID_PLAY_GO_MODS    121
#define ID_PLAY_GO_SERVER  122
#define ID_KB_CONTROLS     123
#define ID_DXVK_HUD        124
#define ID_DARK_MODE       125

/* Display page */
#define ID_MODE_WINDOWED   130
#define ID_MODE_BORDERLESS 131
#define ID_MODE_FULLSCREEN 132
#define ID_PRESET          133
#define ID_WIDTH           134
#define ID_HEIGHT          135
#define ID_FIT             136
#define ID_NATIVE          137

/* Server page */
#define ID_SERVER_URL      140
#define ID_CDN_URL         141
#define ID_SERVER_RESET    142
#define ID_PORTABLE_CDN    143
#define ID_REFLIPPED_ACCT  144

typedef struct {
    const wchar_t *label;
    int w;
    int h;
} preset_t;

static const preset_t g_presets[] = {
    { L"360 \u00D7 640  (9:16 Phone, 33%)",        360,  640 },
    { L"432 \u00D7 768  (9:16 Phone, 40%)",        432,  768 },
    { L"480 \u00D7 854  (9:16 Phone, 44%)",        480,  854 },
    { L"540 \u00D7 960  (9:16 Recommended)",       540,  960 },
    { L"560 \u00D7 996  (9:16 Max 1080p Win)",     560,  996 },
    { L"582 \u00D7 1036 (9:16 Max 1080p Bdrls)",   582, 1036 },
    { L"666 \u00D7 1000 (2:3 Tablet, 1080p)",      666, 1000 },
    { L"750 \u00D7 1000 (3:4 Tablet, 1080p Win)",  750, 1000 },
    { L"776 \u00D7 1036 (3:4 Tablet, 1080p Bdr)",  776, 1036 },
    { L"840 \u00D7 1000 (5:6 Tablet, 1080p)",      840, 1000 },
    { L"720 \u00D7 1280 (9:16 Phone, 1440p+)",     720, 1280 },
    { L"960 \u00D7 1280 (3:4 Tablet, 1440p+)",     960, 1280 },
    { L"900 \u00D7 1600 (9:16 Phone, 4K)",         900, 1600 },
    { L"1080 \u00D7 1920 (9:16 Phone, 4K)",       1080, 1920 },
    { L"1920 \u00D7 1080 (16:9 Fullscreen)",      1920, 1080 },
    { L"2560 \u00D7 1440 (16:9 Fullscreen)",      2560, 1440 },
    { L"Custom",                                     0,    0 },
};
#define NUM_PRESETS ((int)(sizeof(g_presets) / sizeof(g_presets[0])))

static const wchar_t *g_tab_names[NUM_TABS] = {
    L"Play",
    L"Display",
    L"Mods",
    L"Server",
};

/* Paths */
static wchar_t g_exe_dir_w[MAX_PATH];
static char g_exe_dir[MAX_PATH];
static char g_ini_path[MAX_PATH + 32];
static char g_xml_path[MAX_PATH + 64];

/* App state / handles */
static int g_dpi = 96;
static int g_win_w = 674;
static int g_win_h = 440;
static int g_sidebar_w = 180;
static int g_footer_h = 60;
static int g_active_tab = TAB_PLAY;
static int g_updating = 0;

static HICON g_app_icon = NULL;
static HBRUSH g_br_bg = NULL;
static HBRUSH g_br_card = NULL;
static HBRUSH g_br_footer = NULL;

static HFONT g_font = NULL;
static HFONT g_font_bold = NULL;
static HFONT g_font_small = NULL;
static HFONT g_font_small_bold = NULL;
static HFONT g_font_title = NULL;
static HFONT g_font_brand = NULL;

static HWND g_hMain = NULL;
static HWND g_hNav[NUM_TABS];
static HWND g_hPages[NUM_TABS];
static HWND g_hFooterInfo = NULL;
static HWND g_hLaunch = NULL;
static HWND g_hQuit = NULL;

/* Controls across pages */
static HWND g_hKb = NULL;
static HWND g_hHud = NULL;
static HWND g_hDarkMode = NULL;
static HWND g_hModeWin = NULL;
static HWND g_hModeBdr = NULL;
static HWND g_hModeFs = NULL;
static HWND g_hPreset = NULL;
static HWND g_hW = NULL;
static HWND g_hH = NULL;
static HWND g_hServer = NULL;
static HWND g_hCdn = NULL;
static HWND g_hPortableCdn = NULL;

/* Current settings snapshot for fast reads */
static int g_cur_w = 540;
static int g_cur_h = 960;
static int g_cur_mode = 0; /* 0 = Windowed, 1 = Borderless, 2 = Fullscreen */
static int g_cur_dark_mode = 0;
static int g_dark_percent = -1;      /* >= 0 while DarkModeUI.zip is being generated */
static int g_launch_after_build = 0;
static int g_dark_failed = 0;
#define WM_DARK_PROGRESS (WM_APP + 60) /* wParam: percent */
#define WM_DARK_DONE     (WM_APP + 61) /* wParam: success */
static int g_mod_enabled_count = 0;

static int gcd_int(int a, int b) {
    if (a < 0) a = -a;
    if (b < 0) b = -b;
    while (b != 0) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a > 0 ? a : 1;
}

static void init_paths(void) {
    DWORD n = GetModuleFileNameW(NULL, g_exe_dir_w, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        wcscpy(g_exe_dir_w, L".");
    } else {
        wchar_t *slash = wcsrchr(g_exe_dir_w, L'\\');
        if (slash) *slash = L'\0';
    }
    WideCharToMultiByte(CP_ACP, 0, g_exe_dir_w, -1, g_exe_dir, sizeof(g_exe_dir), NULL, NULL);
    snprintf(g_ini_path, sizeof(g_ini_path), "%s\\starpoint.ini", g_exe_dir);
    snprintf(g_xml_path, sizeof(g_xml_path), "%s\\META-INF\\AIR\\application.xml", g_exe_dir);
    mods_init(g_exe_dir_w);
    dark_ui_init(g_exe_dir_w);
}

static void ini_get(const char *sec, const char *key, const char *def, char *out, DWORD cap) {
    GetPrivateProfileStringA(sec, key, def, out, cap, g_ini_path);
}

static void ini_set(const char *sec, const char *key, const char *val) {
    WritePrivateProfileStringA(sec, key, val, g_ini_path);
}

static void ensure_default_controls_section(void) {
    char buf[32];
    ini_get("controls", "center_x", "", buf, sizeof(buf));
    if (buf[0] != '\0') return;
    ini_set("controls", "center_x", "0.50");
    ini_set("controls", "left_x", "0.25");
    ini_set("controls", "right_x", "0.75");
    ini_set("controls", "flip_y", "0.55");
    ini_set("controls", "skill1_x", "0.20");
    ini_set("controls", "skill2_x", "0.50");
    ini_set("controls", "skill3_x", "0.80");
    ini_set("controls", "skill_y", "0.90");
    ini_set("controls", "skill_swipe_dy", "0.18");
}

static void patch_xml_tag(char **buf, size_t *len, const char *open_tag, const char *close_tag, const char *new_val) {
    char *s = strstr(*buf, open_tag);
    if (!s) return;
    char *val_start = s + strlen(open_tag);
    char *val_end = strstr(val_start, close_tag);
    if (!val_end) return;

    size_t prefix_len = (size_t)(val_start - *buf);
    size_t new_val_len = strlen(new_val);
    size_t suffix_len = *len - (size_t)(val_end - *buf);
    char *nb = (char *)malloc(prefix_len + new_val_len + suffix_len + 1);
    if (!nb) return;
    memcpy(nb, *buf, prefix_len);
    memcpy(nb + prefix_len, new_val, new_val_len);
    memcpy(nb + prefix_len + new_val_len, val_end, suffix_len);
    nb[prefix_len + new_val_len + suffix_len] = '\0';
    free(*buf);
    *buf = nb;
    *len = prefix_len + new_val_len + suffix_len;
}

static void update_application_xml(int w, int h, int borderless, int fullscreen) {
    FILE *f = fopen(g_xml_path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 262144) { fclose(f); return; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return; }
    size_t nread = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[nread] = '\0';
    size_t len = nread;

    char ws[16], hs[16];
    snprintf(ws, sizeof(ws), "%d", w);
    snprintf(hs, sizeof(hs), "%d", h);
    patch_xml_tag(&buf, &len, "<width>", "</width>", ws);
    patch_xml_tag(&buf, &len, "<height>", "</height>", hs);
    patch_xml_tag(&buf, &len, "<fullScreen>", "</fullScreen>", fullscreen ? "true" : "false");

    const char *chrome = (borderless || fullscreen) ? "none" : "standard";
    if (strstr(buf, "<systemChrome>")) {
        patch_xml_tag(&buf, &len, "<systemChrome>", "</systemChrome>", chrome);
    } else {
        char *ins = strstr(buf, "</initialWindow>");
        if (ins) {
            char tag[80];
            snprintf(tag, sizeof(tag), "        <systemChrome>%s</systemChrome>\n    ", chrome);
            size_t tlen = strlen(tag);
            size_t off = (size_t)(ins - buf);
            char *nb = (char *)malloc(len + tlen + 1);
            if (nb) {
                memcpy(nb, buf, off);
                memcpy(nb + off, tag, tlen);
                memcpy(nb + off + tlen, ins, len - off);
                nb[len + tlen] = '\0';
                free(buf);
                buf = nb;
                len += tlen;
            }
        }
    }

    f = fopen(g_xml_path, "wb");
    if (f) {
        fwrite(buf, 1, len, f);
        fclose(f);
    }
    free(buf);
}

static int setup_portable_cdn(void) {
    wchar_t target[MAX_PATH + 32];
    swprintf(target, sizeof(target) / sizeof(wchar_t), L"%ls\\asset_download", g_exe_dir_w);
    if (!CreateDirectoryW(target, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        MessageBoxW(NULL, L"Failed to create asset_download folder next to WorldFlipper.exe.", L"Portable Game Data", MB_ICONERROR);
        return 0;
    }

    wchar_t appdata[MAX_PATH] = {0};
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata) != S_OK || !appdata[0]) {
        MessageBoxW(NULL, L"Could not locate Windows APPDATA folder for portable data link.", L"Portable Game Data", MB_ICONERROR);
        return 0;
    }

    wchar_t app_dir[MAX_PATH + 64];
    wchar_t local_store[MAX_PATH + 80];
    wchar_t link_path[MAX_PATH + 112];
    swprintf(app_dir, sizeof(app_dir) / sizeof(wchar_t), L"%ls\\com.kakaogames.wdfp", appdata);
    swprintf(local_store, sizeof(local_store) / sizeof(wchar_t), L"%ls\\Local Store", app_dir);
    swprintf(link_path, sizeof(link_path) / sizeof(wchar_t), L"%ls\\asset_download", local_store);

    CreateDirectoryW(app_dir, NULL);
    CreateDirectoryW(local_store, NULL);

    DWORD attrs = GetFileAttributesW(link_path);
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        if (attrs & FILE_ATTRIBUTE_REPARSE_POINT) {
            if (!RemoveDirectoryW(link_path)) {
                MessageBoxW(NULL, L"Failed to refresh existing asset_download junction.", L"Portable Game Data", MB_ICONERROR);
                return 0;
            }
        } else {
            int ans = MessageBoxW(
                NULL,
                L"An asset_download folder already exists in %APPDATA%\\com.kakaogames.wdfp\\Local Store.\n\n"
                L"Move or delete it first so the launcher can link it to the folder next to WorldFlipper.exe.\n\n"
                L"Click OK to launch using the existing %APPDATA% folder, or Cancel to abort.",
                L"Portable Game Data",
                MB_OKCANCEL | MB_ICONWARNING
            );
            return (ans == IDOK) ? 1 : 0;
        }
    }

    wchar_t cmd[MAX_PATH * 3 + 128];
    swprintf(cmd, sizeof(cmd) / sizeof(wchar_t), L"cmd.exe /c \"mklink /J \"%ls\" \"%ls\"\"", link_path, target);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        MessageBoxW(NULL, L"Failed to run mklink /J to redirect asset_download.", L"Portable Game Data", MB_ICONERROR);
        return 0;
    }
    WaitForSingleObject(pi.hProcess, 10000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (exit_code != 0) {
        MessageBoxW(NULL, L"Could not create NTFS junction for asset_download.\nMake sure your user folder is on NTFS and the target folder is accessible.", L"Portable Game Data", MB_ICONERROR);
        return 0;
    }
    return 1;
}

static void update_dark_mode_button(void) {
    if (g_hDarkMode) {
        wchar_t label[32];
        if (g_dark_percent >= 0) swprintf(label, 32, L"Building %d%%", g_dark_percent);
        else swprintf(label, 32, L"Dark mode: %ls", g_cur_dark_mode ? L"On" : L"Off");
        SetWindowTextW(g_hDarkMode, label);
        SetPropW(g_hDarkMode, L"wf_bst", (HANDLE)(INT_PTR)(g_cur_dark_mode ? WF_BTN_SOFT_ACCENT : WF_BTN_SECONDARY));
        InvalidateRect(g_hDarkMode, NULL, TRUE);
    }
}

static void set_dark_mode(int on) {
    g_cur_dark_mode = on;
    ini_set("starpoint", "dark_mode", on ? "1" : "0");
    mods_set_enabled_by_name(DARK_UI_ZIP, on);
    update_dark_mode_button();
}

static wchar_t g_dark_err[256];

static void dark_build_progress(int percent, void *userdata) {
    PostMessageW((HWND)userdata, WM_DARK_PROGRESS, (WPARAM)percent, 0);
}

static DWORD WINAPI dark_build_thread(LPVOID param) {
    int ok = dark_ui_build((int)(INT_PTR)param, dark_build_progress, g_hMain, g_dark_err, 256);
    PostMessageW(g_hMain, WM_DARK_DONE, (WPARAM)ok, 0);
    return 0;
}

/* Generate the dark UI from the user's own game files in the background. */
static void start_dark_build(int portable_cdn, int launch_after) {
    g_dark_percent = 0;
    g_launch_after_build = launch_after;
    update_dark_mode_button();
    HANDLE t = CreateThread(NULL, 0, dark_build_thread, (LPVOID)(INT_PTR)portable_cdn, 0, NULL);
    if (t) {
        CloseHandle(t);
    } else {
        swprintf(g_dark_err, 256, L"Could not start the build.");
        PostMessageW(g_hMain, WM_DARK_DONE, 0, 0);
    }
}

static int launch_game(int w, int h, int borderless, int fullscreen, int dxvk_hud, int kb_controls, int portable_cdn, int dark_mode, const char *server_url, const char *cdn_url) {
    char buf[32];
    if (fullscreen) borderless = 1;
    snprintf(buf, sizeof(buf), "%d", w); ini_set("starpoint", "width", buf);
    snprintf(buf, sizeof(buf), "%d", h); ini_set("starpoint", "height", buf);
    ini_set("starpoint", "borderless", borderless ? "1" : "0");
    ini_set("starpoint", "fullscreen", fullscreen ? "1" : "0");
    ini_set("starpoint", "dxvk_hud", dxvk_hud ? "1" : "0");
    ini_set("starpoint", "kb_controls", kb_controls ? "1" : "0");
    ini_set("starpoint", "portable_cdn", portable_cdn ? "1" : "0");
    ini_set("starpoint", "dark_mode", dark_mode ? "1" : "0");
    /* Without up-to-date dark images the game would show light text on light panels: stay light until
     * they can be generated. The saved preference is kept. */
    if (dark_mode && dark_ui_needs_build(portable_cdn)) {
        wchar_t err[256];
        dark_mode = dark_ui_build(portable_cdn, NULL, NULL, err, 256);
    }
    mods_set_enabled_by_name(DARK_UI_ZIP, dark_mode ? 1 : 0);
    if (server_url && server_url[0]) ini_set("starpoint", "server_url", server_url);
    if (cdn_url && cdn_url[0]) ini_set("starpoint", "cdn_url", cdn_url);
    ensure_default_controls_section();
    update_application_xml(w, h, borderless, fullscreen);

    if (portable_cdn && !setup_portable_cdn()) {
        return 0;
    }

    {
        wchar_t mod_err[512] = {0};
        int mod_deferred = 0;
        if (!mods_apply_if_needed(portable_cdn, mod_err, 512, &mod_deferred)) {
            MessageBoxW(NULL, mod_err, L"Mod Apply Failed", MB_ICONERROR);
            return 0;
        }
        if (mod_deferred) dark_mode = 0;
    }

    if (dxvk_hud) {
        SetEnvironmentVariableW(L"DXVK_HUD", L"api,fps");
    } else {
        SetEnvironmentVariableW(L"DXVK_HUD", NULL);
    }
    SetEnvironmentVariableW(L"WF_DARK_MODE", dark_mode ? L"1" : L"0");

    wchar_t game_exe[MAX_PATH + 32];
    swprintf(game_exe, sizeof(game_exe) / sizeof(wchar_t), L"%ls\\WorldFlipper.exe", g_exe_dir_w);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    BOOL ok = CreateProcessW(game_exe, NULL, NULL, NULL, FALSE, 0, NULL, g_exe_dir_w, &si, &pi);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return 1;
    }
    MessageBoxW(NULL, L"Failed to launch WorldFlipper.exe next to WorldFlipperLauncher.exe.", L"World Flipper Launcher", MB_ICONERROR);
    return 0;
}

static int get_edit_int(HWND hwnd, int def_val) {
    wchar_t buf[32] = {0};
    GetWindowTextW(hwnd, buf, 31);
    int v = _wtoi(buf);
    return v > 0 ? v : def_val;
}

static void get_edit_utf8(HWND hwnd, char *out, int cap) {
    wchar_t buf[512] = {0};
    GetWindowTextW(hwnd, buf, 511);
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, out, cap, NULL, NULL);
}

static void set_edit_utf8(HWND hwnd, const char *s) {
    wchar_t buf[512] = {0};
    MultiByteToWideChar(CP_UTF8, 0, s, -1, buf, 511);
    SetWindowTextW(hwnd, buf);
}

static int get_current_mode(void) {
    if (g_hModeFs && SendMessageW(g_hModeFs, BM_GETCHECK, 0, 0) == BST_CHECKED) return 2;
    if (g_hModeBdr && SendMessageW(g_hModeBdr, BM_GETCHECK, 0, 0) == BST_CHECKED) return 1;
    return 0;
}

static void set_current_mode(int mode) {
    g_cur_mode = mode;
    if (!g_hModeWin || !g_hModeBdr || !g_hModeFs) return;
    SendMessageW(g_hModeWin, BM_SETCHECK, mode == 0 ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hModeBdr, BM_SETCHECK, mode == 1 ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hModeFs,  BM_SETCHECK, mode == 2 ? BST_CHECKED : BST_UNCHECKED, 0);
}

static const wchar_t *mode_label(int mode) {
    if (mode == 2) return L"Fullscreen";
    if (mode == 1) return L"Borderless";
    return L"Windowed";
}

static void select_matching_preset(int w, int h) {
    if (!g_hPreset) return;
    int match = NUM_PRESETS - 1;
    for (int i = 0; i < NUM_PRESETS - 1; i++) {
        if (g_presets[i].w == w && g_presets[i].h == h) { match = i; break; }
    }
    SendMessageW(g_hPreset, CB_SETCURSEL, (WPARAM)match, 0);
}

static void sync_summaries(void) {
    g_cur_w = get_edit_int(g_hW, g_cur_w);
    g_cur_h = get_edit_int(g_hH, g_cur_h);
    g_cur_mode = get_current_mode();

    int portable_cdn = g_hPortableCdn ? (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED) : 0;
    wchar_t mod_short[48] = {0};
    mods_get_counts(&g_mod_enabled_count, NULL);
    mods_get_summary(portable_cdn, mod_short, 48, NULL, 0);

    if (g_hFooterInfo) {
        wchar_t info[160];
        swprintf(info, 160, L"%d \u00D7 %d  \u00B7  %ls  \u00B7  %ls",
                 g_cur_w, g_cur_h, mode_label(g_cur_mode), mod_short);
        SetWindowTextW(g_hFooterInfo, info);
    }
    if (g_hNav[TAB_MODS]) {
        InvalidateRect(g_hNav[TAB_MODS], NULL, FALSE);
    }
    if (g_hPages[TAB_PLAY] && IsWindowVisible(g_hPages[TAB_PLAY])) {
        InvalidateRect(g_hPages[TAB_PLAY], NULL, FALSE);
    }
    if (g_hPages[TAB_DISPLAY] && IsWindowVisible(g_hPages[TAB_DISPLAY])) {
        InvalidateRect(g_hPages[TAB_DISPLAY], NULL, FALSE);
    }
}

static void set_wh_edits(int w, int h) {
    wchar_t ws[16], hs[16];
    swprintf(ws, 16, L"%d", w);
    swprintf(hs, 16, L"%d", h);
    g_cur_w = w;
    g_cur_h = h;
    g_updating = 1;
    SetWindowTextW(g_hW, ws);
    SetWindowTextW(g_hH, hs);
    select_matching_preset(w, h);
    g_updating = 0;
    sync_summaries();
}

static void fit_to_screen(void) {
    RECT wa;
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
        wa.left = 0; wa.top = 0;
        wa.right = GetSystemMetrics(SM_CXSCREEN);
        wa.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    int borderless = (get_current_mode() == 1);
    int pad_h = borderless ? 8 : 44;
    int max_h = (wa.bottom - wa.top) - pad_h;
    if (max_h < 320) max_h = 320;
    int h = (max_h / 2) * 2;
    int w = ((h * 9 / 16) / 2) * 2;
    if (get_current_mode() == 2) set_current_mode(0);
    set_wh_edits(w, h);
}

static void switch_tab(int tab) {
    if (tab < 0 || tab >= NUM_TABS) return;
    g_active_tab = tab;
    for (int i = 0; i < NUM_TABS; i++) {
        if (g_hPages[i]) ShowWindow(g_hPages[i], (i == tab) ? SW_SHOW : SW_HIDE);
        if (g_hNav[i]) InvalidateRect(g_hNav[i], NULL, FALSE);
    }
    if (tab == TAB_MODS && g_hPages[TAB_MODS]) {
        mods_panel_refresh(g_hPages[TAB_MODS]);
    }
    sync_summaries();
}

static void on_mods_changed(void *userdata) {
    (void)userdata;
    sync_summaries();
}

static void do_launch(HWND hwnd) {
    int w = get_edit_int(g_hW, 540);
    int h = get_edit_int(g_hH, 960);
    if (w < 240 || w > 4096 || h < 320 || h > 4096) {
        switch_tab(TAB_DISPLAY);
        MessageBoxW(hwnd, L"Width must be 240-4096 and height must be 320-4096.", L"Invalid Resolution", MB_ICONWARNING);
        return;
    }
    int mode = get_current_mode();
    int borderless = (mode == 1 || mode == 2);
    int fullscreen = (mode == 2);
    int hud = (SendMessageW(g_hHud, BM_GETCHECK, 0, 0) == BST_CHECKED);
    int kb = (SendMessageW(g_hKb, BM_GETCHECK, 0, 0) == BST_CHECKED);
    int portable_cdn = (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (g_dark_percent >= 0) {
        g_launch_after_build = 1; /* launch as soon as the dark UI is ready */
        return;
    }
    if (g_cur_dark_mode && !g_dark_failed && dark_ui_needs_build(portable_cdn) && dark_ui_data_ready(portable_cdn)) {
        start_dark_build(portable_cdn, 1); /* e.g. the game data was updated */
        return;
    }
    char srv[512], cdn[512];
    get_edit_utf8(g_hServer, srv, sizeof(srv));
    get_edit_utf8(g_hCdn, cdn, sizeof(cdn));
    if (launch_game(w, h, borderless, fullscreen, hud, kb, portable_cdn, g_cur_dark_mode, srv, cdn)) {
        PostQuitMessage(0);
    }
}

static HWND add_ctrl(HWND parent, HFONT font, const wchar_t *cls, const wchar_t *text,
                     DWORD style, DWORD exstyle, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(exstyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (c && font) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}

/* Simple geometric GDI nav icons (reliable across Windows and Wine) */
static void draw_nav_icon(HDC hdc, int tab, int cx, int cy, COLORREF clr, int dpi) {
    HPEN pen = CreatePen(PS_SOLID, wf_sc(1, dpi) < 1 ? 1 : wf_sc(1, dpi), clr);
    HBRUSH br = CreateSolidBrush(clr);
    HGDIOBJ op = SelectObject(hdc, pen);
    HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    int s = wf_sc(6, dpi);

    if (tab == TAB_PLAY) {
        POINT pts[3] = {
            { cx - s + wf_sc(2, dpi), cy - s },
            { cx + s - wf_sc(1, dpi), cy },
            { cx - s + wf_sc(2, dpi), cy + s }
        };
        SelectObject(hdc, br);
        Polygon(hdc, pts, 3);
    } else if (tab == TAB_DISPLAY) {
        Rectangle(hdc, cx - s - wf_sc(1, dpi), cy - s + wf_sc(1, dpi),
                  cx + s + wf_sc(1, dpi), cy + s - wf_sc(2, dpi));
        MoveToEx(hdc, cx - wf_sc(3, dpi), cy + s, NULL);
        LineTo(hdc, cx + wf_sc(4, dpi), cy + s);
        MoveToEx(hdc, cx, cy + s - wf_sc(2, dpi), NULL);
        LineTo(hdc, cx, cy + s);
    } else if (tab == TAB_MODS) {
        int h = wf_sc(2, dpi);
        Rectangle(hdc, cx - s, cy - s + 1, cx + s, cy - s + 1 + h + 1);
        Rectangle(hdc, cx - s, cy - 1, cx + s, cy + h);
        Rectangle(hdc, cx - s, cy + s - h - 1, cx + s, cy + s);
    } else if (tab == TAB_SERVER) {
        Ellipse(hdc, cx - s, cy - s, cx + s, cy + s);
        MoveToEx(hdc, cx - s + 1, cy, NULL);
        LineTo(hdc, cx + s - 1, cy);
        Ellipse(hdc, cx - wf_sc(3, dpi), cy - s, cx + wf_sc(3, dpi), cy + s);
    }

    SelectObject(hdc, op);
    SelectObject(hdc, ob);
    DeleteObject(pen);
    DeleteObject(br);
}

static void draw_nav_item(const DRAWITEMSTRUCT *dis, int tab) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int active = (tab == g_active_tab);
    int hovered = (GetPropW(dis->hwndItem, L"wf_hov") != NULL);

    HBRUSH bgbr = CreateSolidBrush(WF_CLR_SIDEBAR);
    FillRect(hdc, &rc, bgbr);
    DeleteObject(bgbr);

    if (active) {
        wf_fill_round_rect(hdc, &rc, wf_sc(6, g_dpi), WF_CLR_ACCENT_SOFT, WF_CLR_ACCENT_SOFT);
        wf_fill_rect(hdc, rc.left, rc.top + wf_sc(8, g_dpi), wf_sc(3, g_dpi),
                     (rc.bottom - rc.top) - wf_sc(16, g_dpi), WF_CLR_ACCENT);
    } else if (hovered) {
        wf_fill_round_rect(hdc, &rc, wf_sc(6, g_dpi), WF_CLR_NAV_HOV, WF_CLR_NAV_HOV);
    }

    COLORREF txt_clr = active ? WF_CLR_ACCENT_HOV : WF_CLR_TEXT;
    COLORREF ico_clr = active ? WF_CLR_ACCENT : WF_CLR_MUTED;
    int cy = (rc.top + rc.bottom) / 2;
    draw_nav_icon(hdc, tab, rc.left + wf_sc(20, g_dpi), cy, ico_clr, g_dpi);

    HGDIOBJ of = SelectObject(hdc, active ? g_font_bold : g_font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, txt_clr);
    RECT tr = rc;
    tr.left += wf_sc(38, g_dpi);
    tr.right -= wf_sc(34, g_dpi);
    DrawTextW(hdc, g_tab_names[tab], -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Subtle active mod count badge */
    if (tab == TAB_MODS && g_mod_enabled_count > 0) {
        wchar_t num[16];
        swprintf(num, 16, L"%d", g_mod_enabled_count);
        RECT br = { rc.right - wf_sc(30, g_dpi), cy - wf_sc(9, g_dpi),
                    rc.right - wf_sc(8, g_dpi), cy + wf_sc(9, g_dpi) };
        wf_fill_round_rect(hdc, &br, wf_sc(9, g_dpi),
                           active ? WF_CLR_ACCENT : WF_CLR_BORDER,
                           active ? WF_CLR_ACCENT : WF_CLR_BORDER);
        SelectObject(hdc, g_font_small_bold);
        SetTextColor(hdc, active ? RGB(255, 255, 255) : WF_CLR_TEXT);
        DrawTextW(hdc, num, -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(hdc, of);
}

static void draw_keycap_row(HDC hdc, int x, int y, const wchar_t *key, const wchar_t *desc, int *out_end_x) {
    HGDIOBJ of = SelectObject(hdc, g_font_small_bold);
    SIZE ks = {0};
    GetTextExtentPoint32W(hdc, key, (int)wcslen(key), &ks);
    int kw = ks.cx + wf_sc(12, g_dpi);
    int kh = wf_sc(20, g_dpi);
    RECT kr = { x, y, x + kw, y + kh };
    wf_fill_round_rect(hdc, &kr, wf_sc(4, g_dpi), WF_CLR_KEY_BG, WF_CLR_BORDER);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, WF_CLR_TEXT);
    DrawTextW(hdc, key, -1, &kr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    int tx = x + kw + wf_sc(7, g_dpi);
    SelectObject(hdc, g_font_small);
    SIZE ds = {0};
    GetTextExtentPoint32W(hdc, desc, (int)wcslen(desc), &ds);
    SetTextColor(hdc, WF_CLR_MUTED);
    RECT dr = { tx, y, tx + ds.cx + 2, y + kh };
    DrawTextW(hdc, desc, -1, &dr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(hdc, of);
    if (out_end_x) *out_end_x = tx + ds.cx;
}

static void paint_play_page(HWND hwnd, HDC hdc) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    wf_fill_rect(hdc, 0, 0, rc.right, rc.bottom, WF_CLR_BG);

    int pad = wf_sc(24, g_dpi);
    int cw = rc.right - pad * 2;
    SetBkMode(hdc, TRANSPARENT);

    /* Header */
    HGDIOBJ of = SelectObject(hdc, g_font_title);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT hdr = { pad, wf_sc(18, g_dpi), pad + cw, wf_sc(44, g_dpi) };
    DrawTextW(hdc, L"Play", -1, &hdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, g_font_small);
    SetTextColor(hdc, WF_CLR_MUTED);
    RECT sub = { pad, wf_sc(44, g_dpi), pad + cw, wf_sc(62, g_dpi) };
    DrawTextW(hdc, L"Overview of your current setup before launching.", -1, &sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Card 1: Setup Summary */
    int c1y = wf_sc(68, g_dpi), c1h = wf_sc(114, g_dpi);
    wf_draw_card(hdc, pad, c1y, cw, c1h, g_dpi);

    int lx = pad + wf_sc(16, g_dpi);
    int lw = wf_sc(66, g_dpi);
    int vx = lx + lw;
    int vw = cw - wf_sc(16, g_dpi) - lw - wf_sc(86, g_dpi);
    int rh = wf_sc(37, g_dpi);

    int portable_cdn = g_hPortableCdn ? (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED) : 0;
    wchar_t disp_val[96], mod_val[160], srv_val[256] = {0};
    swprintf(disp_val, 96, L"%d \u00D7 %d  \u00B7  %ls", g_cur_w, g_cur_h, mode_label(g_cur_mode));
    mods_get_summary(portable_cdn, NULL, 0, mod_val, 160);
    if (g_hServer) GetWindowTextW(g_hServer, srv_val, 255);
    if (!srv_val[0]) wcscpy(srv_val, L"http://127.0.0.1:8000");

    const wchar_t *row_lbls[3] = { L"Display", L"Mods", L"Server" };
    const wchar_t *row_vals[3] = { disp_val, mod_val, srv_val };
    for (int i = 0; i < 3; i++) {
        int ry = c1y + i * rh;
        if (i > 0) {
            wf_fill_rect(hdc, lx, ry, cw - wf_sc(32, g_dpi), 1, WF_CLR_BORDER);
        }
        RECT rl = { lx, ry, lx + lw, ry + rh };
        RECT rv = { vx, ry, vx + vw, ry + rh };
        SelectObject(hdc, g_font_small);
        SetTextColor(hdc, WF_CLR_MUTED);
        DrawTextW(hdc, row_lbls[i], -1, &rl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, (i == 2) ? g_font_small : g_font_bold);
        SetTextColor(hdc, WF_CLR_TEXT);
        DrawTextW(hdc, row_vals[i], -1, &rv, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    /* Card 2: Quick Options */
    int c2y = wf_sc(196, g_dpi), c2h = wf_sc(86, g_dpi);
    wf_draw_card(hdc, pad, c2y, cw, c2h, g_dpi);
    SelectObject(hdc, g_font_bold);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT c2t = { lx, c2y + wf_sc(10, g_dpi), pad + cw - wf_sc(16, g_dpi), c2y + wf_sc(30, g_dpi) };
    DrawTextW(hdc, L"Quick Options", -1, &c2t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Card 3: Controls */
    int c3y = wf_sc(296, g_dpi), c3h = wf_sc(66, g_dpi);
    wf_draw_card(hdc, pad, c3y, cw, c3h, g_dpi);
    int next_x = 0;
    int r1y = c3y + wf_sc(11, g_dpi);
    int r2y = c3y + wf_sc(37, g_dpi);
    draw_keycap_row(hdc, lx, r1y, L"Space / Z / X", L"Flip & dash", &next_x);
    draw_keycap_row(hdc, next_x + wf_sc(22, g_dpi), r1y, L"Q / E / Arrows", L"Side flip", NULL);
    draw_keycap_row(hdc, lx, r2y, L"1  2  3", L"Skills (swipe up)", &next_x);
    draw_keycap_row(hdc, next_x + wf_sc(22, g_dpi), r2y, L"F1", L"Toggle keyboard controls", NULL);

    SelectObject(hdc, of);
}

static void paint_display_page(HWND hwnd, HDC hdc) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    wf_fill_rect(hdc, 0, 0, rc.right, rc.bottom, WF_CLR_BG);

    int pad = wf_sc(24, g_dpi);
    int cw = rc.right - pad * 2;
    int lx = pad + wf_sc(16, g_dpi);
    SetBkMode(hdc, TRANSPARENT);

    HGDIOBJ of = SelectObject(hdc, g_font_title);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT hdr = { pad, wf_sc(18, g_dpi), pad + cw, wf_sc(44, g_dpi) };
    DrawTextW(hdc, L"Display", -1, &hdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, g_font_small);
    SetTextColor(hdc, WF_CLR_MUTED);
    RECT sub = { pad, wf_sc(44, g_dpi), pad + cw, wf_sc(62, g_dpi) };
    DrawTextW(hdc, L"Set window mode and resolution for World Flipper.", -1, &sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Card 1: Window Mode */
    int c1y = wf_sc(68, g_dpi), c1h = wf_sc(84, g_dpi);
    wf_draw_card(hdc, pad, c1y, cw, c1h, g_dpi);
    SelectObject(hdc, g_font_bold);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT c1t = { lx, c1y + wf_sc(10, g_dpi), pad + cw - wf_sc(16, g_dpi), c1y + wf_sc(30, g_dpi) };
    DrawTextW(hdc, L"Window Mode", -1, &c1t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    const wchar_t *mode_desc = L"Standard desktop window with title bar and borders.";
    if (g_cur_mode == 1) mode_desc = L"Frameless window at the selected size (no title bar).";
    else if (g_cur_mode == 2) mode_desc = L"Fills your monitor borderlessly with widescreen layout.";
    SelectObject(hdc, g_font_small);
    SetTextColor(hdc, WF_CLR_MUTED);
    RECT mdr = { lx, c1y + wf_sc(58, g_dpi), pad + cw - wf_sc(16, g_dpi), c1y + wf_sc(76, g_dpi) };
    DrawTextW(hdc, mode_desc, -1, &mdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Card 2: Resolution */
    int c2y = wf_sc(166, g_dpi), c2h = wf_sc(196, g_dpi);
    wf_draw_card(hdc, pad, c2y, cw, c2h, g_dpi);
    SelectObject(hdc, g_font_bold);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT c2t = { lx, c2y + wf_sc(10, g_dpi), pad + cw - wf_sc(16, g_dpi), c2y + wf_sc(30, g_dpi) };
    DrawTextW(hdc, L"Resolution", -1, &c2t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Clean padded rounded boxes around borderless edit inputs */
    wf_draw_input_box(hdc, g_hW, hwnd, g_dpi, WF_CLR_INPUT_BDR);
    wf_draw_input_box(hdc, g_hH, hwnd, g_dpi, WF_CLR_INPUT_BDR);

    /* Aspect preview box on the right side of Resolution card */
    int px = pad + cw - wf_sc(138, g_dpi);
    int py = c2y + wf_sc(36, g_dpi);
    int pw = wf_sc(122, g_dpi);
    int ph = wf_sc(142, g_dpi);
    RECT pbox = { px, py, px + pw, py + ph };
    wf_fill_round_rect(hdc, &pbox, wf_sc(6, g_dpi), WF_CLR_BG, WF_CLR_BORDER);

    /* Proportional inner game screen silhouette */
    int max_sw = pw - wf_sc(26, g_dpi);
    int max_sh = ph - wf_sc(58, g_dpi);
    int w_in = g_cur_w > 0 ? g_cur_w : 540;
    int h_in = g_cur_h > 0 ? g_cur_h : 960;
    int sw = max_sw;
    int sh = MulDiv(sw, h_in, w_in);
    if (sh > max_sh) {
        sh = max_sh;
        sw = MulDiv(sh, w_in, h_in);
    }
    if (sw < wf_sc(18, g_dpi)) sw = wf_sc(18, g_dpi);
    if (sh < wf_sc(18, g_dpi)) sh = wf_sc(18, g_dpi);

    int area_cy = py + wf_sc(12, g_dpi) + max_sh / 2;
    int sx = px + (pw - sw) / 2;
    int sy = area_cy - sh / 2;
    RECT scr = { sx, sy, sx + sw, sy + sh };
    wf_fill_round_rect(hdc, &scr, wf_sc(4, g_dpi), WF_CLR_ACCENT_SOFT, WF_CLR_ACCENT);

    /* Ratio & orientation readout (snap near-standard ratios for readability) */
    double ar = (double)w_in / (double)h_in;
    static const struct { int a; int b; } std_ar[] = {
        {9,16}, {16,9}, {3,4}, {4,3}, {2,3}, {3,2}, {5,6}, {16,10}, {21,9}, {1,1}
    };
    wchar_t ratio_str[32] = {0};
    for (int i = 0; i < (int)(sizeof(std_ar) / sizeof(std_ar[0])); i++) {
        double target = (double)std_ar[i].a / (double)std_ar[i].b;
        double diff = ar - target;
        if (diff < 0) diff = -diff;
        if (diff <= target * 0.015) {
            swprintf(ratio_str, 32, L"%d:%d", std_ar[i].a, std_ar[i].b);
            break;
        }
    }
    if (!ratio_str[0]) {
        int g = gcd_int(w_in, h_in);
        int rw = w_in / g, rh = h_in / g;
        if (rw <= 32 && rh <= 32) swprintf(ratio_str, 32, L"%d:%d", rw, rh);
        else swprintf(ratio_str, 32, L"%.2f:1", ar);
    }
    const wchar_t *orient = (w_in > h_in) ? L"Landscape" : (w_in < h_in ? L"Portrait" : L"Square");

    SelectObject(hdc, g_font_bold);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT rr = { px, py + ph - wf_sc(42, g_dpi), px + pw, py + ph - wf_sc(24, g_dpi) };
    DrawTextW(hdc, ratio_str, -1, &rr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, g_font_small);
    SetTextColor(hdc, WF_CLR_MUTED);
    RECT or_r = { px, py + ph - wf_sc(24, g_dpi), px + pw, py + ph - wf_sc(8, g_dpi) };
    DrawTextW(hdc, orient, -1, &or_r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, of);
}

static void paint_server_page(HWND hwnd, HDC hdc) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    wf_fill_rect(hdc, 0, 0, rc.right, rc.bottom, WF_CLR_BG);

    int pad = wf_sc(24, g_dpi);
    int cw = rc.right - pad * 2;
    int lx = pad + wf_sc(16, g_dpi);
    SetBkMode(hdc, TRANSPARENT);

    HGDIOBJ of = SelectObject(hdc, g_font_title);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT hdr = { pad, wf_sc(18, g_dpi), pad + cw, wf_sc(44, g_dpi) };
    DrawTextW(hdc, L"Server", -1, &hdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, g_font_small);
    SetTextColor(hdc, WF_CLR_MUTED);
    RECT sub = { pad, wf_sc(44, g_dpi), pad + cw, wf_sc(62, g_dpi) };
    DrawTextW(hdc, L"Connection endpoints and local game data folder.", -1, &sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Card 1: Server Endpoints */
    wf_draw_card(hdc, pad, wf_sc(66, g_dpi), cw, wf_sc(138, g_dpi), g_dpi);
    SelectObject(hdc, g_font_bold);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT c1t = { lx, wf_sc(74, g_dpi), pad + cw - wf_sc(128, g_dpi), wf_sc(92, g_dpi) };
    DrawTextW(hdc, L"Server Endpoints", -1, &c1t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    wf_draw_input_box(hdc, g_hServer, hwnd, g_dpi, WF_CLR_INPUT_BDR);
    wf_draw_input_box(hdc, g_hCdn, hwnd, g_dpi, WF_CLR_INPUT_BDR);

    /* Card 2: Reflipped / Megaflipped Account & Save */
    wf_draw_card(hdc, pad, wf_sc(214, g_dpi), cw, wf_sc(68, g_dpi), g_dpi);
    SelectObject(hdc, g_font_bold);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT c2t = { lx, wf_sc(224, g_dpi), pad + cw - wf_sc(156, g_dpi), wf_sc(242, g_dpi) };
    DrawTextW(hdc, L"Reflipped Account & Save", -1, &c2t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    wchar_t rf_status[160] = {0};
    int rf_signed_in = 0;
    reflipped_get_status_summary(g_ini_path, rf_status, 160, &rf_signed_in);
    SelectObject(hdc, g_font_small);
    SetTextColor(hdc, rf_signed_in ? WF_CLR_GREEN : WF_CLR_MUTED);
    RECT c2s = { lx, wf_sc(248, g_dpi), pad + cw - wf_sc(156, g_dpi), wf_sc(268, g_dpi) };
    DrawTextW(hdc, rf_status, -1, &c2s, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    /* Card 3: Storage */
    wf_draw_card(hdc, pad, wf_sc(292, g_dpi), cw, wf_sc(76, g_dpi), g_dpi);
    SelectObject(hdc, g_font_bold);
    SetTextColor(hdc, WF_CLR_TEXT);
    RECT c3t = { lx, wf_sc(300, g_dpi), pad + cw - wf_sc(16, g_dpi), wf_sc(318, g_dpi) };
    DrawTextW(hdc, L"Game Data Storage", -1, &c3t, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, of);
}

static LRESULT CALLBACK page_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int page_id = (int)(INT_PTR)GetPropW(hwnd, L"wf_page");
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (page_id == TAB_PLAY) paint_play_page(hwnd, hdc);
            else if (page_id == TAB_DISPLAY) paint_display_page(hwnd, hdc);
            else if (page_id == TAB_SERVER) paint_server_page(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wp;
            HWND ctrl = (HWND)lp;
            int id = GetDlgCtrlID(ctrl);
            SetBkMode(hdc, TRANSPARENT);
            if (id == ID_KB_CONTROLS || id == ID_DXVK_HUD ||
                id == ID_MODE_WINDOWED || id == ID_MODE_BORDERLESS || id == ID_MODE_FULLSCREEN ||
                id == ID_PORTABLE_CDN) {
                SetTextColor(hdc, WF_CLR_TEXT);
                return (LRESULT)g_br_card;
            }
            SetBkColor(hdc, WF_CLR_CARD);
            SetTextColor(hdc, WF_CLR_MUTED);
            return (LRESULT)g_br_card;
        }
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lp;
            if (dis->CtlType == ODT_BUTTON) {
                wf_draw_button(dis, g_dpi, WF_CLR_CARD);
                return TRUE;
            }
            break;
        }
        case WM_COMMAND:
            return SendMessageW(g_hMain, WM_COMMAND, wp, lp);
        case WM_DESTROY:
            RemovePropW(hwnd, L"wf_page");
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK main_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);

            /* Sidebar */
            wf_fill_rect(hdc, 0, 0, g_sidebar_w, g_win_h, WF_CLR_SIDEBAR);
            wf_fill_rect(hdc, g_sidebar_w - 1, 0, 1, g_win_h, WF_CLR_BORDER);

            /* Sidebar brand block */
            int bx = wf_sc(16, g_dpi);
            int tx = bx;
            if (g_app_icon) {
                int isz = wf_sc(30, g_dpi);
                DrawIconEx(hdc, bx, wf_sc(20, g_dpi), g_app_icon, isz, isz, 0, NULL, DI_NORMAL);
                tx = bx + isz + wf_sc(9, g_dpi);
            }
            SetBkMode(hdc, TRANSPARENT);
            HGDIOBJ of = SelectObject(hdc, g_font_brand);
            SetTextColor(hdc, WF_CLR_TEXT);
            RECT br1 = { tx, wf_sc(18, g_dpi), g_sidebar_w - wf_sc(8, g_dpi), wf_sc(37, g_dpi) };
            DrawTextW(hdc, L"World Flipper", -1, &br1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            SelectObject(hdc, g_font_small);
            SetTextColor(hdc, WF_CLR_MUTED);
            RECT br2 = { tx, wf_sc(36, g_dpi), g_sidebar_w - wf_sc(8, g_dpi), wf_sc(52, g_dpi) };
            DrawTextW(hdc, L"Starpoint", -1, &br2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            wf_fill_rect(hdc, wf_sc(16, g_dpi), wf_sc(66, g_dpi), g_sidebar_w - wf_sc(32, g_dpi), 1, WF_CLR_BORDER);

            /* Subtle version tag at bottom of sidebar */
            SetTextColor(hdc, WF_CLR_FAINT);
            RECT vr = { wf_sc(18, g_dpi), g_win_h - wf_sc(36, g_dpi), g_sidebar_w - wf_sc(14, g_dpi), g_win_h - wf_sc(16, g_dpi) };
            DrawTextW(hdc, L"v0.0.81", -1, &vr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            /* Footer bar */
            int fy = g_win_h - g_footer_h;
            wf_fill_rect(hdc, g_sidebar_w, fy, g_win_w - g_sidebar_w, g_footer_h, WF_CLR_FOOTER);
            wf_fill_rect(hdc, g_sidebar_w, fy, g_win_w - g_sidebar_w, 1, WF_CLR_BORDER);

            SelectObject(hdc, of);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wp;
            HWND ctrl = (HWND)lp;
            if (ctrl == g_hFooterInfo) {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, WF_CLR_MUTED);
                return (LRESULT)g_br_footer;
            }
            break;
        }
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lp;
            if (dis->CtlType == ODT_BUTTON) {
                if (dis->CtlID >= ID_NAV_BASE && dis->CtlID < ID_NAV_BASE + NUM_TABS) {
                    draw_nav_item(dis, (int)(dis->CtlID - ID_NAV_BASE));
                    return TRUE;
                }
                wf_draw_button(dis, g_dpi, WF_CLR_FOOTER);
                return TRUE;
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);

            if (id >= ID_NAV_BASE && id < ID_NAV_BASE + NUM_TABS) {
                switch_tab(id - ID_NAV_BASE);
            } else if (id == ID_PLAY_GO_DISPLAY) {
                switch_tab(TAB_DISPLAY);
            } else if (id == ID_PLAY_GO_MODS) {
                switch_tab(TAB_MODS);
            } else if (id == ID_PLAY_GO_SERVER) {
                switch_tab(TAB_SERVER);
            } else if (id == ID_PRESET && code == CBN_SELCHANGE && !g_updating) {
                int sel = (int)SendMessageW(g_hPreset, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < NUM_PRESETS - 1) {
                    int pw = g_presets[sel].w;
                    int ph = g_presets[sel].h;
                    if (pw > ph) {
                        set_current_mode(2);
                    } else if (get_current_mode() == 2) {
                        set_current_mode(0);
                    }
                    set_wh_edits(pw, ph);
                }
            } else if (id == ID_MODE_WINDOWED || id == ID_MODE_BORDERLESS || id == ID_MODE_FULLSCREEN) {
                if (code == BN_CLICKED) {
                    int mode = (id == ID_MODE_FULLSCREEN) ? 2 : (id == ID_MODE_BORDERLESS ? 1 : 0);
                    set_current_mode(mode);
                    if (mode == 2) {
                        set_wh_edits(GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
                    } else {
                        sync_summaries();
                    }
                }
            } else if ((id == ID_WIDTH || id == ID_HEIGHT) && code == EN_CHANGE && !g_updating) {
                int w = get_edit_int(g_hW, 0);
                int h = get_edit_int(g_hH, 0);
                g_updating = 1;
                select_matching_preset(w, h);
                g_updating = 0;
                sync_summaries();
            } else if (id == ID_FIT) {
                fit_to_screen();
            } else if (id == ID_NATIVE) {
                set_current_mode(2);
                set_wh_edits(GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
            } else if (id == ID_PORTABLE_CDN) {
                int portable = (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
                if (g_hPages[TAB_MODS]) mods_panel_set_portable(g_hPages[TAB_MODS], portable);
                sync_summaries();
            } else if (id == ID_SERVER_URL && code == EN_CHANGE && !g_updating) {
                if (g_hPages[TAB_PLAY] && IsWindowVisible(g_hPages[TAB_PLAY])) {
                    InvalidateRect(g_hPages[TAB_PLAY], NULL, FALSE);
                }
            } else if (id == ID_SERVER_RESET) {
                g_updating = 1;
                set_edit_utf8(g_hServer, DEF_SERVER_URL);
                set_edit_utf8(g_hCdn, DEF_CDN_URL);
                g_updating = 0;
                sync_summaries();
            } else if (id == ID_REFLIPPED_ACCT) {
                char cur_srv[512] = "", new_srv[512] = "", new_cdn[512] = "";
                get_edit_utf8(g_hServer, cur_srv, sizeof(cur_srv));
                int changed = reflipped_show_dialog(
                    hwnd, cur_srv, g_ini_path, g_dpi,
                    g_font, g_font_bold, g_font_small, g_font_title,
                    g_br_bg, g_br_card,
                    new_srv, sizeof(new_srv), new_cdn, sizeof(new_cdn)
                );
                if (new_srv[0]) {
                    g_updating = 1;
                    set_edit_utf8(g_hServer, new_srv);
                    if (new_cdn[0]) set_edit_utf8(g_hCdn, new_cdn);
                    g_updating = 0;
                    ini_set("starpoint", "server_url", new_srv);
                    if (new_cdn[0]) ini_set("starpoint", "cdn_url", new_cdn);
                    changed = 1;
                }
                if (changed && g_hPages[TAB_SERVER]) {
                    InvalidateRect(g_hPages[TAB_SERVER], NULL, TRUE);
                }
                sync_summaries();
            } else if (id == ID_DARK_MODE) {
                int portable = (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
                if (g_dark_percent >= 0) return 0;
                if (g_cur_dark_mode || !dark_ui_needs_build(portable)) {
                    set_dark_mode(!g_cur_dark_mode);
                    sync_summaries();
                } else if (dark_ui_data_ready(portable)) {
                    start_dark_build(portable, 0);
                } else {
                    MessageBoxW(hwnd,
                                L"Dark mode is made from your own game files, and they are not downloaded yet.\n\n"
                                L"Start the game once, let the in-game download finish, then turn dark mode on.\n\n"
                                L"Checked for \"asset_download\" in %APPDATA%\\com.kakaogames.wdfp\\Local Store "
                                L"and next to WorldFlipper.exe.",
                                L"Dark Mode", MB_ICONINFORMATION);
                }
            } else if (id == ID_LAUNCH) {
                do_launch(hwnd);
            } else if (id == ID_QUIT) {
                PostQuitMessage(0);
            }
            return 0;
        }
        case WM_DARK_PROGRESS:
            if (g_dark_percent >= 0) {
                g_dark_percent = (int)wp;
                update_dark_mode_button();
            }
            return 0;
        case WM_DARK_DONE: {
            int launch = g_launch_after_build;
            g_dark_percent = -1;
            g_launch_after_build = 0;
            g_dark_failed = !wp;
            if (wp) {
                set_dark_mode(1);
                if (g_hPages[TAB_MODS]) mods_panel_refresh(g_hPages[TAB_MODS]);
            } else {
                update_dark_mode_button();
                MessageBoxW(hwnd, g_dark_err, L"Dark Mode", MB_ICONWARNING);
            }
            sync_summaries();
            if (launch) do_launch(hwnd);
            return 0;
        }
        case WM_CLOSE:
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND create_page(HINSTANCE hInst, int tab, int x, int y, int w, int h) {
    HWND p = CreateWindowExW(
        0, L"WFStarpointPage", L"",
        WS_CHILD | WS_CLIPCHILDREN,
        x, y, w, h, g_hMain, NULL, hInst, NULL
    );
    SetPropW(p, L"wf_page", (HANDLE)(INT_PTR)tab);
    return p;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev;
    init_paths();

    char wbuf[32], hbuf[32], bbuf[16], fsbuf[16], hudbuf[16], kbbuf[16], pcdnbuf[16], dmbuf[16], srv[512], cdn[512];
    ini_get("starpoint", "width", "540", wbuf, sizeof(wbuf));
    ini_get("starpoint", "height", "960", hbuf, sizeof(hbuf));
    ini_get("starpoint", "borderless", "0", bbuf, sizeof(bbuf));
    ini_get("starpoint", "fullscreen", "0", fsbuf, sizeof(fsbuf));
    ini_get("starpoint", "dxvk_hud", "0", hudbuf, sizeof(hudbuf));
    ini_get("starpoint", "kb_controls", "1", kbbuf, sizeof(kbbuf));
    ini_get("starpoint", "portable_cdn", "0", pcdnbuf, sizeof(pcdnbuf));
    ini_get("starpoint", "dark_mode", "0", dmbuf, sizeof(dmbuf));
    ini_get("starpoint", "server_url", DEF_SERVER_URL, srv, sizeof(srv));
    ini_get("starpoint", "cdn_url", DEF_CDN_URL, cdn, sizeof(cdn));

    g_cur_w = atoi(wbuf); if (g_cur_w < 240 || g_cur_w > 4096) g_cur_w = 540;
    g_cur_h = atoi(hbuf); if (g_cur_h < 320 || g_cur_h > 4096) g_cur_h = 960;
    int cur_borderless = (strcmp(bbuf, "1") == 0);
    int cur_fullscreen = (strcmp(fsbuf, "1") == 0);
    int cur_hud = (strcmp(hudbuf, "1") == 0);
    int cur_kb = (strcmp(kbbuf, "0") != 0);
    int cur_portable_cdn = (strcmp(pcdnbuf, "1") == 0);
    g_cur_dark_mode = (strcmp(dmbuf, "1") == 0);
    g_cur_mode = cur_fullscreen ? 2 : (cur_borderless ? 1 : 0);

    if (lpCmdLine && wcsstr(lpCmdLine, L"--direct")) {
        return launch_game(g_cur_w, g_cur_h, cur_borderless, cur_fullscreen,
                           cur_hud, cur_kb, cur_portable_cdn, g_cur_dark_mode, srv, cdn) ? 0 : 1;
    }

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&icc);

    HDC screen_dc = GetDC(NULL);
    g_dpi = screen_dc ? GetDeviceCaps(screen_dc, LOGPIXELSX) : 96;
    if (screen_dc) ReleaseDC(NULL, screen_dc);
    if (g_dpi <= 0) g_dpi = 96;

    g_win_w = wf_sc(674, g_dpi);
    g_win_h = wf_sc(440, g_dpi);
    g_sidebar_w = wf_sc(180, g_dpi);
    g_footer_h = wf_sc(60, g_dpi);

    g_br_bg = CreateSolidBrush(WF_CLR_BG);
    g_br_card = CreateSolidBrush(WF_CLR_CARD);
    g_br_footer = CreateSolidBrush(WF_CLR_FOOTER);

    g_app_icon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   wf_sc(30, g_dpi), wf_sc(30, g_dpi), LR_DEFAULTCOLOR);

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = main_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"WFStarpointLauncher";
    RegisterClassExW(&wc);

    WNDCLASSEXW pwc = {0};
    pwc.cbSize = sizeof(pwc);
    pwc.lpfnWndProc = page_wnd_proc;
    pwc.hInstance = hInst;
    pwc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    pwc.hbrBackground = NULL;
    pwc.lpszClassName = L"WFStarpointPage";
    RegisterClassExW(&pwc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT wr = { 0, 0, g_win_w, g_win_h };
    AdjustWindowRect(&wr, style, FALSE);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int ow = wr.right - wr.left, oh = wr.bottom - wr.top;

    g_hMain = CreateWindowExW(
        0, wc.lpszClassName, L"World Flipper \u2014 Starpoint Launcher",
        style, (sw - ow) / 2, (sh - oh) / 2, ow, oh,
        NULL, NULL, hInst, NULL
    );

    g_font = CreateFontW(-wf_sc(13, g_dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_font_bold = CreateFontW(-wf_sc(13, g_dpi), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_font_small = CreateFontW(-wf_sc(12, g_dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_font_small_bold = CreateFontW(-wf_sc(11, g_dpi), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_font_title = CreateFontW(-wf_sc(19, g_dpi), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_font_brand = CreateFontW(-wf_sc(14, g_dpi), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    /* Sidebar navigation */
    int ny = wf_sc(82, g_dpi);
    for (int i = 0; i < NUM_TABS; i++) {
        g_hNav[i] = add_ctrl(g_hMain, g_font, L"BUTTON", g_tab_names[i],
                             BS_OWNERDRAW | WS_TABSTOP, 0,
                             wf_sc(10, g_dpi), ny, g_sidebar_w - wf_sc(20, g_dpi), wf_sc(36, g_dpi),
                             ID_NAV_BASE + i);
        wf_attach_hover(g_hNav[i], WF_BTN_SECONDARY);
        ny += wf_sc(40, g_dpi);
    }

    int px = g_sidebar_w;
    int pw = g_win_w - g_sidebar_w;
    int ph = g_win_h - g_footer_h;
    int pad = wf_sc(24, g_dpi);
    int cw = pw - pad * 2;
    int lx = pad + wf_sc(16, g_dpi);

    /* ---------- Page 0: Play ---------- */
    g_hPages[TAB_PLAY] = create_page(hInst, TAB_PLAY, px, 0, pw, ph);
    int rbx = pad + cw - wf_sc(86, g_dpi);
    HWND hGoDisp = add_ctrl(g_hPages[TAB_PLAY], g_font_small_bold, L"BUTTON", L"Change",
                            BS_OWNERDRAW | WS_TABSTOP, 0,
                            rbx, wf_sc(75, g_dpi), wf_sc(74, g_dpi), wf_sc(23, g_dpi), ID_PLAY_GO_DISPLAY);
    wf_attach_hover(hGoDisp, WF_BTN_LINK);
    HWND hGoMods = add_ctrl(g_hPages[TAB_PLAY], g_font_small_bold, L"BUTTON", L"Manage",
                            BS_OWNERDRAW | WS_TABSTOP, 0,
                            rbx, wf_sc(112, g_dpi), wf_sc(74, g_dpi), wf_sc(23, g_dpi), ID_PLAY_GO_MODS);
    wf_attach_hover(hGoMods, WF_BTN_LINK);
    HWND hGoSrv = add_ctrl(g_hPages[TAB_PLAY], g_font_small_bold, L"BUTTON", L"Configure",
                           BS_OWNERDRAW | WS_TABSTOP, 0,
                           rbx, wf_sc(149, g_dpi), wf_sc(74, g_dpi), wf_sc(23, g_dpi), ID_PLAY_GO_SERVER);
    wf_attach_hover(hGoSrv, WF_BTN_LINK);

    g_hKb = add_ctrl(g_hPages[TAB_PLAY], g_font, L"BUTTON", L"Keyboard controls",
                     BS_AUTOCHECKBOX | WS_TABSTOP, 0,
                     lx, wf_sc(229, g_dpi), wf_sc(166, g_dpi), wf_sc(22, g_dpi), ID_KB_CONTROLS);
    add_ctrl(g_hPages[TAB_PLAY], g_font_small, L"STATIC", L"Toggle live in-game with F1",
             SS_CENTERIMAGE, 0, lx + wf_sc(176, g_dpi), wf_sc(229, g_dpi), wf_sc(220, g_dpi), wf_sc(22, g_dpi), 0);

    g_hHud = add_ctrl(g_hPages[TAB_PLAY], g_font, L"BUTTON", L"Show FPS overlay",
                      BS_AUTOCHECKBOX | WS_TABSTOP, 0,
                      lx, wf_sc(253, g_dpi), wf_sc(166, g_dpi), wf_sc(22, g_dpi), ID_DXVK_HUD);
    add_ctrl(g_hPages[TAB_PLAY], g_font_small, L"STATIC", L"Vulkan / DXVK performance HUD",
             SS_CENTERIMAGE, 0, lx + wf_sc(176, g_dpi), wf_sc(253, g_dpi), wf_sc(220, g_dpi), wf_sc(22, g_dpi), 0);

    g_hDarkMode = add_ctrl(g_hPages[TAB_PLAY], g_font_small_bold, L"BUTTON", g_cur_dark_mode ? L"Dark mode: On" : L"Dark mode: Off",
                           BS_OWNERDRAW | WS_TABSTOP, 0,
                           pad + cw - wf_sc(114, g_dpi), wf_sc(204, g_dpi), wf_sc(102, g_dpi), wf_sc(24, g_dpi), ID_DARK_MODE);
    wf_attach_hover(g_hDarkMode, g_cur_dark_mode ? WF_BTN_SOFT_ACCENT : WF_BTN_SECONDARY);

    /* ---------- Page 1: Display ---------- */
    g_hPages[TAB_DISPLAY] = create_page(hInst, TAB_DISPLAY, px, 0, pw, ph);
    g_hModeWin = add_ctrl(g_hPages[TAB_DISPLAY], g_font, L"BUTTON", L"Windowed",
                          BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 0,
                          lx, wf_sc(102, g_dpi), wf_sc(106, g_dpi), wf_sc(22, g_dpi), ID_MODE_WINDOWED);
    g_hModeBdr = add_ctrl(g_hPages[TAB_DISPLAY], g_font, L"BUTTON", L"Borderless",
                          BS_AUTORADIOBUTTON | WS_TABSTOP, 0,
                          lx + wf_sc(118, g_dpi), wf_sc(102, g_dpi), wf_sc(106, g_dpi), wf_sc(22, g_dpi), ID_MODE_BORDERLESS);
    g_hModeFs  = add_ctrl(g_hPages[TAB_DISPLAY], g_font, L"BUTTON", L"Fullscreen",
                          BS_AUTORADIOBUTTON | WS_TABSTOP, 0,
                          lx + wf_sc(236, g_dpi), wf_sc(102, g_dpi), wf_sc(116, g_dpi), wf_sc(22, g_dpi), ID_MODE_FULLSCREEN);

    int dw_left = cw - wf_sc(170, g_dpi);
    add_ctrl(g_hPages[TAB_DISPLAY], g_font_small, L"STATIC", L"Preset",
             0, 0, lx, wf_sc(202, g_dpi), dw_left, wf_sc(18, g_dpi), 0);
    g_hPreset = add_ctrl(g_hPages[TAB_DISPLAY], g_font, L"COMBOBOX", L"",
                         CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0,
                         lx, wf_sc(220, g_dpi), dw_left, wf_sc(240, g_dpi), ID_PRESET);
    for (int i = 0; i < NUM_PRESETS; i++) {
        SendMessageW(g_hPreset, CB_ADDSTRING, 0, (LPARAM)g_presets[i].label);
    }

    int ew = wf_sc(82, g_dpi);
    int eh = wf_sc(18, g_dpi);
    int inset = wf_sc(8, g_dpi);
    add_ctrl(g_hPages[TAB_DISPLAY], g_font_small, L"STATIC", L"Width",
             0, 0, lx, wf_sc(259, g_dpi), ew, wf_sc(18, g_dpi), 0);
    g_hW = add_ctrl(g_hPages[TAB_DISPLAY], g_font, L"EDIT", L"",
                    ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, 0,
                    lx + inset, wf_sc(283, g_dpi), ew - inset * 2, eh, ID_WIDTH);

    add_ctrl(g_hPages[TAB_DISPLAY], g_font, L"STATIC", L"\u00D7",
             SS_CENTER | SS_CENTERIMAGE, 0,
             lx + ew + wf_sc(4, g_dpi), wf_sc(279, g_dpi), wf_sc(18, g_dpi), wf_sc(26, g_dpi), 0);

    add_ctrl(g_hPages[TAB_DISPLAY], g_font_small, L"STATIC", L"Height",
             0, 0, lx + ew + wf_sc(26, g_dpi), wf_sc(259, g_dpi), ew, wf_sc(18, g_dpi), 0);
    g_hH = add_ctrl(g_hPages[TAB_DISPLAY], g_font, L"EDIT", L"",
                    ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, 0,
                    lx + ew + wf_sc(26, g_dpi) + inset, wf_sc(283, g_dpi), ew - inset * 2, eh, ID_HEIGHT);

    HWND hFit = add_ctrl(g_hPages[TAB_DISPLAY], g_font_small, L"BUTTON", L"Fit Screen",
                         BS_OWNERDRAW | WS_TABSTOP, 0,
                         lx, wf_sc(318, g_dpi), wf_sc(90, g_dpi), wf_sc(28, g_dpi), ID_FIT);
    wf_attach_hover(hFit, WF_BTN_SECONDARY);
    HWND hNative = add_ctrl(g_hPages[TAB_DISPLAY], g_font_small, L"BUTTON", L"Native",
                            BS_OWNERDRAW | WS_TABSTOP, 0,
                            lx + wf_sc(98, g_dpi), wf_sc(318, g_dpi), wf_sc(76, g_dpi), wf_sc(28, g_dpi), ID_NATIVE);
    wf_attach_hover(hNative, WF_BTN_SECONDARY);

    /* ---------- Page 2: Mods ---------- */
    g_hPages[TAB_MODS] = mods_create_panel(
        g_hMain, hInst, px, 0, pw, ph,
        cur_portable_cdn, g_dpi,
        g_font, g_font_bold, g_font_small, g_font_title,
        g_br_bg, g_br_card,
        on_mods_changed, NULL
    );

    /* ---------- Page 3: Server ---------- */
    g_hPages[TAB_SERVER] = create_page(hInst, TAB_SERVER, px, 0, pw, ph);
    int sw_in = cw - wf_sc(32, g_dpi);
    HWND hReset = add_ctrl(g_hPages[TAB_SERVER], g_font_small_bold, L"BUTTON", L"Reset Defaults",
                           BS_OWNERDRAW | WS_TABSTOP, 0,
                           lx + sw_in - wf_sc(102, g_dpi), wf_sc(73, g_dpi), wf_sc(102, g_dpi), wf_sc(20, g_dpi), ID_SERVER_RESET);
    wf_attach_hover(hReset, WF_BTN_LINK);

    add_ctrl(g_hPages[TAB_SERVER], g_font_small, L"STATIC", L"Server URL",
             0, 0, lx, wf_sc(96, g_dpi), sw_in, wf_sc(16, g_dpi), 0);
    g_hServer = add_ctrl(g_hPages[TAB_SERVER], g_font, L"EDIT", L"",
                         ES_AUTOHSCROLL | WS_TABSTOP, 0,
                         lx + inset, wf_sc(117, g_dpi), sw_in - inset * 2, eh, ID_SERVER_URL);

    add_ctrl(g_hPages[TAB_SERVER], g_font_small, L"STATIC", L"CDN URL",
             0, 0, lx, wf_sc(145, g_dpi), sw_in, wf_sc(16, g_dpi), 0);
    g_hCdn = add_ctrl(g_hPages[TAB_SERVER], g_font, L"EDIT", L"",
                      ES_AUTOHSCROLL | WS_TABSTOP, 0,
                      lx + inset, wf_sc(166, g_dpi), sw_in - inset * 2, eh, ID_CDN_URL);

    HWND hRfAcct = add_ctrl(g_hPages[TAB_SERVER], g_font_small_bold, L"BUTTON", L"Account / Save...",
                            BS_OWNERDRAW | WS_TABSTOP, 0,
                            lx + sw_in - wf_sc(126, g_dpi), wf_sc(233, g_dpi), wf_sc(126, g_dpi), wf_sc(30, g_dpi), ID_REFLIPPED_ACCT);
    wf_attach_hover(hRfAcct, WF_BTN_SOFT_ACCENT);

    g_hPortableCdn = add_ctrl(g_hPages[TAB_SERVER], g_font, L"BUTTON",
                              L"Store game data next to WorldFlipper.exe (portable)",
                              BS_AUTOCHECKBOX | WS_TABSTOP, 0,
                              lx, wf_sc(321, g_dpi), sw_in, wf_sc(20, g_dpi), ID_PORTABLE_CDN);
    add_ctrl(g_hPages[TAB_SERVER], g_font_small, L"STATIC",
             L"Uses a folder junction in .\\asset_download instead of %APPDATA%.",
             0, 0, lx + wf_sc(20, g_dpi), wf_sc(344, g_dpi), sw_in - wf_sc(20, g_dpi), wf_sc(18, g_dpi), 0);

    /* ---------- Bottom Action Bar ---------- */
    int fy = g_win_h - g_footer_h;
    g_hFooterInfo = add_ctrl(g_hMain, g_font_small, L"STATIC", L"",
                             SS_CENTERIMAGE | SS_ENDELLIPSIS, 0,
                             g_sidebar_w + wf_sc(24, g_dpi), fy + wf_sc(18, g_dpi),
                             pw - wf_sc(238, g_dpi), wf_sc(24, g_dpi), ID_FOOTER_INFO);

    g_hQuit = add_ctrl(g_hMain, g_font, L"BUTTON", L"Quit",
                       BS_OWNERDRAW | WS_TABSTOP, 0,
                       g_win_w - wf_sc(206, g_dpi), fy + wf_sc(13, g_dpi),
                       wf_sc(70, g_dpi), wf_sc(34, g_dpi), ID_QUIT);
    wf_attach_hover(g_hQuit, WF_BTN_SECONDARY);

    g_hLaunch = add_ctrl(g_hMain, g_font_bold, L"BUTTON", L"Launch Game",
                         BS_OWNERDRAW | BS_DEFPUSHBUTTON | WS_TABSTOP, 0,
                         g_win_w - wf_sc(128, g_dpi), fy + wf_sc(13, g_dpi),
                         wf_sc(104, g_dpi), wf_sc(34, g_dpi), ID_LAUNCH);
    wf_attach_hover(g_hLaunch, WF_BTN_PRIMARY);

    /* Load saved values into controls */
    g_updating = 1;
    set_edit_utf8(g_hServer, srv);
    set_edit_utf8(g_hCdn, cdn);
    g_updating = 0;
    SendMessageW(g_hKb, BM_SETCHECK, cur_kb ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hHud, BM_SETCHECK, cur_hud ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hPortableCdn, BM_SETCHECK, cur_portable_cdn ? BST_CHECKED : BST_UNCHECKED, 0);
    set_current_mode(g_cur_mode);
    set_wh_edits(g_cur_w, g_cur_h);

    switch_tab(TAB_PLAY);

    ShowWindow(g_hMain, nCmdShow);
    UpdateWindow(g_hMain);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            PostQuitMessage(0);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && g_active_tab == TAB_PLAY) {
            HWND fw = GetFocus();
            wchar_t cls[32] = {0};
            if (fw) GetClassNameW(fw, cls, 31);
            if (_wcsicmp(cls, L"Button") != 0 || fw == g_hLaunch) {
                do_launch(g_hMain);
                continue;
            }
        }
        if (!IsDialogMessageW(g_hMain, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (g_app_icon) DestroyIcon(g_app_icon);
    if (g_font) DeleteObject(g_font);
    if (g_font_bold) DeleteObject(g_font_bold);
    if (g_font_small) DeleteObject(g_font_small);
    if (g_font_small_bold) DeleteObject(g_font_small_bold);
    if (g_font_title) DeleteObject(g_font_title);
    if (g_font_brand) DeleteObject(g_font_brand);
    if (g_br_bg) DeleteObject(g_br_bg);
    if (g_br_card) DeleteObject(g_br_card);
    if (g_br_footer) DeleteObject(g_br_footer);
    return 0;
}
