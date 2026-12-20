#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winhttp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "fre_helpers.h"
#include "miniz.h"

#define TAG "AssetDL"
#define DL_CHUNK_SIZE 65536
#define PROGRESS_MIN_DELTA 0.01
#define PROGRESS_MIN_INTERVAL_MS 250
#define DEFAULT_IDLE_TIMEOUT_MS 60000

typedef struct {
    char *location;
    int64_t size;
} archive_item_t;

typedef struct {
    archive_item_t *items;
    uint32_t count;
    char *download_dir;
    char *partial_platform_file;
    DWORD idle_timeout_ms;
    DWORD total_timeout_ms;
    uint32_t generation;
} download_job_t;

typedef struct {
    HANDLE handle;
    mz_uint64 file_size;
} win32_zip_read_ctx_t;

typedef struct {
    HANDLE handle;
    int cancelled;
    int write_failed;
    DWORD last_error;
} win32_zip_write_ctx_t;

static CRITICAL_SECTION g_lock;
static volatile LONG g_lock_ready = 0;
static FREContext g_ctx = NULL;
static HANDLE g_thread = NULL;
static int g_running = 0;
static volatile LONG g_cancel = 0;
static double g_progress = 0.0;
static DWORD g_idle_timeout_ms = DEFAULT_IDLE_TIMEOUT_MS;
static DWORD g_total_timeout_ms = 0;
static uint32_t g_generation = 0;

static void ensure_lock_init(void) {
    if (InterlockedCompareExchange(&g_lock_ready, 1, 0) == 0) {
        InitializeCriticalSection(&g_lock);
        InterlockedExchange(&g_lock_ready, 2);
    } else {
        while (InterlockedCompareExchange(&g_lock_ready, 2, 2) != 2) {
            Sleep(0);
        }
    }
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    (void)hinst;
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        ensure_lock_init();
    }
    return TRUE;
}

static void dispatch_event_locked(uint32_t gen, const char *code, const char *level) {
    if (!g_ctx || gen != g_generation) {
        return;
    }
    FREDispatchStatusEventAsync(
        g_ctx,
        (const uint8_t *)(code ? code : ""),
        (const uint8_t *)(level ? level : "")
    );
}

static void dispatch_event_any(const char *code, const char *level) {
    EnterCriticalSection(&g_lock);
    if (g_ctx) {
        FREDispatchStatusEventAsync(
            g_ctx,
            (const uint8_t *)(code ? code : ""),
            (const uint8_t *)(level ? level : "")
        );
    }
    LeaveCriticalSection(&g_lock);
}

static wchar_t *utf8_to_wide(const char *s) {
    if (!s) return NULL;
    int need = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (need <= 0) return NULL;
    wchar_t *ws = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (!ws) return NULL;
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, ws, need) <= 0) {
        free(ws);
        return NULL;
    }
    return ws;
}

static void wide_to_utf8(const wchar_t *ws, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!ws || ws[0] == L'\0') return;
    int n = WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, (int)cap, NULL, NULL);
    if (n <= 0) {
        out[0] = '\0';
    }
}

static void normalize_dir_slashes(char *p) {
    if (!p) return;
    for (char *c = p; *c; c++) {
        if (*c == '/') *c = '\\';
    }
    size_t len = strlen(p);
    while (len > 0 && p[len - 1] == '\\') {
        if (len == 3 && p[1] == ':') break;
        if (len == 1) break;
        p[--len] = '\0';
    }
}

static int ensure_dir_recursive_w(const wchar_t *dir) {
    if (!dir || dir[0] == L'\0') return 0;
    size_t len = wcslen(dir);
    wchar_t *buf = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
    if (!buf) return 0;
    memcpy(buf, dir, (len + 1) * sizeof(wchar_t));

    size_t start = 0;
    if (len >= 2 && buf[1] == L':') {
        start = (len >= 3 && buf[2] == L'\\') ? 3 : 2;
    } else if (len >= 2 && buf[0] == L'\\' && buf[1] == L'\\') {
        start = 2;
        while (start < len && buf[start] != L'\\') start++;
        if (start < len) start++;
        while (start < len && buf[start] != L'\\') start++;
        if (start < len) start++;
    } else if (buf[0] == L'\\') {
        start = 1;
    }

    for (size_t i = start; i <= len; i++) {
        if (buf[i] == L'\\' || buf[i] == L'\0') {
            wchar_t saved = buf[i];
            if (i > start) {
                buf[i] = L'\0';
                if (!CreateDirectoryW(buf, NULL)) {
                    DWORD err = GetLastError();
                    if (err != ERROR_ALREADY_EXISTS) {
                        DWORD attrs = GetFileAttributesW(buf);
                        if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                            free(buf);
                            return 0;
                        }
                    }
                }
            }
            buf[i] = saved;
        }
    }

    DWORD attrs = GetFileAttributesW(buf);
    free(buf);
    return (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
}

static int is_safe_zip_rel_path(const char *raw_name, char *out, size_t cap) {
    if (!raw_name || !out || cap < 2) return 0;
    size_t out_len = 0;
    const char *p = raw_name;

    if (*p == '/' || *p == '\\') return 0;

    while (*p) {
        while (*p == '/' || *p == '\\') p++;
        if (*p == '\0') break;

        const char *seg_start = p;
        while (*p && *p != '/' && *p != '\\') {
            unsigned char ch = (unsigned char)*p;
            if (ch < 0x20 || ch == ':') return 0;
            p++;
        }
        size_t seg_len = (size_t)(p - seg_start);
        if (seg_len == 0) continue;
        if (seg_len == 1 && seg_start[0] == '.') continue;
        if (seg_len == 2 && seg_start[0] == '.' && seg_start[1] == '.') return 0;

        if (out_len > 0) {
            if (out_len + 1 >= cap) return 0;
            out[out_len++] = '\\';
        }
        if (out_len + seg_len >= cap) return 0;
        memcpy(out + out_len, seg_start, seg_len);
        out_len += seg_len;
    }

    out[out_len] = '\0';
    return out_len > 0 ? 1 : 0;
}

