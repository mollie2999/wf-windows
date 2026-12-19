#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winhttp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "miniz.h"
#include "air_sdk_dl.h"

#define AIR_HOST   L"airsdk.wxlift.com"
#define AIR_UA     L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) wf-windows-setup"
#define AIR_CHUNK  65536

typedef struct {
    HANDLE handle;
    mz_uint64 file_size;
} air_zip_ctx_t;

static size_t air_zip_read_cb(void *opaque, mz_uint64 offset, void *buf, size_t n) {
    air_zip_ctx_t *ctx = (air_zip_ctx_t *)opaque;
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)offset;
    if (!SetFilePointerEx(ctx->handle, li, NULL, FILE_BEGIN)) return 0;
    DWORD total = 0;
    BYTE *p = (BYTE *)buf;
    while (total < n) {
        DWORD chunk = (DWORD)((n - total > 0x10000000) ? 0x10000000 : (n - total));
        DWORD got = 0;
        if (!ReadFile(ctx->handle, p + total, chunk, &got, NULL) || got == 0) break;
        total += got;
    }
    return (size_t)total;
}

static void air_ensure_dir(const wchar_t *path) {
    wchar_t tmp[MAX_PATH + 256];
    wcsncpy(tmp, path, sizeof(tmp) / sizeof(wchar_t) - 1);
    tmp[sizeof(tmp) / sizeof(wchar_t) - 1] = L'\0';
    for (wchar_t *p = tmp; *p; p++) {
        if (*p == L'/') *p = L'\\';
    }
    size_t len = wcslen(tmp);
    for (size_t i = 0; i < len; i++) {
        if (tmp[i] == L'\\' && i > 0) {
            if (i == 2 && tmp[1] == L':') continue;
            tmp[i] = L'\0';
            CreateDirectoryW(tmp, NULL);
            tmp[i] = L'\\';
        }
    }
    CreateDirectoryW(tmp, NULL);
}

static void air_ensure_parent(const wchar_t *file_path) {
    wchar_t tmp[MAX_PATH + 256];
    wcsncpy(tmp, file_path, sizeof(tmp) / sizeof(wchar_t) - 1);
    tmp[sizeof(tmp) / sizeof(wchar_t) - 1] = L'\0';
    wchar_t *slash = wcsrchr(tmp, L'\\');
    if (slash) {
        *slash = L'\0';
        air_ensure_dir(tmp);
    }
}

static int parse_session_id_json(const char *json, char *out, int cap) {
    /* Look for "id":<digits> at top level (after any nested "latestVersion":{...}). */
    const char *p = json;
    int depth = 0;
    while (*p) {
        if (*p == '{') { depth++; p++; continue; }
        if (*p == '}') { if (depth > 0) depth--; p++; continue; }
        if (depth == 1 && strncmp(p, "\"id\"", 4) == 0) {
            const char *q = p + 4;
            while (*q == ' ' || *q == '\t' || *q == ':' || *q == '"') q++;
            int n = 0;
            while (q[n] >= '0' && q[n] <= '9' && n < cap - 1) {
                out[n] = q[n];
                n++;
            }
            out[n] = '\0';
            if (n > 0) return 1;
        }
        p++;
    }
    return 0;
}

static int extract_cookie_header(HINTERNET hReq, wchar_t *cookie_out, int cap) {
    cookie_out[0] = L'\0';
    DWORD idx = 0;
    wchar_t hdr[1024];
    for (;;) {
        DWORD sz = sizeof(hdr);
        if (!WinHttpQueryHeaders(hReq, WINHTTP_QUERY_SET_COOKIE, WINHTTP_HEADER_NAME_BY_INDEX,
                                 hdr, &sz, &idx)) {
            break;
        }
        /* Keep just the name=value pair before the first ';' */
        wchar_t *semi = wcschr(hdr, L';');
        if (semi) *semi = L'\0';
        if (cookie_out[0]) {
            if ((int)(wcslen(cookie_out) + 2 + wcslen(hdr)) < cap) {
                wcscat(cookie_out, L"; ");
                wcscat(cookie_out, hdr);
            }
        } else {
            wcsncpy(cookie_out, hdr, cap - 1);
            cookie_out[cap - 1] = L'\0';
        }
    }
    if (cookie_out[0]) return 1;

    /* Fallback: scan raw response headers for Set-Cookie: JSESSIONID=... */
    DWORD rsz = 0;
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                        NULL, &rsz, WINHTTP_NO_HEADER_INDEX);
    if (rsz > 0 && rsz < 65536) {
        wchar_t *raw = (wchar_t *)calloc(1, rsz + sizeof(wchar_t));
        if (raw) {
            if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                                    raw, &rsz, WINHTTP_NO_HEADER_INDEX)) {
                wchar_t *line = raw;
                while (line && *line) {
                    wchar_t *nl = wcsstr(line, L"\r\n");
                    if (nl) *nl = L'\0';
                    if (_wcsnicmp(line, L"Set-Cookie:", 11) == 0) {
                        wchar_t *val = line + 11;
                        while (*val == L' ' || *val == L'\t') val++;
                        wchar_t *semi = wcschr(val, L';');
                        if (semi) *semi = L'\0';
                        if (val[0]) {
                            if (cookie_out[0]) {
                                if ((int)(wcslen(cookie_out) + 2 + wcslen(val)) < cap) {
                                    wcscat(cookie_out, L"; ");
                                    wcscat(cookie_out, val);
                                }
                            } else {
                                wcsncpy(cookie_out, val, cap - 1);
                                cookie_out[cap - 1] = L'\0';
                            }
                        }
                    }
                    line = nl ? (nl + 2) : NULL;
                }
            }
            free(raw);
        }
    }
    return cookie_out[0] != L'\0';
}

