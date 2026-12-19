#ifndef WF_AIR_SDK_DL_H
#define WF_AIR_SDK_DL_H

#include <windows.h>

#define WF_AIR_SDK_VERSION     L"51.0.1.3"
#define WF_AIR_LICENSE_PDF_URL L"https://airsdk.wxlift.com/assets/pdfs/Wipro%20AIR%20SDK%20License%20Agreement.pdf"
#define WF_AIR_DOWNLOAD_PAGE   L"https://airsdk.wxlift.com/download"

typedef void (*airsdk_log_fn)(void *ctx, const wchar_t *line);
typedef void (*airsdk_progress_fn)(void *ctx, int pct_1000, const wchar_t *status);

/*
 * Downloads Adobe AIR SDK 51.0.1.3 (Windows) directly from Wipro's official server
 * (airsdk.wxlift.com) and extracts air-sdk-description.xml, include/FlashRuntimeExtensions.h,
 * and runtimes/air-captive/win64/ into dest_dir using miniz.
 *
 * Caller MUST obtain explicit user acceptance of WF_AIR_LICENSE_PDF_URL first.
 * Returns 1 on success, 0 on failure or cancellation.
 */
int air_sdk_download_and_extract(
    const wchar_t *dest_dir,
    volatile LONG *cancel_flag,
    airsdk_log_fn log_cb,
    airsdk_progress_fn progress_cb,
    void *cb_ctx,
    wchar_t *err_out,
    int err_cap
);

#endif