static int fre_get_number_i64(FREObject obj, int64_t *out) {
    if (!obj || !out) return 0;
    double d = 0.0;
    if (FREGetObjectAsDouble(obj, &d) == FRE_OK) {
        *out = (int64_t)d;
        return 1;
    }
    int32_t i = 0;
    if (FREGetObjectAsInt32(obj, &i) == FRE_OK) {
        *out = (int64_t)i;
        return 1;
    }
    uint32_t u = 0;
    if (FREGetObjectAsUint32(obj, &u) == FRE_OK) {
        *out = (int64_t)u;
        return 1;
    }
    return 0;
}

static void free_job(download_job_t *job) {
    if (!job) return;
    if (job->items) {
        for (uint32_t i = 0; i < job->count; i++) {
            free(job->items[i].location);
        }
        free(job->items);
    }
    free(job->download_dir);
    free(job->partial_platform_file);
    free(job);
}

static void maybe_update_progress(uint32_t gen, double ratio, double *last_reported, ULONGLONG *last_tick, int force) {
    if (ratio < 0.0) ratio = 0.0;
    if (ratio > 1.0) ratio = 1.0;

    ULONGLONG now = GetTickCount64();
    EnterCriticalSection(&g_lock);
    if (gen == g_generation && ratio > g_progress) {
        g_progress = ratio;
    }
    double cur = g_progress;
    int should_dispatch = 0;
    if (force || (cur - *last_reported) >= PROGRESS_MIN_DELTA || (now - *last_tick) >= PROGRESS_MIN_INTERVAL_MS) {
        *last_reported = cur;
        *last_tick = now;
        should_dispatch = 1;
    }
    if (should_dispatch) {
        dispatch_event_locked(gen, "progress", "");
    }
    LeaveCriticalSection(&g_lock);
}

static size_t win32_zip_read(void *opaque, mz_uint64 file_ofs, void *buf, size_t n) {
    win32_zip_read_ctx_t *ctx = (win32_zip_read_ctx_t *)opaque;
    if (!ctx || ctx->handle == INVALID_HANDLE_VALUE || !buf) return 0;
    if (file_ofs >= ctx->file_size) return 0;

    mz_uint64 avail = ctx->file_size - file_ofs;
    if ((mz_uint64)n > avail) {
        n = (size_t)avail;
    }

    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)file_ofs;
    if (!SetFilePointerEx(ctx->handle, li, NULL, FILE_BEGIN)) {
        return 0;
    }

    size_t total = 0;
    uint8_t *dst = (uint8_t *)buf;
    while (total < n) {
        size_t rem = n - total;
        DWORD chunk = rem > 0x40000000u ? 0x40000000u : (DWORD)rem;
        DWORD got = 0;
        if (!ReadFile(ctx->handle, dst + total, chunk, &got, NULL) || got == 0) {
            break;
        }
        total += got;
    }
    return total;
}

static size_t win32_zip_write(void *opaque, mz_uint64 file_ofs, const void *buf, size_t n) {
    (void)file_ofs;
    win32_zip_write_ctx_t *ctx = (win32_zip_write_ctx_t *)opaque;
    if (!ctx || ctx->handle == INVALID_HANDLE_VALUE) return 0;
    if (InterlockedCompareExchange(&g_cancel, 0, 0) != 0) {
        ctx->cancelled = 1;
        return 0;
    }

    size_t total = 0;
    const uint8_t *src = (const uint8_t *)buf;
    while (total < n) {
        size_t rem = n - total;
        DWORD chunk = rem > 0x40000000u ? 0x40000000u : (DWORD)rem;
        DWORD put = 0;
        if (!WriteFile(ctx->handle, src + total, chunk, &put, NULL) || put != chunk) {
            ctx->write_failed = 1;
            ctx->last_error = GetLastError();
            return 0;
        }
        total += put;
    }
    return total;
}