static int entry_is_needed(const char *name) {
    if (!name || !name[0]) return 0;
    if (strcmp(name, "air-sdk-description.xml") == 0) return 1;
    if (strcmp(name, "include/FlashRuntimeExtensions.h") == 0) return 1;
    if (strncmp(name, "runtimes/air-captive/win64/", 27) == 0) return 1;
    return 0;
}

static int is_safe_rel_path(const char *name) {
    if (!name || !name[0]) return 0;
    if (name[0] == '/' || name[0] == '\\') return 0;
    if (strstr(name, "..")) return 0;
    return 1;
}

static int extract_zip_needed(
    const wchar_t *zip_path,
    const wchar_t *dest_dir,
    volatile LONG *cancel_flag,
    airsdk_log_fn log_cb,
    airsdk_progress_fn progress_cb,
    void *cb_ctx,
    wchar_t *err_out,
    int err_cap
) {
    HANDLE hZip = CreateFileW(zip_path, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hZip == INVALID_HANDLE_VALUE) {
        swprintf(err_out, err_cap, L"Failed to open downloaded AIR SDK zip (err %lu).", GetLastError());
        return 0;
    }
    LARGE_INTEGER zsz;
    GetFileSizeEx(hZip, &zsz);
    air_zip_ctx_t ctx = { hZip, (mz_uint64)zsz.QuadPart };
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    zip.m_pRead = air_zip_read_cb;
    zip.m_pIO_opaque = &ctx;
    if (!mz_zip_reader_init(&zip, ctx.file_size, 0)) {
        CloseHandle(hZip);
        swprintf(err_out, err_cap, L"Downloaded AIR SDK file is not a valid ZIP archive.");
        return 0;
    }

    mz_uint total = mz_zip_reader_get_num_files(&zip);
    mz_uint needed = 0;
    for (mz_uint i = 0; i < total; i++) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
        if (!st.m_is_directory && entry_is_needed(st.m_filename)) needed++;
    }
    if (needed == 0) {
        mz_zip_reader_end(&zip);
        CloseHandle(hZip);
        swprintf(err_out, err_cap, L"AIR SDK zip did not contain runtimes/air-captive/win64/.");
        return 0;
    }

    wchar_t msg[512];
    swprintf(msg, sizeof(msg) / sizeof(wchar_t),
             L"[air-sdk] Extracting %u required file(s) to %ls...", (unsigned)needed, dest_dir);
    if (log_cb) log_cb(cb_ctx, msg);

    mz_uint done = 0;
    int ok = 1;
    for (mz_uint i = 0; i < total; i++) {
        if (cancel_flag && InterlockedCompareExchange(cancel_flag, 0, 0)) {
            swprintf(err_out, err_cap, L"Cancelled by user.");
            ok = 0;
            break;
        }
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
        if (st.m_is_directory || !entry_is_needed(st.m_filename)) continue;
        if (!is_safe_rel_path(st.m_filename)) continue;

        size_t sz = 0;
        void *data = mz_zip_reader_extract_to_heap(&zip, i, &sz, 0);
        if (!data) {
            swprintf(err_out, err_cap, L"Failed to extract entry from AIR SDK zip.");
            ok = 0;
            break;
        }

        wchar_t rel_w[512] = {0};
        MultiByteToWideChar(CP_UTF8, 0, st.m_filename, -1, rel_w, 511);
        for (wchar_t *p = rel_w; *p; p++) if (*p == L'/') *p = L'\\';

        wchar_t out_path[MAX_PATH + 512];
        swprintf(out_path, sizeof(out_path) / sizeof(wchar_t), L"%ls\\%ls", dest_dir, rel_w);
        air_ensure_parent(out_path);

        HANDLE hOut = CreateFileW(out_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hOut == INVALID_HANDLE_VALUE) {
            mz_free(data);
            swprintf(err_out, err_cap, L"Failed to write extracted file (err %lu).", GetLastError());
            ok = 0;
            break;
        }
        const BYTE *p = (const BYTE *)data;
        size_t rem = sz;
        while (rem > 0) {
            DWORD chunk = (rem > 0x10000000) ? 0x10000000 : (DWORD)rem;
            DWORD wr = 0;
            if (!WriteFile(hOut, p, chunk, &wr, NULL) || wr != chunk) {
                ok = 0;
                break;
            }
            p += wr;
            rem -= wr;
        }
        CloseHandle(hOut);
        mz_free(data);
        if (!ok) {
            swprintf(err_out, err_cap, L"Disk write failed while extracting AIR SDK.");
            break;
        }

        done++;
        int pct = 820 + (int)((done * 180) / needed);
        wchar_t status[160];
        swprintf(status, sizeof(status) / sizeof(wchar_t),
                 L"Extracting AIR SDK [%u/%u]...", (unsigned)done, (unsigned)needed);
        if (progress_cb) progress_cb(cb_ctx, pct, status);
    }

    mz_zip_reader_end(&zip);
    CloseHandle(hZip);
    return ok;
}

