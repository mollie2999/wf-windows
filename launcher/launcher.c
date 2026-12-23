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

/* Play page */
#define ID_PLAY_GO_DISPLAY 120
#define ID_PLAY_GO_MODS    121
#define ID_PLAY_GO_SERVER  122
#define ID_KB_CONTROLS     123
#define ID_FRENCH          124
#define ID_DARK_MODE       125

/* Display page */
#define ID_MODE_WINDOWED   130
#define ID_MODE_BORDERLESS 131
#define ID_MODE_FULLSCREEN 132
#define ID_PRESET          133
#define ID_PRESET_PREV     138
#define ID_PRESET_NEXT     139
#define ID_PRESET_MENU     1000 /* + preset index */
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
/* Portrait like the game: header, page, launch button, tab bar. Units at 96 dpi. */
#define WIN_W     480
#define WIN_H     700
#define PAGE_H    562
#define FOOTER_Y  614 /* the bar starts NAV_AIR below; hopping icons use the room */
#define NAV_AIR   20
#define QUIT_W    88
static int g_win_w = WIN_W;
static int g_win_h = WIN_H;
static int g_active_tab = TAB_PLAY;
static int g_updating = 0;

static HICON g_app_icon = NULL;

static HFONT g_font = NULL;
static HFONT g_font_bold = NULL;
static HFONT g_font_small = NULL;
static HFONT g_font_small_bold = NULL;
static HFONT g_font_title = NULL;

static HWND g_hMain = NULL;
static HWND g_hNav[NUM_TABS];
static HWND g_hPages[NUM_TABS];
static wchar_t g_header_info[160];
static int g_icon_frame = WF_ICON_LAST; /* of the selected tab */
static DWORD g_icon_start = 0;
static HWND g_hLaunch = NULL;
static HWND g_hQuit = NULL;

/* Controls across pages */
static HWND g_hKb = NULL;
static HWND g_hFrench = NULL;
static HWND g_hDarkMode = NULL;
static wchar_t g_dark_note[64];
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
static int g_cur_french = 0;
static int g_dark_percent = -1;      /* >= 0 while DarkModeUI.zip is being generated */
static int g_launch_after_build = 0;
static int g_dark_failed = 0;
#define WM_DARK_PROGRESS (WM_APP + 60) /* wParam: percent */
#define WM_DARK_DONE     (WM_APP + 61) /* wParam: success */
static int g_mod_enabled_count = 0;

static int S(int v) { return wf_sc(v, g_dpi); }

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

/* Several game windows. AIR allows one running copy per application ID, so every window after the first
 * runs under its own ID. AIR derives the save folder from that ID: each window has its own account, while
 * the game data is linked to window 1's. A window number is claimed when the launcher opens and passes on
 * to the game, which keeps the inherited mutex handles until it exits. */
#define WF_APP_ID      "com.kakaogames.wdfp"
#define WF_MAX_WINDOWS 8
#define WF_WINDOW_WAIT 30000 /* ms */
static int g_window = 0;
static char g_app_id[64] = WF_APP_ID;

static HANDLE named_mutex(const wchar_t *kind, int n, int *existed) {
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    wchar_t name[64];
    swprintf(name, 64, L"Local\\WorldFlipper%ls%d", kind, n);
    HANDLE h = CreateMutexW(&sa, FALSE, name);
    *existed = h && GetLastError() == ERROR_ALREADY_EXISTS;
    return h;
}

static int claim_window(void) {
    for (int n = 1; n <= WF_MAX_WINDOWS; n++) {
        int existed;
        HANDLE h = named_mutex(L"Window", n, &existed);
        if (h && !existed) {
            g_window = n;
            if (n > 1) snprintf(g_app_id, sizeof(g_app_id), WF_APP_ID ".%d", n);
            SetEnvironmentVariableA("WF_DATA_NAME", g_app_id); /* read by reflipped.c and wfkakao.dll */
            return 1;
        }
        if (h) CloseHandle(h);
    }
    MessageBoxW(NULL, L"Too many World Flipper windows are already open.", L"World Flipper Launcher", MB_ICONWARNING);
    return 0;
}

int launcher_game_running(void) {
    for (int n = 1; n <= WF_MAX_WINDOWS; n++) {
        int existed;
        HANDLE h = named_mutex(L"Game", n, &existed);
        if (h) CloseHandle(h);
        if (existed) return 1;
    }
    return 0;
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

static void set_xml_window(char **buf, size_t *len, int window) {
    char title[48] = "World Flipper";
    if (window > 1) snprintf(title, sizeof(title), "World Flipper (%d)", window);
    patch_xml_tag(buf, len, "<id>", "</id>", window > 1 ? g_app_id : WF_APP_ID);
    patch_xml_tag(buf, len, "<title>", "</title>", title);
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
    set_xml_window(&buf, &len, g_window);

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

/* Starting WorldFlipper.exe without the launcher must open window 1. */
static void restore_xml_window(void) {
    FILE *f = fopen(g_xml_path, "rb");
    if (!f) return;
    char *buf = (char *)malloc(262145);
    size_t len = buf ? fread(buf, 1, 262144, f) : 0;
    fclose(f);
    if (len > 0 && len < 262144) {
        buf[len] = '\0';
        set_xml_window(&buf, &len, 1);
        f = fopen(g_xml_path, "wb");
        if (f) {
            fwrite(buf, 1, len, f);
            fclose(f);
        }
    }
    free(buf);
}

static int make_junction(const wchar_t *link_path, const wchar_t *target) {
    wchar_t cmd[MAX_PATH * 3 + 128];
    swprintf(cmd, sizeof(cmd) / sizeof(wchar_t), L"cmd.exe /c \"mklink /J \"%ls\" \"%ls\"\"", link_path, target);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return 0;
    WaitForSingleObject(pi.hProcess, 10000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return exit_code == 0;
}

/* Windows after the first use window 1's downloaded and unpacked game data. */
static int link_shared_data(void) {
    static const wchar_t *const names[] = { L"asset_download", L"asset" };
    wchar_t appdata[MAX_PATH] = {0}, dir[MAX_PATH + 96], link_path[MAX_PATH + 128], target[MAX_PATH + 128];
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata) != S_OK || !appdata[0]) return 0;
    swprintf(dir, sizeof(dir) / sizeof(wchar_t), L"%ls\\%hs", appdata, g_app_id);
    CreateDirectoryW(dir, NULL);
    wcscat(dir, L"\\Local Store");
    CreateDirectoryW(dir, NULL);
    for (int i = 0; i < 2; i++) {
        swprintf(link_path, sizeof(link_path) / sizeof(wchar_t), L"%ls\\%ls", dir, names[i]);
        swprintf(target, sizeof(target) / sizeof(wchar_t), L"%ls\\" WF_APP_ID "\\Local Store\\%ls", appdata, names[i]);
        CreateDirectoryW(target, NULL);
        if (GetFileAttributesW(link_path) == INVALID_FILE_ATTRIBUTES && !make_junction(link_path, target)) return 0;
    }
    return 1;
}

static BOOL CALLBACK find_game_window(HWND hwnd, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != *(DWORD *)lp || !IsWindowVisible(hwnd)) return TRUE;
    *(DWORD *)lp = 0;
    return FALSE;
}

