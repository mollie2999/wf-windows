#ifndef WF_LAUNCHER_REFLIPPED_H
#define WF_LAUNCHER_REFLIPPED_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>

#define WF_MEGAFLIPPED_URL "http://wafuri.duckdns.org:8000"
#define WF_MEGAFLIPPED_CDN "http://wafuri.duckdns.org:8000/patch/Live/2.0.0"

/* Opens the modal Reflipped / Megaflipped account & save dialog.
 * - `server_url_utf8`: current Server URL from the launcher (falls back to Megaflipped if empty).
 * - `ini_path`: path to starpoint.ini (stores [reflipped] account metadata & backup guest key).
 * - Returns non-zero if the caller should refresh the Server tab (e.g. server URL switched or sign-in changed).
 */
int reflipped_show_dialog(
    HWND parent,
    const char *server_url_utf8,
    const char *ini_path,
    int dpi,
    HFONT font,
    HFONT font_bold,
    HFONT font_small,
    HFONT font_title,
    HBRUSH br_bg,
    HBRUSH br_card,
    char *out_new_server_utf8,
    size_t out_new_server_cap,
    char *out_new_cdn_utf8,
    size_t out_new_cdn_cap
);

/* Formats a short status line describing the currently synced Reflipped account (if any). */
void reflipped_get_status_summary(const char *ini_path, wchar_t *out, size_t cap, int *out_signed_in);

#endif
