#ifndef WF_LAUNCHER_MODS_H
#define WF_LAUNCHER_MODS_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>

/* Is any game window open? (launcher.c) */
int launcher_game_running(void);

typedef void (*mods_change_cb_t)(void *userdata);

void mods_init(const wchar_t *exe_dir);
void mods_get_counts(int *out_enabled, int *out_total);
void mods_get_summary(int portable_cdn, wchar_t *out_short, size_t short_cap, wchar_t *out_status, size_t status_cap);
int  mods_needs_apply(int portable_cdn);
int  mods_apply_if_needed(int portable_cdn, wchar_t *out_err, size_t err_cap, int *out_deferred);
/* Version of the finished game download in `download_dir`; empty when there is none. */
void mods_read_base_version(const wchar_t *download_dir, wchar_t *out, size_t cap);
/* After a game data update: undo applied mods, except in files the update replaced. */
void mods_undo_outdated(int portable_cdn);
/* Where the originals of the files mods replaced are kept. */
void mods_backup_files_dir(int portable_cdn, wchar_t *out, size_t cap);
int  mods_set_enabled_by_name(const wchar_t *zip_name, int enabled);
/* The French pack that Setup copies into mods\. The second zip holds the few French pictures that
 * live on dark mode's own sheet: only used with dark mode, and it must be applied after it. */
#define FRENCH_ZIP      L"FrenchPack.zip"
#define FRENCH_DARK_ZIP L"FrenchPack-Dark.zip"
int  mods_french_installed(void);
void mods_set_french(int french, int dark);

HWND mods_create_panel(HWND parent, HINSTANCE hInst, int x, int y, int w, int h,
                       int portable_cdn, int dpi,
                       HFONT font, HFONT fontBold, HFONT fontSmall, HFONT fontTitle,
                       mods_change_cb_t on_change, void *userdata);
void mods_panel_set_portable(HWND panel, int portable_cdn);
void mods_panel_refresh(HWND panel);
void mods_panel_theme(HWND panel); /* re-read the colours after wf_set_dark() */

#endif
