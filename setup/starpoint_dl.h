#ifndef WF_STARPOINT_DL_H
#define WF_STARPOINT_DL_H

#include <windows.h>

#define WF_STARPOINT_ZIP_URL L"https://github.com/mollie2999/starpoint/archive/refs/heads/main.zip"
#define WF_STARPOINT_REPO_URL L"https://github.com/mollie2999/starpoint"

typedef void (*sp_log_fn)(void *ctx, const wchar_t *line);
typedef void (*sp_progress_fn)(void *ctx, int pct_1000, const wchar_t *status);

/* Returns 1 if dir looks like an extracted Starpoint server repo. */
int starpoint_is_present(const wchar_t *dir);

/*
 * Downloads mollie2999/starpoint (main branch zip) from GitHub via WinHTTP
 * and extracts it into dest_dir (stripping the top-level archive folder).
 * Returns 1 on success, 0 on error or cancellation.
 */
int starpoint_download_and_extract(
    const wchar_t *dest_dir,
    volatile LONG *cancel_flag,
    sp_log_fn log_cb,
    sp_progress_fn progress_cb,
    void *cb_ctx,
    wchar_t *err_out,
    int err_cap
);

#endif
