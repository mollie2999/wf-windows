#ifndef WF_LAUNCHER_DARK_UI_H
#define WF_LAUNCHER_DARK_UI_H

#include <windows.h>

#define DARK_UI_ZIP L"DarkModeUI.zip"

typedef void (*dark_ui_progress_t)(int percent, void *userdata);

void dark_ui_init(const wchar_t *exe_dir);

/* Is the finished game download present? Looks in %APPDATA% and next to the exe. */
int dark_ui_data_ready(int portable_cdn);

/* mods\DarkModeUI.zip is missing, or was generated from another game data version. */
int dark_ui_needs_build(int portable_cdn);

/* Generate mods\DarkModeUI.zip from the installed game files. Safe to call from a worker thread. */
int dark_ui_build(int portable_cdn, dark_ui_progress_t progress, void *userdata, wchar_t *err, size_t err_cap);

#endif