int air_sdk_download_and_extract(
    const wchar_t *dest_dir,
    volatile LONG *cancel_flag,
    airsdk_log_fn log_cb,
    airsdk_progress_fn progress_cb,
    void *cb_ctx,
    wchar_t *err_out,
    int err_cap
) {
    err_out[0] = L'\0';

    HINTERNET hSession = WinHttpOpen(AIR_UA, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        swprintf(err_out, err_cap, L"WinHttpOpen failed (err %lu).", GetLastError());
        return 0;
    }
    WinHttpSetTimeouts(hSession, 15000, 15000, 30000, 120000);

    HINTERNET hConn = WinHttpConnect(hSession, AIR_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) {
        swprintf(err_out, err_cap, L"Could not connect to airsdk.wxlift.com (err %lu).", GetLastError());
        WinHttpCloseHandle(hSession);
        return 0;
    }

    /* Step 1: Request download session ID + JSESSIONID cookie using manual cookies first
     * (WINHTTP_DISABLE_COOKIES avoids Windows WinHTTP stripping/overwriting Cookie headers). */
    if (log_cb) log_cb(cb_ctx, L"[air-sdk] Requesting download session from airsdk.wxlift.com...");
    if (progress_cb) progress_cb(cb_ctx, 10, L"Contacting airsdk.wxlift.com...");

    HINTERNET hReq2 = NULL;
    DWORD st2 = 0, ssz = 0;
    wchar_t ctype[128] = {0};
    int got_cookie = 0;

    for (int mode = 0; mode < 2; mode++) {
        /* mode 0: WINHTTP_DISABLE_COOKIES + explicit Cookie header
         * mode 1: WinHTTP automatic cookie jar fallback */
        DWORD disable_cookies = WINHTTP_DISABLE_COOKIES;

        HINTERNET hReq1 = WinHttpOpenRequest(hConn, L"GET", L"/api/config-settings/download",
                                             NULL, L"https://airsdk.wxlift.com/download",
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (hReq1 && mode == 0) {
            WinHttpSetOption(hReq1, WINHTTP_OPTION_DISABLE_FEATURE, &disable_cookies, sizeof(disable_cookies));
        }
        if (!hReq1 ||
            !WinHttpSendRequest(hReq1, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(hReq1, NULL)) {
            if (hReq1) WinHttpCloseHandle(hReq1);
            if (mode == 0) continue;
            swprintf(err_out, err_cap, L"Failed to reach airsdk.wxlift.com (err %lu).", GetLastError());
            WinHttpCloseHandle(hConn);
            WinHttpCloseHandle(hSession);
            return 0;
        }

        DWORD st1 = 0; ssz = sizeof(st1);
        WinHttpQueryHeaders(hReq1, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &st1, &ssz, WINHTTP_NO_HEADER_INDEX);
        if (st1 < 200 || st1 >= 300) {
            WinHttpCloseHandle(hReq1);
            if (mode == 0) continue;
            swprintf(err_out, err_cap, L"airsdk.wxlift.com returned HTTP %lu for session request.", st1);
            WinHttpCloseHandle(hConn);
            WinHttpCloseHandle(hSession);
            return 0;
        }

        wchar_t cookie_hdr[1024] = {0};
        got_cookie = extract_cookie_header(hReq1, cookie_hdr, (int)(sizeof(cookie_hdr) / sizeof(wchar_t)));

        char json[16384];
        size_t jlen = 0;
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(hReq1, &avail) || avail == 0) break;
            if (jlen + avail >= sizeof(json) - 1) avail = (DWORD)(sizeof(json) - 1 - jlen);
            if (avail == 0) break;
            DWORD got = 0;
            if (!WinHttpReadData(hReq1, json + jlen, avail, &got) || got == 0) break;
            jlen += got;
        }
        json[jlen] = '\0';
        WinHttpCloseHandle(hReq1);

        char sid[32] = {0};
        if (!parse_session_id_json(json, sid, sizeof(sid))) {
            if (mode == 0) continue;
            swprintf(err_out, err_cap, L"Could not parse download session ID from airsdk.wxlift.com.");
            WinHttpCloseHandle(hConn);
            WinHttpCloseHandle(hSession);
            return 0;
        }

        /* Step 2: Download AIRSDK_Windows.zip with matching session ID + cookie + referer. */
        wchar_t sid_w[32] = {0};
        MultiByteToWideChar(CP_UTF8, 0, sid, -1, sid_w, 31);
        wchar_t dl_path[256];
        swprintf(dl_path, sizeof(dl_path) / sizeof(wchar_t),
                 L"/api/versions/%ls/sdks/AIRSDK_Windows.zip?id=%ls", WF_AIR_SDK_VERSION, sid_w);

        hReq2 = WinHttpOpenRequest(hConn, L"GET", dl_path,
                                   NULL, L"https://airsdk.wxlift.com/download",
                                   WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (!hReq2) {
            if (mode == 0) continue;
            swprintf(err_out, err_cap, L"WinHttpOpenRequest failed (err %lu).", GetLastError());
            WinHttpCloseHandle(hConn);
            WinHttpCloseHandle(hSession);
            return 0;
        }

        DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetOption(hReq2, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
        if (mode == 0) {
            WinHttpSetOption(hReq2, WINHTTP_OPTION_DISABLE_FEATURE, &disable_cookies, sizeof(disable_cookies));
            if (cookie_hdr[0]) {
                wchar_t full_cookie[1088];
                swprintf(full_cookie, sizeof(full_cookie) / sizeof(wchar_t), L"Cookie: %ls\r\n", cookie_hdr);
                WinHttpAddRequestHeaders(hReq2, full_cookie, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
            }
        }

        if (log_cb) {
            wchar_t dbg[256];
            swprintf(dbg, sizeof(dbg) / sizeof(wchar_t),
                     L"[air-sdk] Downloading Adobe AIR SDK 51.0.1.3 (mode=%d, sid=%ls, cookie=%ls)...",
                     mode, sid_w, got_cookie ? L"yes" : L"no");
            log_cb(cb_ctx, dbg);
        }
        if (!WinHttpSendRequest(hReq2, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(hReq2, NULL)) {
            WinHttpCloseHandle(hReq2); hReq2 = NULL;
            if (mode == 0) continue;
            swprintf(err_out, err_cap, L"AIR SDK download failed (err %lu).", GetLastError());
            WinHttpCloseHandle(hConn);
            WinHttpCloseHandle(hSession);
            return 0;
        }

        st2 = 0; ssz = sizeof(st2);
        WinHttpQueryHeaders(hReq2, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &st2, &ssz, WINHTTP_NO_HEADER_INDEX);
        ctype[0] = L'\0';
        DWORD csz = sizeof(ctype);
        WinHttpQueryHeaders(hReq2, WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX,
                            ctype, &csz, WINHTTP_NO_HEADER_INDEX);

        if (st2 >= 200 && st2 < 300 && !wcsstr(ctype, L"text/plain") && !wcsstr(ctype, L"text/html")) {
            break; /* Got the actual binary ZIP stream! */
        }

        WinHttpCloseHandle(hReq2); hReq2 = NULL;
        if (mode == 0 && log_cb) {
            log_cb(cb_ctx, L"[air-sdk] Manual cookie mode refused; retrying with automatic WinHTTP cookies...");
        }
    }

    if (!hReq2) {
        swprintf(err_out, err_cap,
                 L"Server refused direct SDK download (HTTP %lu, type=%ls, cookie=%ls). Open airsdk.wxlift.com/download in your browser.",
                 st2, ctype[0] ? ctype : L"none", got_cookie ? L"yes" : L"no");
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        return 0;
    }

    uint64_t total_sz = 0;
    wchar_t clen[64] = {0};
    DWORD lsz = sizeof(clen);
    if (WinHttpQueryHeaders(hReq2, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                            clen, &lsz, WINHTTP_NO_HEADER_INDEX)) {
        total_sz = _wcstoui64(clen, NULL, 10);
    }

    air_ensure_dir(dest_dir);
    wchar_t zip_path[MAX_PATH + 128];
    swprintf(zip_path, sizeof(zip_path) / sizeof(wchar_t), L"%ls\\AIRSDK_Windows_%ls.zip.part", dest_dir, WF_AIR_SDK_VERSION);
    HANDLE hFile = CreateFileW(zip_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        swprintf(err_out, err_cap, L"Failed to create temp AIR SDK file (err %lu).", GetLastError());
        WinHttpCloseHandle(hReq2);
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        return 0;
    }

    BYTE *buf = (BYTE *)malloc(AIR_CHUNK);
    if (!buf) {
        CloseHandle(hFile);
        DeleteFileW(zip_path);
        WinHttpCloseHandle(hReq2);
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        swprintf(err_out, err_cap, L"Out of memory while downloading AIR SDK.");
        return 0;
    }

    uint64_t got_total = 0;
    DWORD last_ui = 0;
    int ok = 1;
    for (;;) {
        if (cancel_flag && InterlockedCompareExchange(cancel_flag, 0, 0)) {
            swprintf(err_out, err_cap, L"Cancelled by user.");
            ok = 0;
            break;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hReq2, &avail)) {
            swprintf(err_out, err_cap, L"Network error downloading AIR SDK (err %lu).", GetLastError());
            ok = 0;
            break;
        }
        if (avail == 0) break;
        if (avail > AIR_CHUNK) avail = AIR_CHUNK;
        DWORD got = 0;
        if (!WinHttpReadData(hReq2, buf, avail, &got)) {
            swprintf(err_out, err_cap, L"Network read failed (err %lu).", GetLastError());
            ok = 0;
            break;
        }
        if (got == 0) break;
        DWORD wr = 0;
        if (!WriteFile(hFile, buf, got, &wr, NULL) || wr != got) {
            swprintf(err_out, err_cap, L"Disk write failed (err %lu).", GetLastError());
            ok = 0;
            break;
        }
        got_total += wr;

        DWORD now = GetTickCount();
        if (now - last_ui >= 250) {
            last_ui = now;
            int pct = 20;
            wchar_t st[160];
            if (total_sz > 0) {
                pct = 20 + (int)((got_total * 800) / total_sz);
                swprintf(st, sizeof(st) / sizeof(wchar_t),
                         L"Downloading AIR SDK: %.1f / %.1f MiB",
                         (double)got_total / (1024.0 * 1024.0),
                         (double)total_sz / (1024.0 * 1024.0));
            } else {
                swprintf(st, sizeof(st) / sizeof(wchar_t),
                         L"Downloading AIR SDK: %.1f MiB",
                         (double)got_total / (1024.0 * 1024.0));
            }
            if (progress_cb) progress_cb(cb_ctx, pct, st);
        }
    }

    free(buf);
    CloseHandle(hFile);
    WinHttpCloseHandle(hReq2);
    WinHttpCloseHandle(hConn);
    WinHttpCloseHandle(hSession);

    if (!ok) {
        DeleteFileW(zip_path);
        RemoveDirectoryW(dest_dir);
        return 0;
    }

    wchar_t msg[256];
    swprintf(msg, sizeof(msg) / sizeof(wchar_t),
             L"[air-sdk] Download complete (%.1f MiB).", (double)got_total / (1024.0 * 1024.0));
    if (log_cb) log_cb(cb_ctx, msg);

    /* Step 3: Extract only what we need and remove the temporary zip. */
    ok = extract_zip_needed(zip_path, dest_dir, cancel_flag, log_cb, progress_cb, cb_ctx, err_out, err_cap);
    DeleteFileW(zip_path);

    if (ok && log_cb) {
        log_cb(cb_ctx, L"[air-sdk] Adobe AIR SDK 51.0.1.3 ready!");
    }
    return ok;
}
