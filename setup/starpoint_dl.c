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
#include "starpoint_dl.h"

#define SP_UA    L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) wf-windows-setup"
#define SP_CHUNK 65536

typedef struct {
    HANDLE handle;
    mz_uint64 file_size;
} sp_zip_ctx_t;

static size_t sp_zip_read_cb(void *opaque, mz_uint64 offset, void *buf, size_t n) {
    sp_zip_ctx_t *ctx = (sp_zip_ctx_t *)opaque;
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

static int sp_file_exists(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return (a != INVALID_FILE_ATTRIBUTES) && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void sp_ensure_dir(const wchar_t *path) {
    wchar_t tmp[MAX_PATH + 320];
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

static void sp_ensure_parent(const wchar_t *file_path) {
    wchar_t tmp[MAX_PATH + 320];
    wcsncpy(tmp, file_path, sizeof(tmp) / sizeof(wchar_t) - 1);
    tmp[sizeof(tmp) / sizeof(wchar_t) - 1] = L'\0';
    wchar_t *slash = wcsrchr(tmp, L'\\');
    if (slash) {
        *slash = L'\0';
        sp_ensure_dir(tmp);
    }
}

static int sp_is_safe_rel(const char *rel) {
    if (!rel || !rel[0]) return 0;
    if (rel[0] == '/' || rel[0] == '\\') return 0;
    if (strstr(rel, "..")) return 0;
    return 1;
}

int starpoint_is_present(const wchar_t *dir) {
    if (!dir || !dir[0]) return 0;
    wchar_t pkg[MAX_PATH + 64], srv[MAX_PATH + 64];
    swprintf(pkg, sizeof(pkg) / sizeof(wchar_t), L"%ls\\package.json", dir);
    swprintf(srv, sizeof(srv) / sizeof(wchar_t), L"%ls\\src\\server.ts", dir);
    return sp_file_exists(pkg) && sp_file_exists(srv);
}

int starpoint_download_and_extract(
    const wchar_t *dest_dir,
    volatile LONG *cancel_flag,
    sp_log_fn log_cb,
    sp_progress_fn progress_cb,
    void *cb_ctx,
    wchar_t *err_out,
    int err_cap
) {
    err_out[0] = L'\0';
    sp_ensure_dir(dest_dir);

    HINTERNET hSession = WinHttpOpen(SP_UA, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        swprintf(err_out, err_cap, L"WinHttpOpen failed (err %lu).", GetLastError());
        return 0;
    }
    WinHttpSetTimeouts(hSession, 15000, 15000, 30000, 60000);

    HINTERNET hConn = WinHttpConnect(hSession, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) {
        swprintf(err_out, err_cap, L"Could not connect to github.com (err %lu).", GetLastError());
        WinHttpCloseHandle(hSession);
        return 0;
    }

    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET",
                                        L"/mollie2999/starpoint/archive/refs/heads/main.zip",
                                        NULL, WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hReq) {
        swprintf(err_out, err_cap, L"WinHttpOpenRequest failed (err %lu).", GetLastError());
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        return 0;
    }

    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    if (log_cb) log_cb(cb_ctx, L"[starpoint] Downloading mollie2999/starpoint from GitHub...");
    if (progress_cb) progress_cb(cb_ctx, 50, L"Downloading Starpoint server from GitHub...");

    if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(hReq, NULL)) {
        swprintf(err_out, err_cap, L"Failed to download Starpoint server (err %lu).", GetLastError());
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        return 0;
    }

    DWORD status = 0, ssz = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);
    if (status < 200 || status >= 300) {
        swprintf(err_out, err_cap, L"GitHub returned HTTP %lu for Starpoint archive.", status);
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        return 0;
    }

    uint64_t total_sz = 0;
    wchar_t clen[64] = {0};
    DWORD lsz = sizeof(clen);
    if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                            clen, &lsz, WINHTTP_NO_HEADER_INDEX)) {
        total_sz = _wcstoui64(clen, NULL, 10);
    }

    wchar_t zip_path[MAX_PATH + 96];
    swprintf(zip_path, sizeof(zip_path) / sizeof(wchar_t), L"%ls\\_starpoint_main.zip.part", dest_dir);
    HANDLE hFile = CreateFileW(zip_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        swprintf(err_out, err_cap, L"Failed to create temp Starpoint zip (err %lu).", GetLastError());
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        return 0;
    }

    BYTE *buf = (BYTE *)malloc(SP_CHUNK);
    if (!buf) {
        CloseHandle(hFile);
        DeleteFileW(zip_path);
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSession);
        swprintf(err_out, err_cap, L"Out of memory downloading Starpoint.");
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
        if (!WinHttpQueryDataAvailable(hReq, &avail)) {
            swprintf(err_out, err_cap, L"Network error downloading Starpoint (err %lu).", GetLastError());
            ok = 0;
            break;
        }
        if (avail == 0) break;
        if (avail > SP_CHUNK) avail = SP_CHUNK;
        DWORD got = 0;
        if (!WinHttpReadData(hReq, buf, avail, &got)) {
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
            wchar_t st[160];
            int pct = 50;
            if (total_sz > 0) {
                pct = 50 + (int)((got_total * 550) / total_sz);
                swprintf(st, sizeof(st) / sizeof(wchar_t),
                         L"Downloading Starpoint: %.1f / %.1f MiB",
                         (double)got_total / (1024.0 * 1024.0),
                         (double)total_sz / (1024.0 * 1024.0));
            } else {
                pct = 300;
                swprintf(st, sizeof(st) / sizeof(wchar_t),
                         L"Downloading Starpoint: %.1f MiB",
                         (double)got_total / (1024.0 * 1024.0));
            }
            if (progress_cb) progress_cb(cb_ctx, pct, st);
        }
    }

    free(buf);
    CloseHandle(hFile);
    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConn);
    WinHttpCloseHandle(hSession);

    if (!ok) {
        DeleteFileW(zip_path);
        return 0;
    }

    wchar_t msg[256];
    swprintf(msg, sizeof(msg) / sizeof(wchar_t),
             L"[starpoint] Downloaded %.1f MiB. Extracting...", (double)got_total / (1024.0 * 1024.0));
    if (log_cb) log_cb(cb_ctx, msg);

    HANDLE hZip = CreateFileW(zip_path, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hZip == INVALID_HANDLE_VALUE) {
        DeleteFileW(zip_path);
        swprintf(err_out, err_cap, L"Failed to reopen Starpoint zip (err %lu).", GetLastError());
        return 0;
    }
    LARGE_INTEGER zsz;
    GetFileSizeEx(hZip, &zsz);
    sp_zip_ctx_t zctx = { hZip, (mz_uint64)zsz.QuadPart };
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    zip.m_pRead = sp_zip_read_cb;
    zip.m_pIO_opaque = &zctx;
    if (!mz_zip_reader_init(&zip, zctx.file_size, 0)) {
        CloseHandle(hZip);
        DeleteFileW(zip_path);
        swprintf(err_out, err_cap, L"Downloaded Starpoint file is not a valid ZIP archive.");
        return 0;
    }

    mz_uint total = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < total; i++) {
        if (cancel_flag && InterlockedCompareExchange(cancel_flag, 0, 0)) {
            swprintf(err_out, err_cap, L"Cancelled by user.");
            ok = 0;
            break;
        }
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
        if (st.m_is_directory) continue;

        /* Strip top-level "starpoint-main/" folder */
        const char *slash = strchr(st.m_filename, '/');
        if (!slash || !slash[1]) continue;
        const char *rel = slash + 1;
        if (!sp_is_safe_rel(rel)) continue;

        size_t sz = 0;
        void *data = mz_zip_reader_extract_to_heap(&zip, i, &sz, 0);
        if (!data) continue;

        wchar_t rel_w[512] = {0};
        MultiByteToWideChar(CP_UTF8, 0, rel, -1, rel_w, 511);
        for (wchar_t *p = rel_w; *p; p++) if (*p == L'/') *p = L'\\';

        wchar_t out_path[MAX_PATH + 512];
        swprintf(out_path, sizeof(out_path) / sizeof(wchar_t), L"%ls\\%ls", dest_dir, rel_w);
        sp_ensure_parent(out_path);

        HANDLE hOut = CreateFileW(out_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hOut != INVALID_HANDLE_VALUE) {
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
        }
        mz_free(data);
        if (!ok) {
            swprintf(err_out, err_cap, L"Disk write failed extracting Starpoint.");
            break;
        }
        if ((i % 40 == 0 || i + 1 == total) && progress_cb) {
            int pct = 600 + (int)((i * 400) / (total ? total : 1));
            wchar_t pst[128];
            swprintf(pst, sizeof(pst) / sizeof(wchar_t), L"Extracting Starpoint [%u/%u]...", (unsigned)(i + 1), (unsigned)total);
            progress_cb(cb_ctx, pct, pst);
        }
    }

    mz_zip_reader_end(&zip);
    CloseHandle(hZip);
    DeleteFileW(zip_path);

    if (ok && log_cb) {
        swprintf(msg, sizeof(msg) / sizeof(wchar_t), L"[starpoint] Extracted Starpoint server to %ls", dest_dir);
        log_cb(cb_ctx, msg);
    }
    return ok;
}
