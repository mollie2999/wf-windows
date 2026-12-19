#ifndef WF_GDRIVE_DL_H
#define WF_GDRIVE_DL_H

#include <windows.h>

typedef void (*gdrive_log_fn)(void *ctx, const wchar_t *line);
typedef void (*gdrive_progress_fn)(void *ctx, int pct_1000, const wchar_t *status);

/*
 * Downloads the World Flipper EN Android CDN archives from a public Google Drive folder
 * into <dest_dir>\en\<subfolder>\<filename> (resumable: skips existing non-empty files
 * matching Content-Length).
 *
 * Returns 1 on success, 0 on error or cancellation.
 */
int gdrive_download_cdn(
    const wchar_t *drive_url,
    const wchar_t *dest_dir,
    volatile LONG *cancel_flag,
    gdrive_log_fn log_cb,
    gdrive_progress_fn progress_cb,
    void *cb_ctx,
    wchar_t *err_out,
    int err_cap
);

#endif