static int download_archive_to_file(
    HINTERNET hSession,
    const download_job_t *job,
    uint32_t idx,
    const wchar_t *tmp_wpath,
    double base_progress,
    double weight,
    double *last_reported,
    ULONGLONG *last_tick,
    char *last_modified_out,
    size_t last_modified_cap,
    const char **err_code_out,
    char *err_msg_out,
    size_t err_msg_cap
) {
    const char *url = job->items[idx].location;
    int64_t declared_size = job->items[idx].size;
    int ok = 0;
    wchar_t *wurl = NULL;
    wchar_t *host = NULL;
    wchar_t *url_path = NULL;
    wchar_t *extra = NULL;
    wchar_t *full_path = NULL;
    HINTERNET hConnect = NULL;
    HINTERNET hReq = NULL;
    HANDLE hFile = INVALID_HANDLE_VALUE;
    uint8_t *buf = NULL;

    wurl = utf8_to_wide(url);
    if (!wurl) {
        *err_code_out = "error";
        snprintf(err_msg_out, err_msg_cap, "Invalid UTF-8 URL at index %u", idx);
        goto done;
    }

    size_t wlen = wcslen(wurl);
    host = (wchar_t *)calloc(wlen + 1, sizeof(wchar_t));
    url_path = (wchar_t *)calloc(wlen + 1, sizeof(wchar_t));
    extra = (wchar_t *)calloc(wlen + 1, sizeof(wchar_t));
    full_path = (wchar_t *)calloc(wlen * 2 + 4, sizeof(wchar_t));
    if (!host || !url_path || !extra || !full_path) {
        *err_code_out = "error";
        snprintf(err_msg_out, err_msg_cap, "Out of memory parsing URL");
        goto done;
    }

    URL_COMPONENTSW uc;
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = (DWORD)(wlen + 1);
    uc.lpszUrlPath = url_path;
    uc.dwUrlPathLength = (DWORD)(wlen + 1);
    uc.lpszExtraInfo = extra;
    uc.dwExtraInfoLength = (DWORD)(wlen + 1);

    if (!WinHttpCrackUrl(wurl, (DWORD)wlen, 0, &uc)) {
        DWORD e = GetLastError();
        *err_code_out = "error";
        snprintf(err_msg_out, err_msg_cap, "WinHttpCrackUrl failed (%lu) for %s", (unsigned long)e, url);
        goto done;
    }

    if (uc.nScheme != INTERNET_SCHEME_HTTP && uc.nScheme != INTERNET_SCHEME_HTTPS) {
        *err_code_out = "error";
        snprintf(err_msg_out, err_msg_cap, "Unsupported URL scheme for %s", url);
        goto done;
    }

    if (url_path[0] == L'\0') {
        wcscpy(full_path, L"/");
    } else {
        wcscpy(full_path, url_path);
    }
    if (extra[0] != L'\0') {
        wcscat(full_path, extra);
    }

    hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) {
        DWORD e = GetLastError();
        *err_code_out = (e == ERROR_WINHTTP_TIMEOUT) ? "timeout" : "error";
        snprintf(err_msg_out, err_msg_cap, "WinHttpConnect failed (%lu) for %s", (unsigned long)e, url);
        goto done;
    }

    DWORD req_flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    hReq = WinHttpOpenRequest(
        hConnect,
        L"GET",
        full_path,
        NULL,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        req_flags
    );
    if (!hReq) {
        DWORD e = GetLastError();
        *err_code_out = "error";
        snprintf(err_msg_out, err_msg_cap, "WinHttpOpenRequest failed (%lu) for %s", (unsigned long)e, url);
        goto done;
    }

    if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        DWORD e = GetLastError();
        *err_code_out = (e == ERROR_WINHTTP_TIMEOUT) ? "timeout" : "error";
        snprintf(err_msg_out, err_msg_cap, "WinHttpSendRequest failed (%lu) for %s", (unsigned long)e, url);
        goto done;
    }

    if (!WinHttpReceiveResponse(hReq, NULL)) {
        DWORD e = GetLastError();
        *err_code_out = (e == ERROR_WINHTTP_TIMEOUT) ? "timeout" : "error";
        snprintf(err_msg_out, err_msg_cap, "WinHttpReceiveResponse failed (%lu) for %s", (unsigned long)e, url);
        goto done;
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    if (!WinHttpQueryHeaders(
            hReq,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &status_code,
            &status_size,
            WINHTTP_NO_HEADER_INDEX)) {
        DWORD e = GetLastError();
        *err_code_out = "error";
        snprintf(err_msg_out, err_msg_cap, "WinHttpQueryHeaders status failed (%lu) for %s", (unsigned long)e, url);
        goto done;
    }

    if (status_code < 200 || status_code >= 300) {
        *err_code_out = "error";
        snprintf(err_msg_out, err_msg_cap, "HTTP %lu for %s", (unsigned long)status_code, url);
        goto done;
    }

    uint64_t expected_bytes = (declared_size > 0) ? (uint64_t)declared_size : 0;
    wchar_t cl_buf[64];
    DWORD cl_size = sizeof(cl_buf);
    if (WinHttpQueryHeaders(
            hReq,
            WINHTTP_QUERY_CONTENT_LENGTH,
            WINHTTP_HEADER_NAME_BY_INDEX,
            cl_buf,
            &cl_size,
            WINHTTP_NO_HEADER_INDEX)) {
        uint64_t cl_val = (uint64_t)_wcstoui64(cl_buf, NULL, 10);
        if (cl_val > 0) {
            expected_bytes = cl_val;
        }
    }

    wchar_t lm_buf[128];
    DWORD lm_size = sizeof(lm_buf);
    if (WinHttpQueryHeaders(
            hReq,
            WINHTTP_QUERY_LAST_MODIFIED,
            WINHTTP_HEADER_NAME_BY_INDEX,
            lm_buf,
            &lm_size,
            WINHTTP_NO_HEADER_INDEX)) {
        char lm_utf8[128];
        wide_to_utf8(lm_buf, lm_utf8, sizeof(lm_utf8));
        if (lm_utf8[0] != '\0') {
            snprintf(last_modified_out, last_modified_cap, "%s", lm_utf8);
        }
    }

    hFile = CreateFileW(tmp_wpath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        *err_code_out = "ioError";
        snprintf(err_msg_out, err_msg_cap, "CreateFileW temp zip failed (%lu)", (unsigned long)e);
        goto done;
    }

    buf = (uint8_t *)malloc(DL_CHUNK_SIZE);
    if (!buf) {
        *err_code_out = "error";
        snprintf(err_msg_out, err_msg_cap, "Out of memory allocating read buffer");
        goto done;
    }

    uint64_t received = 0;
    ULONGLONG archive_start_ms = GetTickCount64();
    for (;;) {
        if (InterlockedCompareExchange(&g_cancel, 0, 0) != 0) {
            *err_code_out = "cancel";
            err_msg_out[0] = '\0';
            goto done;
        }
        if (job->total_timeout_ms > 0 && (GetTickCount64() - archive_start_ms) >= (ULONGLONG)job->total_timeout_ms) {
            *err_code_out = "timeout";
            snprintf(err_msg_out, err_msg_cap, "Archive %u/%u exceeded total timeout (%lu ms)",
                     idx + 1, job->count, (unsigned long)job->total_timeout_ms);
            goto done;
        }

        DWORD nread = 0;
        if (!WinHttpReadData(hReq, buf, DL_CHUNK_SIZE, &nread)) {
            DWORD e = GetLastError();
            *err_code_out = (e == ERROR_WINHTTP_TIMEOUT) ? "timeout" : "error";
            snprintf(err_msg_out, err_msg_cap, "WinHttpReadData failed (%lu) for %s", (unsigned long)e, url);
            goto done;
        }
        if (nread == 0) {
            break;
        }

        DWORD nwritten = 0;
        if (!WriteFile(hFile, buf, nread, &nwritten, NULL) || nwritten != nread) {
            DWORD e = GetLastError();
            *err_code_out = "ioError";
            snprintf(err_msg_out, err_msg_cap, "WriteFile temp zip failed (%lu)", (unsigned long)e);
            goto done;
        }

        received += nread;
        if (expected_bytes > 0) {
            double frac = (double)received / (double)expected_bytes;
            if (frac > 1.0) frac = 1.0;
            maybe_update_progress(job->generation, base_progress + weight * 0.90 * frac, last_reported, last_tick, 0);
        }
    }

    CloseHandle(hFile);
    hFile = INVALID_HANDLE_VALUE;
    wf_log(TAG, "Downloaded archive %u/%u (%llu bytes) from %s",
           idx + 1, job->count, (unsigned long long)received, url);
    maybe_update_progress(job->generation, base_progress + weight * 0.90, last_reported, last_tick, 0);
    ok = 1;

done:
    if (buf) free(buf);
    if (hFile != INVALID_HANDLE_VALUE) {
        CloseHandle(hFile);
        if (!ok) DeleteFileW(tmp_wpath);
    }
    if (hReq) WinHttpCloseHandle(hReq);
    if (hConnect) WinHttpCloseHandle(hConnect);
    free(full_path);
    free(extra);
    free(url_path);
    free(host);
    free(wurl);
    return ok;
}

