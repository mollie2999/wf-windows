#ifndef WF_LAUNCHER_MODS_H
#define WF_LAUNCHER_MODS_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>

void mods_init(const wchar_t *exe_dir);
void mods_get_summary(int portable_cdn, wchar_t *out_btn, size_t btn_cap, wchar_t *out_status, size_t status_cap);
void mods_open_dialog(HWND parent, int portable_cdn);
int  mods_apply_if_needed(int portable_cdn, wchar_t *out_err, size_t err_cap, int *out_deferred);

#endif