/* The game has read application.xml once its window is up. */
static void wait_for_game_window(const PROCESS_INFORMATION *pi) {
    DWORD start = GetTickCount();
    while (GetTickCount() - start < WF_WINDOW_WAIT && WaitForSingleObject(pi->hProcess, 100) == WAIT_TIMEOUT) {
        DWORD pid = pi->dwProcessId;
        EnumWindows(find_game_window, (LPARAM)&pid);
        if (!pid) return;
    }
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

    if (!make_junction(link_path, target)) {
        MessageBoxW(NULL, L"Could not create NTFS junction for asset_download.\nMake sure your user folder is on NTFS and the target folder is accessible.", L"Portable Game Data", MB_ICONERROR);
        return 0;
    }
    return 1;
}

static void apply_theme(void) {
    wf_set_dark(g_cur_dark_mode);
    if (!g_hMain) return;
    wf_dark_titlebar(g_hMain);
    if (g_hPages[TAB_MODS]) mods_panel_theme(g_hPages[TAB_MODS]);
    RedrawWindow(g_hMain, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

static void update_dark_mode_button(void) {
    if (!g_hDarkMode) return;
    if (g_dark_percent >= 0) swprintf(g_dark_note, 64, L"Building from your game files... %d%%", g_dark_percent);
    else wcscpy(g_dark_note, L"Dark menus in the game and here");
    SendMessageW(g_hDarkMode, BM_SETCHECK, g_cur_dark_mode || g_dark_percent >= 0 ? BST_CHECKED : BST_UNCHECKED, 0);
    InvalidateRect(g_hPages[TAB_PLAY], NULL, FALSE);
}

static void set_dark_mode(int on) {
    g_cur_dark_mode = on;
    ini_set("starpoint", "dark_mode", on ? "1" : "0");
    mods_set_enabled_by_name(DARK_UI_ZIP, on);
    mods_set_french(g_cur_french, on);
    update_dark_mode_button();
    apply_theme();
}

static void set_french(int on) {
    g_cur_french = on;
    ini_set("starpoint", "french", on ? "1" : "0");
    mods_set_french(on, g_cur_dark_mode);
    SendMessageW(g_hFrench, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    if (g_hPages[TAB_MODS]) mods_panel_refresh(g_hPages[TAB_MODS]);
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

static int launch_game(int w, int h, int borderless, int fullscreen, int french, int kb_controls, int portable_cdn, int dark_mode, const char *server_url, const char *cdn_url) {
    char buf[32];
    int running = launcher_game_running();
    if (g_window > 1 && !dark_ui_data_ready(portable_cdn)) {
        MessageBoxW(NULL,
                    L"Extra windows use the game data of the first one, and it is not downloaded yet.\n\n"
                    L"Start the game once and let the in-game download finish, then open this window.",
                    L"World Flipper Launcher", MB_ICONINFORMATION);
        return 0;
    }
    if (fullscreen) borderless = 1;
    snprintf(buf, sizeof(buf), "%d", w); ini_set("starpoint", "width", buf);
    snprintf(buf, sizeof(buf), "%d", h); ini_set("starpoint", "height", buf);
    ini_set("starpoint", "borderless", borderless ? "1" : "0");
    ini_set("starpoint", "fullscreen", fullscreen ? "1" : "0");
    ini_set("starpoint", "french", french ? "1" : "0");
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
    mods_set_french(french, dark_mode);
    if (server_url && server_url[0]) ini_set("starpoint", "server_url", server_url);
    if (cdn_url && cdn_url[0]) ini_set("starpoint", "cdn_url", cdn_url);
    ensure_default_controls_section();

    /* the running game already uses the folder behind this link */
    if (portable_cdn && !running && !setup_portable_cdn()) {
        return 0;
    }
    if (g_window > 1 && !link_shared_data()) {
        MessageBoxW(NULL, L"Could not link the game data for this window.", L"World Flipper Launcher", MB_ICONERROR);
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

    SetEnvironmentVariableW(L"WF_DARK_MODE", dark_mode ? L"1" : L"0");

    wchar_t game_exe[MAX_PATH + 32];
    swprintf(game_exe, sizeof(game_exe) / sizeof(wchar_t), L"%ls\\WorldFlipper.exe", g_exe_dir_w);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    /* application.xml is shared: one window starts at a time */
    HANDLE starting = CreateMutexW(NULL, FALSE, L"Local\\WorldFlipperStarting");
    if (starting) WaitForSingleObject(starting, WF_WINDOW_WAIT + 5000);
    update_application_xml(w, h, borderless, fullscreen);

    int existed;
    HANDLE game = named_mutex(L"Game", g_window, &existed);
    BOOL ok = CreateProcessW(game_exe, NULL, NULL, NULL, TRUE, 0, NULL, g_exe_dir_w, &si, &pi);
    if (ok) {
        if (g_hMain) ShowWindow(g_hMain, SW_HIDE);
        wait_for_game_window(&pi);
    }
    if (g_window > 1) restore_xml_window();
    if (game) CloseHandle(game);
    if (starting) {
        ReleaseMutex(starting);
        CloseHandle(starting);
    }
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

static int find_preset(int w, int h) {
    for (int i = 0; i < NUM_PRESETS - 1; i++) {
        if (g_presets[i].w == w && g_presets[i].h == h) return i;
    }
    return NUM_PRESETS - 1;
}

static void select_matching_preset(int w, int h) {
    if (g_hPreset) SetWindowTextW(g_hPreset, g_presets[find_preset(w, h)].label);
}

static void sync_summaries(void) {
    g_cur_w = get_edit_int(g_hW, g_cur_w);
    g_cur_h = get_edit_int(g_hH, g_cur_h);
    g_cur_mode = get_current_mode();

    int portable_cdn = g_hPortableCdn ? (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED) : 0;
    wchar_t mod_short[48] = {0};
    mods_get_counts(&g_mod_enabled_count, NULL);
    mods_get_summary(portable_cdn, mod_short, 48, NULL, 0);

    swprintf(g_header_info, 160, L"%d \u00D7 %d  \u00B7  %ls  \u00B7  %ls", g_cur_w, g_cur_h, mode_label(g_cur_mode), mod_short);
    if (g_window > 1) {
        wchar_t info[160];
        wcscpy(info, g_header_info);
        swprintf(g_header_info, 160, L"Window %d  \u00B7  %ls", g_window, info);
    }
    if (g_hPages[g_active_tab]) InvalidateRect(g_hPages[g_active_tab], NULL, FALSE);
    if (g_hNav[TAB_MODS]) {
        InvalidateRect(g_hNav[TAB_MODS], NULL, FALSE);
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

static void apply_preset(int i) {
    if (i < 0 || i >= NUM_PRESETS - 1) return;
    if (g_presets[i].w > g_presets[i].h) set_current_mode(2);
    else if (get_current_mode() == 2) set_current_mode(0);
    set_wh_edits(g_presets[i].w, g_presets[i].h);
}

/* Arrows walk through the presets; from a custom size they start at the nearest end. */
static void step_preset(int dir) {
    int n = NUM_PRESETS - 1, i = find_preset(g_cur_w, g_cur_h);
    if (i == n) i = dir > 0 ? -1 : n;
    apply_preset((i + dir + n) % n);
}

static void show_preset_menu(void) {
    HMENU m = CreatePopupMenu();
    RECT rc;
    int cur = find_preset(g_cur_w, g_cur_h);
    for (int i = 0; i < NUM_PRESETS - 1; i++) {
        AppendMenuW(m, MF_STRING | (i == cur ? MF_CHECKED : 0), (UINT_PTR)(ID_PRESET_MENU + i), g_presets[i].label);
    }
    GetWindowRect(g_hPreset, &rc);
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN, rc.left, rc.bottom, 0, g_hMain, NULL);
    DestroyMenu(m);
    if (id) apply_preset(id - ID_PRESET_MENU);
}

static void switch_tab(int tab) {
    if (tab < 0 || tab >= NUM_TABS) return;
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    if (animate && tab != g_active_tab) {
        g_icon_frame = WF_ICON_FIRST;
        g_icon_start = GetTickCount();
        SetTimer(g_hMain, 1, 30, NULL);
    }
    g_active_tab = tab;
    for (int i = 0; i < NUM_TABS; i++) {
        if (g_hPages[i]) ShowWindow(g_hPages[i], (i == tab) ? SW_SHOW : SW_HIDE);
        if (g_hNav[i]) InvalidateRect(g_hNav[i], NULL, FALSE);
    }
    InvalidateRect(g_hMain, NULL, FALSE);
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
    if (launch_game(w, h, borderless, fullscreen, g_cur_french, kb, portable_cdn, g_cur_dark_mode, srv, cdn)) {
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

/* Plain icons for when the game art cannot be read */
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
    wf_buffer_t b;
    RECT rc = dis->rcItem;
    HDC hdc = wf_buffer_begin(&b, dis->hDC, &rc);
    int active = (tab == g_active_tab), w = rc.right;
    int hovered = (GetPropW(dis->hwndItem, L"wf_hov") != NULL);
    int focused = (dis->itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS;
    COLORREF txt = active ? WF_CLR_ON_ACCENT : hovered || focused ? WF_CLR_AMBER : WF_CLR_TEXT;

    /* The bar itself: one panel behind all four tabs */
    wf_fill_rect(hdc, 0, 0, w, rc.bottom, WF_CLR_BG);
    RECT bar = { -tab * w, S(NAV_AIR), (NUM_TABS - tab) * w, rc.bottom + wf_sc(40, g_dpi) };
    if (!wf_sprite_box(hdc, WF_SPR_FOOTER, &bar, WF_CLR_CARD, g_dpi)) wf_fill_round_rect(hdc, &bar, wf_sc(40, g_dpi), WF_CLR_CARD, WF_CLR_BORDER);
    if (active) {
        RECT on = { 0, S(NAV_AIR), w, rc.bottom };
        int spr = tab == NUM_TABS - 1 ? WF_SPR_TAB_RIGHT : WF_SPR_TAB_CENTER;
        if (tab == 0) { /* the sheet's left tab is cut for another bar: round it like the bar */
            RECT wide = { 0, on.top, w * 2, rc.bottom + wf_sc(40, g_dpi) };
            if (!wf_sprite_box(hdc, WF_SPR_FOOTER, &wide, WF_CLR_ACCENT, g_dpi)) wf_fill_round_rect(hdc, &wide, wf_sc(40, g_dpi), WF_CLR_ACCENT, WF_CLR_ACCENT);
        } else if (!wf_sprite_box(hdc, spr, &on, WF_TINT_NONE, g_dpi)) {
            wf_fill_rect(hdc, 0, on.top, w, rc.bottom, WF_CLR_ACCENT);
        }
    } else if (tab > 0 && tab != g_active_tab + 1) {
        wf_fill_rect(hdc, 0, S(NAV_AIR + 10), 1, rc.bottom - S(NAV_AIR + 20), WF_CLR_BORDER);
    }

    int frame = active ? g_icon_frame : WF_ICON_FIRST;
    if (!wf_footer_icon(hdc, tab, frame, w / 2, S(NAV_AIR + 40), g_dpi)) draw_nav_icon(hdc, tab, w / 2, S(NAV_AIR + 26), txt, g_dpi);
    wf_text(hdc, g_font_small, txt, g_tab_names[tab], 0, S(NAV_AIR + 42), w, wf_sc(18, g_dpi), DT_CENTER);

    /* Number of enabled mods */
    if (tab == TAB_MODS && g_mod_enabled_count > 0) {
        wchar_t num[16];
        swprintf(num, 16, L"%d", g_mod_enabled_count);
        int bw = wf_sc(g_mod_enabled_count > 9 ? 24 : 18, g_dpi), bh = wf_sc(18, g_dpi), bx = w / 2 + S(20);
        RECT br = { bx, S(NAV_AIR + 5), bx + bw, S(NAV_AIR + 5) + bh };
        wf_fill_round_rect(hdc, &br, bh, RGB(0xEA, 0x35, 0x4C), RGB(0xEA, 0x35, 0x4C));
        wf_text(hdc, g_font_small_bold, WF_CLR_ON_ACCENT, num, br.left, br.top, bw, bh, DT_CENTER);
    }
    wf_buffer_end(&b);
}

static void draw_quit_item(const DRAWITEMSTRUCT *dis) {
    wf_buffer_t b;
    RECT rc = dis->rcItem;
    HDC hdc = wf_buffer_begin(&b, dis->hDC, &rc);
    int hot = GetPropW(dis->hwndItem, L"wf_hov") != NULL || (dis->itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS;
    COLORREF txt = hot ? WF_CLR_AMBER : WF_CLR_TEXT;
    wf_fill_rect(hdc, 0, 0, rc.right, rc.bottom, WF_CLR_BG);
    RECT box = { -S(1), S(NAV_AIR), rc.right - wf_sc(4, g_dpi), rc.bottom + wf_sc(40, g_dpi) };
    if (!wf_sprite_box(hdc, WF_SPR_FOOTER, &box, WF_CLR_CARD, g_dpi)) wf_fill_round_rect(hdc, &box, wf_sc(40, g_dpi), WF_CLR_CARD, WF_CLR_BORDER);
    int w = box.right, h = wf_sc(20, g_dpi), iw = MulDiv(h, 40, 45);
    if (!wf_sprite_fit(hdc, WF_SPR_CLOSE, (w - iw) / 2, S(NAV_AIR + 16), h, WF_TINT_INK(txt), 0)) {
        wf_text(hdc, g_font_title, txt, L"\u00D7", 0, S(NAV_AIR + 12), w, wf_sc(28, g_dpi), DT_CENTER);
    }
    wf_text(hdc, g_font_small, txt, L"Quit", 0, S(NAV_AIR + 42), w, wf_sc(18, g_dpi), DT_CENTER);
    wf_buffer_end(&b);
}

void launcher_paint_header(HDC hdc, int w) {
    RECT bar = { wf_sc(8, g_dpi), -wf_sc(40, g_dpi), w - wf_sc(8, g_dpi), wf_sc(38, g_dpi) };
    if (!wf_sprite_box(hdc, WF_SPR_HEADER, &bar, WF_CLR_CARD, g_dpi)) wf_fill_round_rect(hdc, &bar, wf_sc(40, g_dpi), WF_CLR_CARD, WF_CLR_BORDER);
    int x = wf_sc(24, g_dpi), isz = wf_sc(22, g_dpi), h = wf_sc(36, g_dpi);
    if (g_app_icon) {
        DrawIconEx(hdc, x, wf_sc(7, g_dpi), g_app_icon, isz, isz, 0, NULL, DI_NORMAL);
        x += isz + wf_sc(8, g_dpi);
    }
    wf_text(hdc, g_font_bold, WF_CLR_TEXT, L"World Flipper", x, 0, wf_sc(120, g_dpi), h, DT_LEFT);
    x += wf_sc(110, g_dpi);
    wf_text(hdc, g_font_small, WF_CLR_MUTED, g_header_info, x, 0, w - wf_sc(26, g_dpi) - x, h, DT_RIGHT | DT_END_ELLIPSIS);
}

/* Shared page layout, in 96 dpi units */
#define PAD      24
#define CARD_W   (WIN_W - PAD * 2)
#define INNER_X  (PAD + 18)
#define INNER_W  (CARD_W - 36)
#define TITLE_Y  50
#define SWITCH_W 69
#define SWITCH_H 30

static void card(HDC hdc, int y, int h, const wchar_t *section) {
    wf_draw_card(hdc, S(PAD), S(y), S(CARD_W), S(h), g_dpi);
    if (section) wf_draw_section(hdc, g_font_small_bold, section, S(INNER_X), S(y + 12), g_dpi);
}

static void text(HDC hdc, HFONT font, COLORREF clr, const wchar_t *t, int x, int y, int w, int h, UINT flags) {
    wf_text(hdc, font, clr, t, S(x), S(y), S(w), S(h), flags | (flags & DT_WORDBREAK ? 0 : DT_END_ELLIPSIS));
}

/* Name and explanation to the left of a switch */
static void option_row(HDC hdc, int y, const wchar_t *name, const wchar_t *note) {
    text(hdc, g_font, WF_CLR_TEXT, name, INNER_X, y, INNER_W - SWITCH_W - 8, 20, DT_LEFT);
    text(hdc, g_font_small, WF_CLR_MUTED, note, INNER_X, y + 19, INNER_W - SWITCH_W - 8, 17, DT_LEFT);
}

static void draw_keycap_row(HDC hdc, int x, int y, const wchar_t *key, const wchar_t *desc) {
    SIZE ks = {0};
    HGDIOBJ of = SelectObject(hdc, g_font_small_bold);
    GetTextExtentPoint32W(hdc, key, (int)wcslen(key), &ks);
    SelectObject(hdc, of);
    int kw = ks.cx + S(14), kh = S(22);
    RECT kr = { S(x), S(y), S(x) + kw, S(y) + kh };
    if (!wf_sprite_box(hdc, WF_SPR_INPUT, &kr, WF_CLR_BUTTON, g_dpi)) wf_fill_round_rect(hdc, &kr, S(5), WF_CLR_BUTTON, WF_CLR_BORDER);
    wf_text(hdc, g_font_small_bold, WF_CLR_TEXT, key, kr.left, kr.top, kw, kh, DT_CENTER);
    wf_text(hdc, g_font_small, WF_CLR_MUTED, desc, kr.right + S(7), kr.top, S(160), kh, DT_LEFT);
}

#define PLAY_SETUP_Y  200
#define PLAY_OPT_Y    322
#define PLAY_KEYS_Y   472
static void paint_play_page(HDC hdc) {
    /* Tavern from the event menu, at a whole multiple of its pixels */
    int k = max((g_dpi + 24) / 48, 1), art_w = 240 * k, art_h = 93 * k;
    while (art_w < g_win_w) { k++; art_w = 240 * k; art_h = 93 * k; }
    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, 0, 0, g_win_w, S(172));
    wf_fill_rect(hdc, 0, 0, g_win_w, S(172), WF_CLR_STRIP);
    wf_sprite_fit(hdc, WF_SPR_HERO, (g_win_w - art_w) / 2, S(172) - art_h, art_h, WF_TINT_NONE, 0);
    RestoreDC(hdc, saved);
    wf_draw_title(hdc, g_font_title, L"Play", 0, S(148), g_win_w, g_dpi);

    int portable_cdn = SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED;
    wchar_t vals[3][256] = {{0}};
    swprintf(vals[0], 256, L"%d \u00D7 %d  \u00B7  %ls", g_cur_w, g_cur_h, mode_label(g_cur_mode));
    mods_get_summary(portable_cdn, NULL, 0, vals[1], 160);
    GetWindowTextW(g_hServer, vals[2], 255);
    if (!vals[2][0]) wcscpy(vals[2], L"http://127.0.0.1:8000");
    card(hdc, PLAY_SETUP_Y, 114, NULL);
    for (int i = 0; i < 3; i++) {
        int y = PLAY_SETUP_Y + i * 38;
        if (i) wf_fill_rect(hdc, S(INNER_X), S(y), S(INNER_W), 1, WF_CLR_BORDER);
        text(hdc, g_font_small, WF_CLR_MUTED, g_tab_names[i + 1], INNER_X, y, 60, 38, DT_LEFT);
        SIZE sz = {0};
        HGDIOBJ of = SelectObject(hdc, g_font);
        GetTextExtentPoint32W(hdc, vals[i], (int)wcslen(vals[i]), &sz);
        SelectObject(hdc, of);
        text(hdc, sz.cx > S(INNER_W - 62 - 78) ? g_font_small : g_font, WF_CLR_TEXT, vals[i], INNER_X + 62, y, INNER_W - 62 - 78, 38, DT_LEFT);
    }

    card(hdc, PLAY_OPT_Y, 140, NULL);
    option_row(hdc, PLAY_OPT_Y + 7, L"Keyboard controls", L"Switch them in-game with F1");
    option_row(hdc, PLAY_OPT_Y + 51, L"French (fran\u00e7ais)", L"Kakao's French menus and story");
    option_row(hdc, PLAY_OPT_Y + 95, L"Dark mode", g_dark_note);
    for (int i = 1; i < 3; i++) wf_fill_rect(hdc, S(INNER_X), S(PLAY_OPT_Y + 4 + i * 44), S(INNER_W), 1, WF_CLR_BORDER);

    card(hdc, PLAY_KEYS_Y, 78, NULL);
    draw_keycap_row(hdc, INNER_X, PLAY_KEYS_Y + 12, L"Space / Z / X", L"Flip & dash");
    draw_keycap_row(hdc, INNER_X + 206, PLAY_KEYS_Y + 12, L"Q / E / Arrows", L"Side flip");
    draw_keycap_row(hdc, INNER_X, PLAY_KEYS_Y + 43, L"1  2  3", L"Skills");
    draw_keycap_row(hdc, INNER_X + 206, PLAY_KEYS_Y + 43, L"F1", L"Keys on / off");
}

#define DISP_MODE_Y  104
#define DISP_RES_Y   238
static void paint_display_page(HWND hwnd, HDC hdc) {
    static const wchar_t *const notes[3] = {
        L"A normal window with a title bar.",
        L"A window without title bar, at the size below.",
        L"Fills your screen with the widescreen layout.",
    };
    wf_draw_title(hdc, g_font_title, L"Display", 0, S(TITLE_Y), g_win_w, g_dpi);
    card(hdc, DISP_MODE_Y, 122, L"Window mode");
    text(hdc, g_font_small, WF_CLR_MUTED, notes[g_cur_mode], INNER_X, DISP_MODE_Y + 92, INNER_W, 18, DT_LEFT);

    card(hdc, DISP_RES_Y, 264, L"Resolution");
    int fy = DISP_RES_Y + 92;
    text(hdc, g_font_small, WF_CLR_MUTED, L"Width", INNER_X, fy, 100, 18, DT_LEFT);
    text(hdc, g_font_small, WF_CLR_MUTED, L"Height", INNER_X + 124, fy, 100, 18, DT_LEFT);
    text(hdc, g_font, WF_CLR_MUTED, L"\u00D7", INNER_X + 100, fy + 20, 24, 30, DT_CENTER);
    wf_draw_input_box(hdc, g_hW, hwnd, g_dpi);
    wf_draw_input_box(hdc, g_hH, hwnd, g_dpi);

    /* Shape of the game window */
    int px = S(INNER_X + INNER_W - 142), py = S(fy + 2), pw = S(142), ph = S(156);
    RECT pbox = { px, py, px + pw, py + ph };
    if (!wf_sprite_box(hdc, WF_SPR_INPUT, &pbox, WF_CLR_BG, g_dpi)) wf_fill_round_rect(hdc, &pbox, S(6), WF_CLR_BG, WF_CLR_BORDER);
    int w_in = g_cur_w > 0 ? g_cur_w : 540, h_in = g_cur_h > 0 ? g_cur_h : 960;
    int max_sw = pw - S(26), max_sh = ph - S(64), sw = max_sw, sh = MulDiv(sw, h_in, w_in);
    if (sh > max_sh) { sh = max_sh; sw = MulDiv(sh, w_in, h_in); }
    sw = max(sw, S(18));
    sh = max(sh, S(18));
    int sx = px + (pw - sw) / 2, sy = py + S(12) + (max_sh - sh) / 2;
    RECT scr = { sx, sy, sx + sw, sy + sh };
    wf_fill_round_rect(hdc, &scr, S(4), WF_CLR_PREVIEW, WF_CLR_GREEN);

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
    wf_text(hdc, g_font_bold, WF_CLR_TEXT, ratio_str, px, py + ph - S(46), pw, S(20), DT_CENTER);
    wf_text(hdc, g_font_small, WF_CLR_MUTED, orient, px, py + ph - S(26), pw, S(18), DT_CENTER);
}

#define SRV_URL_Y   104
#define SRV_ACC_Y   274
#define SRV_DATA_Y  378
static void paint_server_page(HWND hwnd, HDC hdc) {
    wf_draw_title(hdc, g_font_title, L"Server", 0, S(TITLE_Y), g_win_w, g_dpi);
    card(hdc, SRV_URL_Y, 158, L"Addresses");
    text(hdc, g_font_small, WF_CLR_MUTED, L"Server URL", INNER_X, SRV_URL_Y + 38, INNER_W, 18, DT_LEFT);
    text(hdc, g_font_small, WF_CLR_MUTED, L"CDN URL", INNER_X, SRV_URL_Y + 93, INNER_W, 18, DT_LEFT);
    wf_draw_input_box(hdc, g_hServer, hwnd, g_dpi);
    wf_draw_input_box(hdc, g_hCdn, hwnd, g_dpi);

    wchar_t status[160] = {0};
    int signed_in = 0;
    reflipped_get_status_summary(g_ini_path, status, 160, &signed_in);
    card(hdc, SRV_ACC_Y, 92, L"Reflipped account & save");
    text(hdc, g_font_small, signed_in ? WF_CLR_GREEN : WF_CLR_MUTED, status, INNER_X, SRV_ACC_Y + 42, INNER_W - 152, 38, DT_LEFT | DT_WORDBREAK);

    card(hdc, SRV_DATA_Y, 104, L"Game data");
    option_row(hdc, SRV_DATA_Y + 42, L"Portable game data", L"Store the download next to WorldFlipper.exe");
    text(hdc, g_font_small, WF_CLR_MUTED, L"%APPDATA% then links to .\\asset_download", INNER_X, SRV_DATA_Y + 78, INNER_W, 17, DT_LEFT);
}

static LRESULT CALLBACK page_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int page_id = (int)(INT_PTR)GetPropW(hwnd, L"wf_page");
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            wf_buffer_t b;
            RECT rc;
            GetClientRect(hwnd, &rc);
            HDC hdc = wf_buffer_begin(&b, BeginPaint(hwnd, &ps), &rc);
            wf_fill_rect(hdc, 0, 0, rc.right, rc.bottom, WF_CLR_BG);
            wf_draw_ring(hdc, rc.right, S(FOOTER_Y), g_dpi);
            if (page_id == TAB_PLAY) paint_play_page(hdc);
            else if (page_id == TAB_DISPLAY) paint_display_page(hwnd, hdc);
            else if (page_id == TAB_SERVER) paint_server_page(hwnd, hdc);
            launcher_paint_header(hdc, rc.right);
            wf_buffer_end(&b);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, WF_CLR_FIELD);
            SetTextColor(hdc, WF_CLR_TEXT);
            return (LRESULT)wf_dc_brush(hdc, WF_CLR_FIELD);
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
            RemovePropW(hwnd, L"wf_dpi");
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

            FillRect(hdc, &ps.rcPaint, wf_dc_brush(hdc, WF_CLR_BG));
            if (g_active_tab != TAB_MODS) wf_draw_ring(hdc, g_win_w, S(FOOTER_Y), g_dpi);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_TIMER: {
            int frame = WF_ICON_FIRST + (int)((GetTickCount() - g_icon_start) * 60 / 1000);
            if (frame >= WF_ICON_LAST) {
                frame = WF_ICON_LAST;
                KillTimer(hwnd, 1);
            }
            g_icon_frame = frame;
            InvalidateRect(g_hNav[g_active_tab], NULL, FALSE);
            return 0;
        }
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lp;
            if (dis->CtlType == ODT_BUTTON) {
                if (dis->CtlID >= ID_NAV_BASE && dis->CtlID < ID_NAV_BASE + NUM_TABS) {
                    draw_nav_item(dis, (int)(dis->CtlID - ID_NAV_BASE));
                    return TRUE;
                }
                if (dis->CtlID == ID_QUIT) draw_quit_item(dis);
                else wf_draw_button(dis, g_dpi, WF_CLR_BG);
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
            } else if (id == ID_PRESET) {
                show_preset_menu();
            } else if (id == ID_PRESET_PREV || id == ID_PRESET_NEXT) {
                step_preset(id == ID_PRESET_NEXT ? 1 : -1);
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
            } else if (id == ID_FRENCH) {
                if (g_dark_percent >= 0) { /* the build rewrites the mod list when it ends */
                    SendMessageW(g_hFrench, BM_SETCHECK, g_cur_french ? BST_CHECKED : BST_UNCHECKED, 0);
                    return 0;
                }
                if (!g_cur_french && !mods_french_installed()) {
                    SendMessageW(g_hFrench, BM_SETCHECK, BST_UNCHECKED, 0);
                    MessageBoxW(hwnd,
                                L"The French pack is not installed.\n\n"
                                L"Run Setup from the latest release again: it adds mods\\FrenchPack.zip.",
                                L"French", MB_ICONINFORMATION);
                } else {
                    set_french(!g_cur_french);
                    sync_summaries();
                }
            } else if (id == ID_DARK_MODE) {
                int portable = (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
                update_dark_mode_button(); /* the switch flips itself; show the real state */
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

static HWND add_button(HWND parent, HFONT font, const wchar_t *label, int x, int y, int w, int h, int id, int look) {
    HWND b = add_ctrl(parent, font, L"BUTTON", label, BS_OWNERDRAW | WS_TABSTOP, 0, x, y, w, h, id);
    wf_attach_hover(b, look);
    return b;
}

static HWND add_switch(HWND page, const wchar_t *label, int y, int id) {
    return add_ctrl(page, g_font, WF_TOGGLE_CLASS, label, WS_TABSTOP, 0, S(INNER_X + INNER_W - SWITCH_W), S(y), S(SWITCH_W), S(SWITCH_H), id);
}

static HWND create_page(HINSTANCE hInst, int tab, int x, int y, int w, int h) {
    HWND p = CreateWindowExW(
        0, L"WFStarpointPage", L"",
        WS_CHILD | WS_CLIPCHILDREN,
        x, y, w, h, g_hMain, NULL, hInst, NULL
    );
    SetPropW(p, L"wf_page", (HANDLE)(INT_PTR)tab);
    SetPropW(p, L"wf_dpi", (HANDLE)(INT_PTR)g_dpi);
    return p;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev;
    init_paths();

    /* Setup runs this once after copying the files, so the first start is quick. */
    if (lpCmdLine && wcsstr(lpCmdLine, L"--prepare-ui")) return wf_skin_prepare(g_exe_dir_w) ? 0 : 1;
    if (!claim_window()) return 1;

    char wbuf[32], hbuf[32], bbuf[16], fsbuf[16], frbuf[16], kbbuf[16], pcdnbuf[16], dmbuf[16], srv[512], cdn[512];
    ini_get("starpoint", "width", "540", wbuf, sizeof(wbuf));
    ini_get("starpoint", "height", "960", hbuf, sizeof(hbuf));
    ini_get("starpoint", "borderless", "0", bbuf, sizeof(bbuf));
    ini_get("starpoint", "fullscreen", "0", fsbuf, sizeof(fsbuf));
    ini_get("starpoint", "french", "0", frbuf, sizeof(frbuf));
    ini_get("starpoint", "kb_controls", "1", kbbuf, sizeof(kbbuf));
    ini_get("starpoint", "portable_cdn", "0", pcdnbuf, sizeof(pcdnbuf));
    ini_get("starpoint", "dark_mode", "0", dmbuf, sizeof(dmbuf));
    ini_get("starpoint", "server_url", DEF_SERVER_URL, srv, sizeof(srv));
    ini_get("starpoint", "cdn_url", DEF_CDN_URL, cdn, sizeof(cdn));

    g_cur_w = atoi(wbuf); if (g_cur_w < 240 || g_cur_w > 4096) g_cur_w = 540;
    g_cur_h = atoi(hbuf); if (g_cur_h < 320 || g_cur_h > 4096) g_cur_h = 960;
    int cur_borderless = (strcmp(bbuf, "1") == 0);
    int cur_fullscreen = (strcmp(fsbuf, "1") == 0);
    g_cur_french = (strcmp(frbuf, "1") == 0) && mods_french_installed();
    int cur_kb = (strcmp(kbbuf, "0") != 0);
    int cur_portable_cdn = (strcmp(pcdnbuf, "1") == 0);
    g_cur_dark_mode = (strcmp(dmbuf, "1") == 0);
    g_cur_mode = cur_fullscreen ? 2 : (cur_borderless ? 1 : 0);

    if (lpCmdLine && wcsstr(lpCmdLine, L"--direct")) {
        return launch_game(g_cur_w, g_cur_h, cur_borderless, cur_fullscreen,
                           g_cur_french, cur_kb, cur_portable_cdn, g_cur_dark_mode, srv, cdn) ? 0 : 1;
    }

    /* a pack Setup just added would otherwise be on by default, like any new mod */
    mods_set_french(g_cur_french, g_cur_dark_mode);

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&icc);

    HDC screen_dc = GetDC(NULL);
    g_dpi = screen_dc ? GetDeviceCaps(screen_dc, LOGPIXELSX) : 96;
    if (screen_dc) ReleaseDC(NULL, screen_dc);
    if (g_dpi <= 0) g_dpi = 96;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT wr = { 0, 0, 0, 0 }, wa = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    AdjustWindowRect(&wr, style, FALSE);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int room = (wa.bottom - wa.top) - (wr.bottom - wr.top);
    if (room > 0 && wf_sc(WIN_H, g_dpi) > room) g_dpi = room * 96 / WIN_H; /* small screens */
    g_win_w = S(WIN_W);
    g_win_h = S(WIN_H);

    wf_skin_load(hInst, g_exe_dir_w);
    wf_set_dark(g_cur_dark_mode);

    g_app_icon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   S(22), S(22), LR_DEFAULTCOLOR);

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

    wr = (RECT){ 0, 0, g_win_w, g_win_h };
    AdjustWindowRect(&wr, style, FALSE);
    int ow = wr.right - wr.left, oh = wr.bottom - wr.top;

    g_hMain = CreateWindowExW(
        0, wc.lpszClassName, L"World Flipper \u2014 Starpoint Launcher",
        style, (wa.left + wa.right - ow) / 2, (wa.top + wa.bottom - oh) / 2, ow, oh,
        NULL, NULL, hInst, NULL
    );
    wf_dark_titlebar(g_hMain);

    g_font = wf_font(13, 0, g_dpi);
    g_font_bold = wf_font(13, 1, g_dpi);
    g_font_small = wf_font(11, 0, g_dpi);
    g_font_small_bold = wf_font(11, 1, g_dpi);
    g_font_title = wf_font(18, 1, g_dpi);

#define BTN(parent, font, label, x, y, w, h, id, look) \
    add_button(parent, font, label, S(x), S(y), S(w), S(h), id, look)

    /* ---------- Play ---------- */
    HWND page = g_hPages[TAB_PLAY] = create_page(hInst, TAB_PLAY, 0, 0, g_win_w, S(PAGE_H));
    static const wchar_t *const go[3] = { L"Change", L"Manage", L"Configure" };
    for (int i = 0; i < 3; i++) {
        BTN(page, g_font_small_bold, go[i], INNER_X + INNER_W - 74, PLAY_SETUP_Y + 7 + i * 38, 74, 24, ID_PLAY_GO_DISPLAY + i, WF_BTN_LINK);
    }
    g_hKb = add_switch(page, L"Keyboard controls", PLAY_OPT_Y + 11, ID_KB_CONTROLS);
    g_hFrench = add_switch(page, L"French", PLAY_OPT_Y + 55, ID_FRENCH);
    g_hDarkMode = add_switch(page, L"Dark mode", PLAY_OPT_Y + 99, ID_DARK_MODE);

    /* ---------- Display ---------- */
    page = g_hPages[TAB_DISPLAY] = create_page(hInst, TAB_DISPLAY, 0, 0, g_win_w, S(PAGE_H));
    static const wchar_t *const modes[3] = { L"Windowed", L"Borderless", L"Fullscreen" };
    HWND *mode_wnd[3] = { &g_hModeWin, &g_hModeBdr, &g_hModeFs };
    for (int i = 0; i < 3; i++) {
        *mode_wnd[i] = add_ctrl(page, g_font, WF_TOGGLE_CLASS, modes[i], WF_TOGGLE_SEGMENT | WS_TABSTOP, 0,
                                S(INNER_X - 3 + i * 135), S(DISP_MODE_Y + 44), S(132), S(42), ID_MODE_WINDOWED + i);
    }
    BTN(page, g_font, L"<", INNER_X - 6, DISP_RES_Y + 44, 36, 40, ID_PRESET_PREV, WF_BTN_ARROW_LEFT);
    g_hPreset = BTN(page, g_font, L"", INNER_X + 30, DISP_RES_Y + 43, INNER_W - 60, 42, ID_PRESET, WF_BTN_SECONDARY);
    BTN(page, g_font, L">", INNER_X + INNER_W - 30, DISP_RES_Y + 44, 36, 40, ID_PRESET_NEXT, WF_BTN_ARROW_RIGHT);
    for (int i = 0; i < 2; i++) {
        HWND e = add_ctrl(page, g_font, L"EDIT", L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, 0,
                          S(INNER_X + 8 + i * 124), S(DISP_RES_Y + 117), S(84), S(20), i ? ID_HEIGHT : ID_WIDTH);
        if (i) g_hH = e; else g_hW = e;
    }
    BTN(page, g_font, L"Fit to screen", INNER_X - 3, DISP_RES_Y + 158, 230, 42, ID_FIT, WF_BTN_SECONDARY);
    BTN(page, g_font, L"Native fullscreen", INNER_X - 3, DISP_RES_Y + 206, 230, 42, ID_NATIVE, WF_BTN_SECONDARY);

    /* ---------- Mods ---------- */
    g_hPages[TAB_MODS] = mods_create_panel(
        g_hMain, hInst, 0, 0, g_win_w, S(PAGE_H),
        cur_portable_cdn, g_dpi,
        g_font, g_font_bold, g_font_small, g_font_title,
        on_mods_changed, NULL
    );

    /* ---------- Server ---------- */
    page = g_hPages[TAB_SERVER] = create_page(hInst, TAB_SERVER, 0, 0, g_win_w, S(PAGE_H));
    BTN(page, g_font_small_bold, L"Reset defaults", INNER_X + INNER_W - 104, SRV_URL_Y + 11, 104, 24, ID_SERVER_RESET, WF_BTN_LINK);
    g_hServer = add_ctrl(page, g_font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 0,
                         S(INNER_X + 8), S(SRV_URL_Y + 62), S(INNER_W - 16), S(20), ID_SERVER_URL);
    g_hCdn = add_ctrl(page, g_font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 0,
                      S(INNER_X + 8), S(SRV_URL_Y + 117), S(INNER_W - 16), S(20), ID_CDN_URL);
    BTN(page, g_font, L"Account / Save", INNER_X + INNER_W - 142, SRV_ACC_Y + 40, 145, 42, ID_REFLIPPED_ACCT, WF_BTN_SOFT_ACCENT);
    g_hPortableCdn = add_switch(page, L"Portable game data", SRV_DATA_Y + 42, ID_PORTABLE_CDN);

    /* ---------- Launch button and tab bar ---------- */
    g_hLaunch = BTN(g_hMain, g_font_title, L"Launch Game", PAD - 3, PAGE_H, CARD_W + 6, 52, ID_LAUNCH, WF_BTN_PRIMARY);
    g_hQuit = BTN(g_hMain, g_font, L"Quit", 0, FOOTER_Y, QUIT_W, WIN_H - FOOTER_Y, ID_QUIT, WF_BTN_SECONDARY);
    int nav_w = (g_win_w - S(QUIT_W)) / NUM_TABS;
    for (int i = 0; i < NUM_TABS; i++) {
        g_hNav[i] = add_button(g_hMain, g_font, g_tab_names[i], g_win_w - nav_w * (NUM_TABS - i), S(FOOTER_Y), nav_w,
                               g_win_h - S(FOOTER_Y), ID_NAV_BASE + i, WF_BTN_SECONDARY);
    }

    /* Load saved values into controls */
    g_updating = 1;
    set_edit_utf8(g_hServer, srv);
    set_edit_utf8(g_hCdn, cdn);
    g_updating = 0;
    SendMessageW(g_hKb, BM_SETCHECK, cur_kb ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hFrench, BM_SETCHECK, g_cur_french ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hPortableCdn, BM_SETCHECK, cur_portable_cdn ? BST_CHECKED : BST_UNCHECKED, 0);
    update_dark_mode_button();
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
    wf_skin_free();
    return 0;
}