static int extract_zip_to_dir(
    const download_job_t *job,
    uint32_t idx,
    const wchar_t *tmp_wpath,
    double base_progress,
    double weight,
    double *last_reported,
    ULONGLONG *last_tick,
    const char **err_code_out,
    char *err_msg_out,
    size_t err_msg_cap
) {
    int ok = 0;
    int zip_inited = 0;
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));

    HANDLE hZip = CreateFileW(tmp_wpath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hZip == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        *err_code_out = "ioError";
        snprintf(err_msg_out, err_msg_cap, "CreateFileW open temp zip failed (%lu)", (unsigned long)e);
        return 0;
    }

    LARGE_INTEGER fsize;
    if (!GetFileSizeEx(hZip, &fsize) || fsize.QuadPart <= 0) {
        DWORD e = GetLastError();
        CloseHandle(hZip);
        *err_code_out = "ioError";
        snprintf(err_msg_out, err_msg_cap, "Temp zip empty or unreadable (%lu)", (unsigned long)e);
        return 0;
    }

    win32_zip_read_ctx_t rctx;
    rctx.handle = hZip;
    rctx.file_size = (mz_uint64)fsize.QuadPart;

    zip.m_pRead = win32_zip_read;
    zip.m_pIO_opaque = &rctx;

    if (!mz_zip_reader_init(&zip, rctx.file_size, 0)) {
        mz_zip_error ze = mz_zip_get_last_error(&zip);
        CloseHandle(hZip);
        *err_code_out = "ioError";
        snprintf(err_msg_out, err_msg_cap, "mz_zip_reader_init failed: %s", mz_zip_get_error_string(ze));
        return 0;
    }
    zip_inited = 1;

    mz_uint num_files = mz_zip_reader_get_num_files(&zip);
    wf_log(TAG, "Extracting archive %u/%u (%u entries) into %s",
           idx + 1, job->count, (unsigned)num_files, job->download_dir);

    for (mz_uint i = 0; i < num_files; i++) {
        if (InterlockedCompareExchange(&g_cancel, 0, 0) != 0) {
            *err_code_out = "cancel";
            err_msg_out[0] = '\0';
            goto done;
        }

        if (mz_zip_reader_is_file_a_directory(&zip, i)) {
            continue;
        }

        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) {
            mz_zip_error ze = mz_zip_get_last_error(&zip);
            *err_code_out = "ioError";
            snprintf(err_msg_out, err_msg_cap, "mz_zip_reader_file_stat(%u) failed: %s",
                     (unsigned)i, mz_zip_get_error_string(ze));
            goto done;
        }

        size_t name_len = strlen(st.m_filename);
        if (name_len == 0 || st.m_filename[name_len - 1] == '/' || st.m_filename[name_len - 1] == '\\') {
            continue;
        }

        char rel_norm[1024];
        if (!is_safe_zip_rel_path(st.m_filename, rel_norm, sizeof(rel_norm))) {
            *err_code_out = "ioError";
            snprintf(err_msg_out, err_msg_cap, "Rejected unsafe zip entry path: %s", st.m_filename);
            goto done;
        }

        size_t full_len = strlen(job->download_dir) + 1 + strlen(rel_norm) + 1;
        char *dest_utf8 = (char *)malloc(full_len);
        if (!dest_utf8) {
            *err_code_out = "ioError";
            snprintf(err_msg_out, err_msg_cap, "Out of memory building destination path");
            goto done;
        }
        snprintf(dest_utf8, full_len, "%s\\%s", job->download_dir, rel_norm);

        wchar_t *dest_w = utf8_to_wide(dest_utf8);
        free(dest_utf8);
        if (!dest_w) {
            *err_code_out = "ioError";
            snprintf(err_msg_out, err_msg_cap, "Invalid UTF-8 destination path for %s", st.m_filename);
            goto done;
        }

        wchar_t *last_sep = wcsrchr(dest_w, L'\\');
        if (last_sep) {
            *last_sep = L'\0';
            int dir_ok = ensure_dir_recursive_w(dest_w);
            *last_sep = L'\\';
            if (!dir_ok) {
                DWORD e = GetLastError();
                free(dest_w);
                *err_code_out = "ioError";
                snprintf(err_msg_out, err_msg_cap, "Failed creating parent dir (%lu) for %s",
                         (unsigned long)e, st.m_filename);
                goto done;
            }
        }

        HANDLE hOut = CreateFileW(dest_w, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hOut == INVALID_HANDLE_VALUE) {
            DWORD e = GetLastError();
            free(dest_w);
            *err_code_out = "ioError";
            snprintf(err_msg_out, err_msg_cap, "CreateFileW output failed (%lu) for %s",
                     (unsigned long)e, st.m_filename);
            goto done;
        }

        win32_zip_write_ctx_t wctx;
        memset(&wctx, 0, sizeof(wctx));
        wctx.handle = hOut;

        mz_bool ext_ok = mz_zip_reader_extract_to_callback(&zip, i, win32_zip_write, &wctx, 0);
        CloseHandle(hOut);

        if (!ext_ok) {
            DeleteFileW(dest_w);
            free(dest_w);
            if (wctx.cancelled) {
                *err_code_out = "cancel";
                err_msg_out[0] = '\0';
            } else if (wctx.write_failed) {
                *err_code_out = "ioError";
                snprintf(err_msg_out, err_msg_cap, "Write failed (%lu) extracting %s",
                         (unsigned long)wctx.last_error, st.m_filename);
            } else {
                mz_zip_error ze = mz_zip_get_last_error(&zip);
                *err_code_out = "ioError";
                snprintf(err_msg_out, err_msg_cap, "Failed extracting %s: %s",
                         st.m_filename, mz_zip_get_error_string(ze));
            }
            goto done;
        }

        free(dest_w);
        if (num_files > 0) {
            double ext_frac = (double)(i + 1) / (double)num_files;
            maybe_update_progress(job->generation, base_progress + weight * (0.90 + 0.10 * ext_frac), last_reported, last_tick, 0);
        }
    }

    ok = 1;

