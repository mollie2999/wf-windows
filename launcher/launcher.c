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

#define ID_PRESET       101
#define ID_WIDTH        102
#define ID_HEIGHT       103
#define ID_FIT          104
#define ID_BORDERLESS   105
#define ID_DXVK_HUD     106
#define ID_KB_CONTROLS  107
#define ID_SERVER_URL   108
#define ID_CDN_URL      109
#define ID_LAUNCH       110
#define ID_QUIT         111
#define ID_FULLSCREEN   112
#define ID_PORTABLE_CDN 113
#define ID_MODS         114
#define ID_MODS_STATUS  115

typedef struct {
    const wchar_t *label;
    int w;
    int h;
} preset_t;

static const preset_t g_presets[] = {
    { L"360 x 640  (9:16 Phone - 33%)",              360,  640 },
    { L"432 x 768  (9:16 Phone - 40%)",              432,  768 },
    { L"480 x 854  (9:16 Phone - 44%)",              480,  854 },
    { L"540 x 960  (9:16 Phone - Recommended)",      540,  960 },
    { L"560 x 996  (9:16 Phone - Max 1080p Win)",    560,  996 },
    { L"582 x 1036 (9:16 Phone - Max 1080p Bdrls)",  582, 1036 },
    { L"666 x 1000 (2:3 Tall Tablet - 1080p)",       666, 1000 },
    { L"750 x 1000 (3:4 Tablet - 1080p Windowed)",   750, 1000 },
    { L"776 x 1036 (3:4 Tablet - 1080p Borderless)", 776, 1036 },
    { L"840 x 1000 (5:6 Wide Tablet - 1080p)",       840, 1000 },
    { L"720 x 1280 (9:16 Phone - 1440p+)",           720, 1280 },
    { L"960 x 1280 (3:4 Tablet - 1440p+)",           960, 1280 },
    { L"900 x 1600 (9:16 Phone - 4K)",               900, 1600 },
    { L"1080 x 1920 (9:16 Phone - 4K)",             1080, 1920 },
    { L"1920 x 1080 (16:9 Fullscreen - 1080p)",       1920, 1080 },
    { L"2560 x 1440 (16:9 Fullscreen - 1440p)",       2560, 1440 },
    { L"Custom",                                       0,    0 },
};
#define NUM_PRESETS ((int)(sizeof(g_presets) / sizeof(g_presets[0])))

static char g_exe_dir[MAX_PATH];
static char g_ini_path[MAX_PATH + 32];
static char g_xml_path[MAX_PATH + 64];
static wchar_t g_exe_dir_w[MAX_PATH];

static HWND g_hPreset, g_hW, g_hH, g_hBorderless, g_hFullscreen, g_hHud, g_hKb, g_hPortableCdn, g_hServer, g_hCdn, g_hModsBtn, g_hModsStatus;
static int g_updating = 0;

static void refresh_mods_summary(void) {
    if (!g_hModsBtn || !g_hModsStatus) return;
    int portable_cdn = g_hPortableCdn ? (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED) : 0;
    wchar_t btn[64], st[192];
    mods_get_summary(portable_cdn, btn, 64, st, 192);
    SetWindowTextW(g_hModsBtn, btn);
    SetWindowTextW(g_hModsStatus, st);
}