done:
    if (zip_inited) mz_zip_reader_end(&zip);
    CloseHandle(hZip);
    return ok;
}

static int is_dotted_version(const char *s) {
    if (!s || !*s) return 0;
    int has_dot = 0;
    for (const char *p = s; *p; p++) {
        if (*p == '.') {
            has_dot = 1;
        } else if (*p < '0' || *p > '9') {
            return 0;
        }
    }
    return has_dot;
}

static int compare_dotted_versions(const char *a, const char *b) {
    const char *pa = a;
    const char *pb = b;
    while (*pa || *pb) {
        unsigned long va = 0, vb = 0;
        while (*pa >= '0' && *pa <= '9') { va = va * 10 + (unsigned long)(*pa - '0'); pa++; }
        while (*pb >= '0' && *pb <= '9') { vb = vb * 10 + (unsigned long)(*pb - '0'); pb++; }
        if (va != vb) return va < vb ? -1 : 1;
        if (*pa == '.') pa++;
        if (*pb == '.') pb++;
    }
    return 0;
}

static int derive_entities_csv_url(const download_job_t *job, char *out, size_t cap) {
    if (!job || !out || cap < 32) return 0;
    char best_prefix[768];
    char best_ver[64];
    best_prefix[0] = '\0';
    best_ver[0] = '\0';

    for (uint32_t i = 0; i < job->count; i++) {
        const char *url = job->items[i].location;
        if (!url) continue;
        const char *arch = strstr(url, "/archive-");
        if (!arch) continue;
        const char *sasset = strstr(arch, "/s_asset-");
        int is_short = (sasset != NULL) || (strstr(arch, "-short/") != NULL);
        if (!is_short) continue;
        const char *name_start = sasset ? (sasset + 9) : strstr(arch, "/asset-");
        if (!name_start) continue;
        if (!sasset) name_start += 7;

        /* Base: <ver>-<idx>-<hash>.zip ; Diff: <fromVer>-<toVer>-<idx>-<hash>.zip */
        const char *d1 = strchr(name_start, '-');
        if (!d1 || d1 == name_start) continue;
        char v1[64];
        size_t l1 = (size_t)(d1 - name_start);
        if (l1 >= sizeof(v1)) continue;
        memcpy(v1, name_start, l1);
        v1[l1] = '\0';

        const char *candidate = v1;
        char v2[64];
        const char *d2 = strchr(d1 + 1, '-');
        if (d2 && d2 > d1 + 1) {
            size_t l2 = (size_t)(d2 - (d1 + 1));
            if (l2 < sizeof(v2)) {
                memcpy(v2, d1 + 1, l2);
                v2[l2] = '\0';
                if (is_dotted_version(v2)) candidate = v2;
            }
        }
        if (!is_dotted_version(candidate)) continue;

        size_t prefix_len = (size_t)(arch - url);
        if (prefix_len >= sizeof(best_prefix)) continue;
        if (best_ver[0] == '\0' || compare_dotted_versions(candidate, best_ver) > 0) {
            memcpy(best_prefix, url, prefix_len);
            best_prefix[prefix_len] = '\0';
            strncpy(best_ver, candidate, sizeof(best_ver) - 1);
            best_ver[sizeof(best_ver) - 1] = '\0';
        }
    }

    if (best_ver[0] == '\0') return 0;
    int n = snprintf(out, cap, "%s/entities/%s-android_medium.csv", best_prefix, best_ver);
    return (n > 0 && (size_t)n < cap) ? 1 : 0;
}

static int make_hash_rel_path(const char *rel_bs, char *out, size_t cap) {
    /* Input:  production\upload\00\<sha1>
     * Output: production\upload\hash\00\<sha1>.hash
     * Matches FileReader.hx regex ^(.*)/([^/]+/[^/]+)$ -> $1/hash/$2.hash */
    if (!rel_bs || !out || cap < 16) return 0;
    const char *s1 = strrchr(rel_bs, '\\');
    if (!s1 || s1 == rel_bs) return 0;
    const char *s2 = s1 - 1;
    while (s2 > rel_bs && *s2 != '\\') s2--;
    if (*s2 != '\\' || s2 == rel_bs) return 0;
    size_t parent_len = (size_t)(s2 - rel_bs);
    const char *tail = s2 + 1;
    int n = snprintf(out, cap, "%.*s\\hash\\%s.hash", (int)parent_len, rel_bs, tail);
    return (n > 0 && (size_t)n < cap) ? 1 : 0;
}

static void generate_hash_stubs_for_short(HINTERNET hSession, const download_job_t *job) {
    char streaming_val[16];
    wf_read_ini("streaming", "1", streaming_val, sizeof(streaming_val));
    if (strcmp(streaming_val, "0") == 0) {
        wf_log(TAG, "Streaming hash stub generation disabled (streaming=0)");
        return;
    }

    char csv_url[1024];
    if (!derive_entities_csv_url(job, csv_url, sizeof(csv_url))) {
        return;
    }

    ULONGLONG t0 = GetTickCount64();
    char csv_tmp_utf8[1024];
    snprintf(csv_tmp_utf8, sizeof(csv_tmp_utf8), "%s\\__wf_entities_%lu.csv",
             job->download_dir, (unsigned long)GetCurrentProcessId());
    wchar_t *csv_tmp_w = utf8_to_wide(csv_tmp_utf8);
    if (!csv_tmp_w) {
        wf_log(TAG, "Failed encoding temp CSV path");
        return;
    }

    download_job_t csv_job;
    archive_item_t csv_item;
    memset(&csv_job, 0, sizeof(csv_job));
    memset(&csv_item, 0, sizeof(csv_item));
    csv_item.location = csv_url;
    csv_job.items = &csv_item;
    csv_job.count = 1;
    csv_job.download_dir = job->download_dir;
    csv_job.idle_timeout_ms = job->idle_timeout_ms;
    csv_job.total_timeout_ms = job->total_timeout_ms;
    csv_job.generation = job->generation;

    const char *csv_err_code = "error";
    char csv_err_msg[256];
    char csv_lm[128];
    double dummy_last = 1.0;
    ULONGLONG dummy_tick = 0;
    csv_err_msg[0] = '\0';
    csv_lm[0] = '\0';

    wf_log(TAG, "Downloading entities CSV for on-demand streaming: %s", csv_url);
    if (!download_archive_to_file(
            hSession, &csv_job, 0, csv_tmp_w,
            0.99, 0.0, &dummy_last, &dummy_tick,
            csv_lm, sizeof(csv_lm),
            &csv_err_code, csv_err_msg, sizeof(csv_err_msg))) {
        wf_log(TAG, "Warning: failed downloading entities CSV (%s): %s", csv_err_code, csv_err_msg);
        DeleteFileW(csv_tmp_w);
        free(csv_tmp_w);
        return;
    }

    FILE *fp = _wfopen(csv_tmp_w, L"rb");
    if (!fp) {
        wf_log(TAG, "Warning: failed opening downloaded entities CSV");
        DeleteFileW(csv_tmp_w);
        free(csv_tmp_w);
        return;
    }

    char line[1024];
    char last_dir[1024];
    last_dir[0] = '\0';
    uint32_t created = 0;
    uint32_t present = 0;
    uint32_t failed = 0;

    while (fgets(line, sizeof(line), fp)) {
        if (InterlockedCompareExchange(&g_cancel, 0, 0) != 0) break;

        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) {
            line[--len] = '\0';
        }
        if (len == 0) continue;

        /* Format: <rel_path>,<version>,<size>,<url_safe_sha256_hash>,<group> */
        char *c1 = strchr(line, ',');
        if (!c1) continue;
        *c1 = '\0';
        char *c2 = strchr(c1 + 1, ',');
        if (!c2) continue;
        char *c3 = strchr(c2 + 1, ',');
        if (!c3) continue;
        char *hash = c3 + 1;
        char *c4 = strchr(hash, ',');
        if (c4) *c4 = '\0';
        if (hash[0] == '\0') continue;

        char rel_bs[512];
        if (!is_safe_zip_rel_path(line, rel_bs, sizeof(rel_bs))) continue;

        char target_utf8[1024];
        snprintf(target_utf8, sizeof(target_utf8), "%s\\%s", job->download_dir, rel_bs);
        wchar_t *target_w = utf8_to_wide(target_utf8);
        if (!target_w) continue;
        DWORD attrs = GetFileAttributesW(target_w);
        free(target_w);
        if (attrs != INVALID_FILE_ATTRIBUTES) {
            present++;
            continue;
        }

        char hash_rel[640];
        if (!make_hash_rel_path(rel_bs, hash_rel, sizeof(hash_rel))) {
            failed++;
            continue;
        }

        char hash_utf8[1024];
        snprintf(hash_utf8, sizeof(hash_utf8), "%s\\%s", job->download_dir, hash_rel);

        char dir_utf8[1024];
        strncpy(dir_utf8, hash_utf8, sizeof(dir_utf8) - 1);
        dir_utf8[sizeof(dir_utf8) - 1] = '\0';
        char *sep = strrchr(dir_utf8, '\\');
        if (sep) {
            *sep = '\0';
            if (strcmp(dir_utf8, last_dir) != 0) {
                wchar_t *hdir_w = utf8_to_wide(dir_utf8);
                if (!hdir_w || !ensure_dir_recursive_w(hdir_w)) {
                    free(hdir_w);
                    failed++;
                    continue;
                }
                free(hdir_w);
                strncpy(last_dir, dir_utf8, sizeof(last_dir) - 1);
                last_dir[sizeof(last_dir) - 1] = '\0';
            }
        }

        wchar_t *hash_w = utf8_to_wide(hash_utf8);
        if (!hash_w) {
            failed++;
            continue;
        }
        HANDLE hStub = CreateFileW(hash_w, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        free(hash_w);
        if (hStub == INVALID_HANDLE_VALUE) {
            failed++;
            continue;
        }
        DWORD hlen = (DWORD)strlen(hash);
        DWORD hw = 0;
        if (!WriteFile(hStub, hash, hlen, &hw, NULL) || hw != hlen) {
            failed++;
        } else {
            created++;
        }
        CloseHandle(hStub);
    }

    fclose(fp);
    DeleteFileW(csv_tmp_w);
    free(csv_tmp_w);
    wf_log(TAG, "On-demand hash stubs ready: created=%u present=%u failed=%u (%llu ms)",
           created, present, failed, (unsigned long long)(GetTickCount64() - t0));
}