static void init_paths(void) {
    DWORD n = GetModuleFileNameA(NULL, g_exe_dir, sizeof(g_exe_dir));
    if (n == 0 || n >= sizeof(g_exe_dir)) {
        strcpy(g_exe_dir, ".");
    } else {
        char *slash = strrchr(g_exe_dir, '\\');
        if (slash) *slash = '\0';
    }
    snprintf(g_ini_path, sizeof(g_ini_path), "%s\\starpoint.ini", g_exe_dir);
    snprintf(g_xml_path, sizeof(g_xml_path), "%s\\META-INF\\AIR\\application.xml", g_exe_dir);
    MultiByteToWideChar(CP_ACP, 0, g_exe_dir, -1, g_exe_dir_w, MAX_PATH);
    mods_init(g_exe_dir_w);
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
            /* Update junction in case the folder moved or the USB drive letter changed. */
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

static int launch_game(int w, int h, int borderless, int fullscreen, int dxvk_hud, int kb_controls, int portable_cdn, const char *server_url, const char *cdn_url) {
    char buf[32];
    if (fullscreen) borderless = 1;
    snprintf(buf, sizeof(buf), "%d", w); ini_set("starpoint", "width", buf);
    snprintf(buf, sizeof(buf), "%d", h); ini_set("starpoint", "height", buf);
    ini_set("starpoint", "borderless", borderless ? "1" : "0");
    ini_set("starpoint", "fullscreen", fullscreen ? "1" : "0");
    ini_set("starpoint", "dxvk_hud", dxvk_hud ? "1" : "0");
    ini_set("starpoint", "kb_controls", kb_controls ? "1" : "0");
    ini_set("starpoint", "portable_cdn", portable_cdn ? "1" : "0");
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
    }

    if (dxvk_hud) {
        SetEnvironmentVariableW(L"DXVK_HUD", L"api,fps");
    } else {
        SetEnvironmentVariableW(L"DXVK_HUD", NULL);
    }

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

static void select_matching_preset(int w, int h) {
    int match = NUM_PRESETS - 1;
    for (int i = 0; i < NUM_PRESETS - 1; i++) {
        if (g_presets[i].w == w && g_presets[i].h == h) { match = i; break; }
    }
    SendMessageW(g_hPreset, CB_SETCURSEL, (WPARAM)match, 0);
}

static void set_wh_edits(int w, int h) {
    wchar_t ws[16], hs[16];
    swprintf(ws, 16, L"%d", w);
    swprintf(hs, 16, L"%d", h);
    g_updating = 1;
    SetWindowTextW(g_hW, ws);
    SetWindowTextW(g_hH, hs);
    select_matching_preset(w, h);
    g_updating = 0;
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

static void fit_to_screen(void) {
    RECT wa;
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
        wa.left = 0; wa.top = 0;
        wa.right = GetSystemMetrics(SM_CXSCREEN);
        wa.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    int borderless = (SendMessageW(g_hBorderless, BM_GETCHECK, 0, 0) == BST_CHECKED);
    int pad_h = borderless ? 8 : 44;
    int max_h = (wa.bottom - wa.top) - pad_h;
    if (max_h < 320) max_h = 320;
    int h = (max_h / 2) * 2;
    int w = ((h * 9 / 16) / 2) * 2;
    set_wh_edits(w, h);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == ID_PRESET && code == CBN_SELCHANGE && !g_updating) {
                int sel = (int)SendMessageW(g_hPreset, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < NUM_PRESETS - 1) {
                    int pw = g_presets[sel].w;
                    int ph = g_presets[sel].h;
                    set_wh_edits(pw, ph);
                    if (pw > ph) {
                        SendMessageW(g_hFullscreen, BM_SETCHECK, BST_CHECKED, 0);
                        SendMessageW(g_hBorderless, BM_SETCHECK, BST_CHECKED, 0);
                    } else {
                        SendMessageW(g_hFullscreen, BM_SETCHECK, BST_UNCHECKED, 0);
                    }
                }
            } else if (id == ID_FULLSCREEN) {
                int fs = (SendMessageW(g_hFullscreen, BM_GETCHECK, 0, 0) == BST_CHECKED);
                if (fs) {
                    set_wh_edits(GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
                    SendMessageW(g_hBorderless, BM_SETCHECK, BST_CHECKED, 0);
                }
            } else if ((id == ID_WIDTH || id == ID_HEIGHT) && code == EN_CHANGE && !g_updating) {
                int w = get_edit_int(g_hW, 0);
                int h = get_edit_int(g_hH, 0);
                g_updating = 1;
                select_matching_preset(w, h);
                g_updating = 0;
            } else if (id == ID_PORTABLE_CDN) {
                refresh_mods_summary();
            } else if (id == ID_MODS) {
                int portable_cdn = (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
                mods_open_dialog(hwnd, portable_cdn);
                refresh_mods_summary();
            } else if (id == ID_FIT) {
                SendMessageW(g_hFullscreen, BM_SETCHECK, BST_UNCHECKED, 0);
                fit_to_screen();
            } else if (id == ID_LAUNCH) {
                int w = get_edit_int(g_hW, 540);
                int h = get_edit_int(g_hH, 960);
                if (w < 240 || w > 4096 || h < 320 || h > 4096) {
                    MessageBoxW(hwnd, L"Width must be 240-4096 and height must be 320-4096.", L"Invalid Resolution", MB_ICONWARNING);
                    return 0;
                }
                int borderless = (SendMessageW(g_hBorderless, BM_GETCHECK, 0, 0) == BST_CHECKED);
                int fullscreen = (SendMessageW(g_hFullscreen, BM_GETCHECK, 0, 0) == BST_CHECKED);
                int hud = (SendMessageW(g_hHud, BM_GETCHECK, 0, 0) == BST_CHECKED);
                int kb = (SendMessageW(g_hKb, BM_GETCHECK, 0, 0) == BST_CHECKED);
                int portable_cdn = (SendMessageW(g_hPortableCdn, BM_GETCHECK, 0, 0) == BST_CHECKED);
                char srv[512], cdn[512];
                get_edit_utf8(g_hServer, srv, sizeof(srv));
                get_edit_utf8(g_hCdn, cdn, sizeof(cdn));
                if (launch_game(w, h, borderless, fullscreen, hud, kb, portable_cdn, srv, cdn)) {
                    PostQuitMessage(0);
                }
            } else if (id == ID_QUIT) {
                PostQuitMessage(0);
            }
            return 0;
        }
        case WM_CLOSE:
            PostQuitMessage(0);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND add_ctrl(HWND parent, HFONT font, const wchar_t *cls, const wchar_t *text,
                     DWORD style, DWORD exstyle, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(exstyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (c && font) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev;
    init_paths();

    char wbuf[32], hbuf[32], bbuf[16], fsbuf[16], hudbuf[16], kbbuf[16], pcdnbuf[16], srv[512], cdn[512];
    ini_get("starpoint", "width", "540", wbuf, sizeof(wbuf));
    ini_get("starpoint", "height", "960", hbuf, sizeof(hbuf));
    ini_get("starpoint", "borderless", "0", bbuf, sizeof(bbuf));
    ini_get("starpoint", "fullscreen", "0", fsbuf, sizeof(fsbuf));
    ini_get("starpoint", "dxvk_hud", "0", hudbuf, sizeof(hudbuf));
    ini_get("starpoint", "kb_controls", "1", kbbuf, sizeof(kbbuf));
    ini_get("starpoint", "portable_cdn", "0", pcdnbuf, sizeof(pcdnbuf));
    ini_get("starpoint", "server_url", "http://127.0.0.1:8000", srv, sizeof(srv));
    ini_get("starpoint", "cdn_url", "http://127.0.0.1:8000/patch/Live/2.0.0", cdn, sizeof(cdn));

    int cur_w = atoi(wbuf); if (cur_w < 240 || cur_w > 4096) cur_w = 540;
    int cur_h = atoi(hbuf); if (cur_h < 320 || cur_h > 4096) cur_h = 960;
    int cur_borderless = (strcmp(bbuf, "1") == 0);
    int cur_fullscreen = (strcmp(fsbuf, "1") == 0);
    int cur_hud = (strcmp(hudbuf, "1") == 0);
    int cur_kb = (strcmp(kbbuf, "0") != 0);
    int cur_portable_cdn = (strcmp(pcdnbuf, "1") == 0);

    if (lpCmdLine && wcsstr(lpCmdLine, L"--direct")) {
        return launch_game(cur_w, cur_h, cur_borderless, cur_fullscreen, cur_hud, cur_kb, cur_portable_cdn, srv, cdn) ? 0 : 1;
    }

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"WFStarpointLauncher";
    RegisterClassExW(&wc);

    int win_w = 460, win_h = 532;
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr = { 0, 0, win_w, win_h };
    AdjustWindowRect(&wr, style, FALSE);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int ow = wr.right - wr.left, oh = wr.bottom - wr.top;

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"World Flipper - Starpoint Launcher (Vulkan / DXVK)",
        style, (sw - ow) / 2, (sh - oh) / 2, ow, oh,
        NULL, NULL, hInst, NULL
    );

    HFONT font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT fontBold = CreateFontW(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    int x = 18, cw = win_w - 36, y = 14;
    add_ctrl(hwnd, fontBold, L"STATIC", L"Display & Scaling (Phone / Tablet / Fullscreen)", 0, 0, x, y, cw, 22, 0); y += 26;

    add_ctrl(hwnd, font, L"STATIC", L"Preset:", 0, 0, x, y + 4, 62, 20, 0);
    g_hPreset = add_ctrl(hwnd, font, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, x + 66, y, cw - 66, 220, ID_PRESET);
    for (int i = 0; i < NUM_PRESETS; i++) {
        SendMessageW(g_hPreset, CB_ADDSTRING, 0, (LPARAM)g_presets[i].label);
    }
    y += 32;

    add_ctrl(hwnd, font, L"STATIC", L"Width:", 0, 0, x, y + 4, 52, 20, 0);
    g_hW = add_ctrl(hwnd, font, L"EDIT", L"", ES_NUMBER | WS_TABSTOP, WS_EX_CLIENTEDGE, x + 56, y, 78, 24, ID_WIDTH);
    add_ctrl(hwnd, font, L"STATIC", L"Height:", 0, 0, x + 150, y + 4, 52, 20, 0);
    g_hH = add_ctrl(hwnd, font, L"EDIT", L"", ES_NUMBER | WS_TABSTOP, WS_EX_CLIENTEDGE, x + 206, y, 78, 24, ID_HEIGHT);
    add_ctrl(hwnd, font, L"BUTTON", L"Fit Screen", BS_PUSHBUTTON | WS_TABSTOP, 0, x + 300, y - 1, cw - 300, 26, ID_FIT);
    y += 36;

    g_hBorderless = add_ctrl(hwnd, font, L"BUTTON", L"Borderless window (removes titlebar/borders)", BS_AUTOCHECKBOX | WS_TABSTOP, 0, x, y, cw, 22, ID_BORDERLESS);
    y += 24;
    g_hFullscreen = add_ctrl(hwnd, font, L"BUTTON", L"Borderless fullscreen (native monitor, widescreen)", BS_AUTOCHECKBOX | WS_TABSTOP, 0, x, y, cw, 22, ID_FULLSCREEN);
    y += 24;
    g_hHud = add_ctrl(hwnd, font, L"BUTTON", L"Show DXVK Vulkan FPS overlay (DXVK_HUD)", BS_AUTOCHECKBOX | WS_TABSTOP, 0, x, y, cw, 22, ID_DXVK_HUD);
    y += 24;
    g_hKb = add_ctrl(hwnd, font, L"BUTTON", L"Enable keyboard controls (toggle live with F1)", BS_AUTOCHECKBOX | WS_TABSTOP, 0, x, y, cw, 22, ID_KB_CONTROLS);
    y += 24;
    g_hPortableCdn = add_ctrl(hwnd, font, L"BUTTON", L"Download game data (CDN) next to WorldFlipper.exe", BS_AUTOCHECKBOX | WS_TABSTOP, 0, x, y, cw, 22, ID_PORTABLE_CDN);
    y += 26;

    add_ctrl(hwnd, font, L"STATIC",
             L"Keys:  Space / Z / X / Up / Down = Flip & Dash    Q / Left, E / Right = Side\r\n"
             L"            1 / 2 / 3 = Unit Skills (click + swipe up)       F1 = Toggle Keys",
             0, WS_EX_STATICEDGE, x, y, cw, 44, 0);
    y += 56;

    add_ctrl(hwnd, fontBold, L"STATIC", L"Starpoint Server", 0, 0, x, y, cw, 22, 0); y += 26;
    add_ctrl(hwnd, font, L"STATIC", L"Server URL:", 0, 0, x, y + 4, 82, 20, 0);
    g_hServer = add_ctrl(hwnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + 86, y, cw - 86, 24, ID_SERVER_URL);
    y += 32;
    add_ctrl(hwnd, font, L"STATIC", L"CDN URL:", 0, 0, x, y + 4, 82, 20, 0);
    g_hCdn = add_ctrl(hwnd, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, x + 86, y, cw - 86, 24, ID_CDN_URL);
    y += 38;

    g_hModsBtn = add_ctrl(hwnd, font, L"BUTTON", L"Mods...", BS_PUSHBUTTON | WS_TABSTOP, 0, x, y, 132, 28, ID_MODS);
    g_hModsStatus = add_ctrl(hwnd, font, L"STATIC", L"", SS_CENTERIMAGE, 0, x + 142, y, cw - 142, 28, ID_MODS_STATUS);
    y += 40;

    add_ctrl(hwnd, fontBold, L"BUTTON", L"Launch World Flipper", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, x, y, cw - 110, 36, ID_LAUNCH);
    add_ctrl(hwnd, font, L"BUTTON", L"Quit", BS_PUSHBUTTON | WS_TABSTOP, 0, x + cw - 98, y, 98, 36, ID_QUIT);

    set_wh_edits(cur_w, cur_h);
    SendMessageW(g_hBorderless, BM_SETCHECK, cur_borderless ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hFullscreen, BM_SETCHECK, cur_fullscreen ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hHud, BM_SETCHECK, cur_hud ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hKb, BM_SETCHECK, cur_kb ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hPortableCdn, BM_SETCHECK, cur_portable_cdn ? BST_CHECKED : BST_UNCHECKED, 0);
    set_edit_utf8(g_hServer, srv);
    set_edit_utf8(g_hCdn, cdn);
    refresh_mods_summary();

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            PostQuitMessage(0);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            SendMessageW(hwnd, WM_COMMAND, ID_LAUNCH, 0);
            continue;
        }
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (font) DeleteObject(font);
    if (fontBold) DeleteObject(fontBold);
    return 0;
}