static DWORD WINAPI download_worker(LPVOID param) {
    download_job_t *job = (download_job_t *)param;
    const char *err_code = "error";
    char err_msg[512];
    char last_modified[128];
    err_msg[0] = '\0';
    last_modified[0] = '\0';
    int succeeded = 0;
    HINTERNET hSession = NULL;
    double last_reported = -1.0;
    ULONGLONG last_tick = 0;

    wchar_t *dir_w = utf8_to_wide(job->download_dir);
    if (!dir_w || !ensure_dir_recursive_w(dir_w)) {
        err_code = "ioError";
        snprintf(err_msg, sizeof(err_msg), "Failed to create downloadDir: %s", job->download_dir);
        free(dir_w);
        goto finish;
    }
    free(dir_w);

    hSession = WinHttpOpen(
        L"WorldFlipper-AIR/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );
    if (!hSession) {
        hSession = WinHttpOpen(
            L"WorldFlipper-AIR/1.0",
            WINHTTP_ACCESS_TYPE_NO_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0
        );
    }
    if (!hSession) {
        DWORD e = GetLastError();
        err_code = "error";
        snprintf(err_msg, sizeof(err_msg), "WinHttpOpen failed (%lu)", (unsigned long)e);
        goto finish;
    }

    DWORD idle_ms = job->idle_timeout_ms > 0 ? job->idle_timeout_ms : DEFAULT_IDLE_TIMEOUT_MS;
    DWORD resolve_ms = idle_ms < 15000 ? idle_ms : 15000;
    WinHttpSetTimeouts(hSession, (int)resolve_ms, (int)idle_ms, (int)idle_ms, (int)idle_ms);

    int64_t total_declared = 0;
    int all_sizes_known = (job->count > 0);
    for (uint32_t i = 0; i < job->count; i++) {
        if (job->items[i].size > 0) {
            total_declared += job->items[i].size;
        } else {
            all_sizes_known = 0;
        }
    }

    double base_progress = 0.0;
    for (uint32_t i = 0; i < job->count; i++) {
        double weight = (all_sizes_known && total_declared > 0)
            ? ((double)job->items[i].size / (double)total_declared)
            : (1.0 / (double)job->count);

        char tmp_utf8[1024];
        snprintf(tmp_utf8, sizeof(tmp_utf8), "%s\\__wf_dl_%u_%lu_%llu.zip",
                 job->download_dir, i, (unsigned long)GetCurrentProcessId(),
                 (unsigned long long)GetTickCount64());
        wchar_t *tmp_w = utf8_to_wide(tmp_utf8);
        if (!tmp_w) {
            err_code = "ioError";
            snprintf(err_msg, sizeof(err_msg), "Failed encoding temp zip path");
            goto finish;
        }

        if (!download_archive_to_file(
                hSession, job, i, tmp_w,
                base_progress, weight, &last_reported, &last_tick,
                last_modified, sizeof(last_modified),
                &err_code, err_msg, sizeof(err_msg))) {
            DeleteFileW(tmp_w);
            free(tmp_w);
            goto finish;
        }

        int ext_ok = extract_zip_to_dir(
            job, i, tmp_w, base_progress, weight, &last_reported, &last_tick,
            &err_code, err_msg, sizeof(err_msg)
        );
        DeleteFileW(tmp_w);
        free(tmp_w);
        if (!ext_ok) {
            goto finish;
        }

        base_progress += weight;
        maybe_update_progress(job->generation, base_progress, &last_reported, &last_tick, 0);
    }

    generate_hash_stubs_for_short(hSession, job);
    succeeded = 1;

finish:
    if (hSession) WinHttpCloseHandle(hSession);

    EnterCriticalSection(&g_lock);
    if (job->generation == g_generation) {
        g_running = 0;
        if (succeeded) {
            g_progress = 1.0;
            dispatch_event_locked(job->generation, "progress", "");
            dispatch_event_locked(job->generation, "completed", last_modified);
        } else {
            dispatch_event_locked(job->generation, err_code, err_msg);
        }
    }
    LeaveCriticalSection(&g_lock);

    if (succeeded) {
        wf_log(TAG, "Download completed (%u archives, lastModified='%s')", job->count, last_modified);
    } else if (strcmp(err_code, "cancel") == 0) {
        wf_log(TAG, "Download cancelled");
    } else {
        wf_log(TAG, "Download failed [%s]: %s", err_code, err_msg);
    }

    free_job(job);
    return 0;
}

static FREObject fn_setMessageTexts(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)data;
    (void)argv;
    wf_log(TAG, "setMessageTexts(argc=%u)", (unsigned)argc);
    return NULL;
}

static FREObject fn_setTimeout(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)data;
    int64_t idle_ms = 0;
    int64_t total_ms = 0;
    if (argc >= 1) fre_get_number_i64(argv[0], &idle_ms);
    if (argc >= 2) fre_get_number_i64(argv[1], &total_ms);

    EnterCriticalSection(&g_lock);
    if (idle_ms > 0) g_idle_timeout_ms = (idle_ms > 0x7FFFFFFFLL) ? 0x7FFFFFFFUL : (DWORD)idle_ms;
    g_total_timeout_ms = (total_ms > 0) ? ((total_ms > 0x7FFFFFFFLL) ? 0x7FFFFFFFUL : (DWORD)total_ms) : 0;
    DWORD cur_idle = g_idle_timeout_ms;
    DWORD cur_total = g_total_timeout_ms;
    LeaveCriticalSection(&g_lock);

    wf_log(TAG, "setTimeout(idleMs=%lu, totalMs=%lu)", (unsigned long)cur_idle, (unsigned long)cur_total);
    return NULL;
}

static FREObject fn_setDebugOauthKey(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)data;
    char *key = (argc >= 1) ? fre_get_utf8_dup(argv[0]) : NULL;
    wf_log(TAG, "setDebugOauthKey(len=%u)", (unsigned)(key ? strlen(key) : 0));
    free(key);
    return NULL;
}

static FREObject fn_startDownload(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)data;
    if (argc < 2) {
        wf_log(TAG, "startDownload invalid argc=%u", (unsigned)argc);
        dispatch_event_any("error", "startDownload requires archives and downloadDir");
        return NULL;
    }

    char *download_dir = fre_get_utf8_dup(argv[1]);
    char *partial_file = (argc >= 3) ? fre_get_utf8_dup(argv[2]) : NULL;
    if (!download_dir || download_dir[0] == '\0') {
        wf_log(TAG, "startDownload missing downloadDir");
        free(download_dir);
        free(partial_file);
        dispatch_event_any("error", "downloadDir is empty");
        return NULL;
    }
    normalize_dir_slashes(download_dir);

    uint32_t arr_len = 0;
    if (FREGetArrayLength(argv[0], &arr_len) != FRE_OK) {
        wf_log(TAG, "startDownload failed reading archives array length");
        free(download_dir);
        free(partial_file);
        dispatch_event_any("error", "Invalid archives array");
        return NULL;
    }

    char skip_val[16];
    wf_read_ini("skip_download", "0", skip_val, sizeof(skip_val));
    wf_log(TAG, "startDownload(count=%u, dir=%s, partial=%s, skip_download=%s)",
           (unsigned)arr_len, download_dir, partial_file ? partial_file : "", skip_val);

    if (strcmp(skip_val, "1") == 0) {
        EnterCriticalSection(&g_lock);
        g_progress = 1.0;
        g_running = 0;
        dispatch_event_locked(g_generation, "progress", "");
        dispatch_event_locked(g_generation, "completed", "");
        LeaveCriticalSection(&g_lock);
        free(download_dir);
        free(partial_file);
        return NULL;
    }

    if (arr_len == 0) {
        EnterCriticalSection(&g_lock);
        g_progress = 1.0;
        g_running = 0;
        dispatch_event_locked(g_generation, "progress", "");
        dispatch_event_locked(g_generation, "completed", "");
        LeaveCriticalSection(&g_lock);
        free(download_dir);
        free(partial_file);
        return NULL;
    }

    download_job_t *job = (download_job_t *)calloc(1, sizeof(download_job_t));
    if (!job) {
        free(download_dir);
        free(partial_file);
        dispatch_event_any("error", "Out of memory");
        return NULL;
    }
    job->items = (archive_item_t *)calloc(arr_len, sizeof(archive_item_t));
    if (!job->items) {
        free(download_dir);
        free(partial_file);
        free(job);
        dispatch_event_any("error", "Out of memory");
        return NULL;
    }
    job->count = arr_len;
    job->download_dir = download_dir;
    job->partial_platform_file = partial_file;

    for (uint32_t i = 0; i < arr_len; i++) {
        FREObject elem = NULL;
        FREObject loc_obj = NULL;
        FREObject size_obj = NULL;
        if (FREGetArrayElementAt(argv[0], i, &elem) != FRE_OK || !elem) {
            free_job(job);
            dispatch_event_any("error", "Invalid archive array element");
            return NULL;
        }
        if (FREGetObjectProperty(elem, (const uint8_t *)"location", &loc_obj, NULL) != FRE_OK || !loc_obj) {
            free_job(job);
            dispatch_event_any("error", "Archive entry missing location");
            return NULL;
        }
        job->items[i].location = fre_get_utf8_dup(loc_obj);
        if (!job->items[i].location || job->items[i].location[0] == '\0') {
            free_job(job);
            dispatch_event_any("error", "Archive entry has empty location");
            return NULL;
        }
        if (FREGetObjectProperty(elem, (const uint8_t *)"size", &size_obj, NULL) == FRE_OK && size_obj) {
            int64_t sz = 0;
            if (fre_get_number_i64(size_obj, &sz) && sz > 0) {
                job->items[i].size = sz;
            }
        }
        wf_log(TAG, "  archive[%u]: size=%lld url=%s",
               (unsigned)i, (long long)job->items[i].size, job->items[i].location);
    }

    EnterCriticalSection(&g_lock);
    if (g_running) {
        LeaveCriticalSection(&g_lock);
        wf_log(TAG, "startDownload rejected: already running");
        free_job(job);
        dispatch_event_any("error", "Download already in progress");
        return NULL;
    }
    if (g_thread) {
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    g_generation++;
    job->generation = g_generation;
    job->idle_timeout_ms = g_idle_timeout_ms;
    job->total_timeout_ms = g_total_timeout_ms;
    g_progress = 0.0;
    g_running = 1;
    InterlockedExchange(&g_cancel, 0);

    HANDLE th = CreateThread(NULL, 0, download_worker, job, 0, NULL);
    if (!th) {
        DWORD e = GetLastError();
        g_running = 0;
        LeaveCriticalSection(&g_lock);
        wf_log(TAG, "CreateThread failed (%lu)", (unsigned long)e);
        free_job(job);
        dispatch_event_any("error", "Failed to start download thread");
        return NULL;
    }
    g_thread = th;
    LeaveCriticalSection(&g_lock);
    return NULL;
}

static FREObject fn_getProgressRatio(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)data;
    (void)argc;
    (void)argv;
    EnterCriticalSection(&g_lock);
    double p = g_progress;
    LeaveCriticalSection(&g_lock);
    if (p < 0.0) p = 0.0;
    if (p > 1.0) p = 1.0;
    return fre_num(p);
}

static FREObject fn_finishDownload(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx;
    (void)data;
    (void)argc;
    (void)argv;

    EnterCriticalSection(&g_lock);
    int was_running = g_running;
    if (was_running) {
        InterlockedExchange(&g_cancel, 1);
    } else if (g_thread) {
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    g_progress = 0.0;
    LeaveCriticalSection(&g_lock);

    wf_log(TAG, "finishDownload(was_running=%d)", was_running);
    return NULL;
}

static const FRENamedFunction g_funcs[] = {
    { (const uint8_t *)"setMessageTexts",  NULL, fn_setMessageTexts },
    { (const uint8_t *)"setTimeout",       NULL, fn_setTimeout },
    { (const uint8_t *)"setDebugOauthKey", NULL, fn_setDebugOauthKey },
    { (const uint8_t *)"startDownload",    NULL, fn_startDownload },
    { (const uint8_t *)"getProgressRatio", NULL, fn_getProgressRatio },
    { (const uint8_t *)"finishDownload",   NULL, fn_finishDownload },
};

static void ctx_initializer(
    void *extData,
    const uint8_t *ctxType,
    FREContext ctx,
    uint32_t *numFunctionsToSet,
    const FRENamedFunction **functionsToSet
) {
    (void)extData;
    ensure_lock_init();
    EnterCriticalSection(&g_lock);
    g_ctx = ctx;
    LeaveCriticalSection(&g_lock);

    wf_log(TAG, "ContextInitializer(ctxType=%s, funcs=%u)",
           ctxType ? (const char *)ctxType : "(null)",
           (unsigned)(sizeof(g_funcs) / sizeof(g_funcs[0])));
    *numFunctionsToSet = (uint32_t)(sizeof(g_funcs) / sizeof(g_funcs[0]));
    *functionsToSet = g_funcs;
}

static void ctx_finalizer(FREContext ctx) {
    HANDLE th = NULL;
    wf_log(TAG, "ContextFinalizer");
    EnterCriticalSection(&g_lock);
    if (g_ctx == ctx) {
        g_ctx = NULL;
        g_generation++;
        InterlockedExchange(&g_cancel, 1);
    }
    th = g_thread;
    g_thread = NULL;
    LeaveCriticalSection(&g_lock);

    if (th) {
        WaitForSingleObject(th, 5000);
        CloseHandle(th);
    }
}

__declspec(dllexport) void AssetDownloadExtInitializer(
    void **extDataToSet,
    FREContextInitializer *ctxInitializerToSet,
    FREContextFinalizer *ctxFinalizerToSet
) {
    ensure_lock_init();
    wf_log(TAG, "AssetDownloadExtInitializer");
    *extDataToSet = NULL;
    *ctxInitializerToSet = ctx_initializer;
    *ctxFinalizerToSet = ctx_finalizer;
}

__declspec(dllexport) void AssetDownloadExtFinalizer(void *extData) {
    (void)extData;
    wf_log(TAG, "AssetDownloadExtFinalizer");
}
