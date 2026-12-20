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
#include "gdrive_dl.h"

#define GD_UA L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) wf-windows-setup"
#define GD_CHUNK 65536

typedef struct {
    char id[96];
    wchar_t name[260];
    int is_folder;
} gd_entry_t;

typedef struct {
    gd_entry_t *items;
    size_t count;
    size_t cap;
} gd_list_t;

typedef struct {
    char file_id[96];
    wchar_t rel[320];
    wchar_t dest[MAX_PATH + 320];
} gd_job_t;

typedef struct {
    gd_job_t *items;
    size_t count;
    size_t cap;
} gd_job_list_t;

static const wchar_t *const g_android_medium_folders[] = {
    L"entities",
    L"archive-common-full",
    L"archive-common-diff",
    L"archive-medium-full",
    L"archive-medium-diff",
    L"archive-android_medium-full",
    L"archive-android_medium-diff",
};
#define NUM_AM_FOLDERS ((int)(sizeof(g_android_medium_folders) / sizeof(g_android_medium_folders[0])))

static int is_wanted_subfolder(const wchar_t *name) {
    for (int i = 0; i < NUM_AM_FOLDERS; i++) {
        if (_wcsicmp(name, g_android_medium_folders[i]) == 0) return 1;
    }
    return 0;
}

static void gd_list_push(gd_list_t *list, const gd_entry_t *e) {
    if (list->count >= list->cap) {
        size_t ncap = list->cap ? list->cap * 2 : 32;
        gd_entry_t *ni = (gd_entry_t *)realloc(list->items, ncap * sizeof(gd_entry_t));
        if (!ni) return;
        list->items = ni;
        list->cap = ncap;
    }
    list->items[list->count++] = *e;
}

static void gd_jobs_push(gd_job_list_t *list, const gd_job_t *j) {
    if (list->count >= list->cap) {
        size_t ncap = list->cap ? list->cap * 2 : 64;
        gd_job_t *ni = (gd_job_t *)realloc(list->items, ncap * sizeof(gd_job_t));
        if (!ni) return;
        list->items = ni;
        list->cap = ncap;
    }
    list->items[list->count++] = *j;
}

static void ensure_dir_recursive(const wchar_t *path) {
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

static void sanitize_filename(wchar_t *name) {
    for (wchar_t *p = name; *p; p++) {
        if (*p == L'\\' || *p == L'/' || *p == L':' || *p == L'*' ||
            *p == L'?' || *p == L'"' || *p == L'<' || *p == L'>' || *p == L'|') {
            *p = L'_';
        }
    }
}

static void html_unescape_inplace(char *s) {
    char *r = s, *w = s;
    while (*r) {
        if (strncmp(r, "&amp;", 5) == 0) { *w++ = '&'; r += 5; }
        else if (strncmp(r, "&lt;", 4) == 0) { *w++ = '<'; r += 4; }
        else if (strncmp(r, "&gt;", 4) == 0) { *w++ = '>'; r += 4; }
        else if (strncmp(r, "&quot;", 6) == 0) { *w++ = '"'; r += 6; }
        else if (strncmp(r, "&#39;", 5) == 0) { *w++ = '\''; r += 5; }
        else { *w++ = *r++; }
    }
    *w = '\0';
}

static int is_id_char(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static int extract_folder_id(const wchar_t *url, char *out, int cap) {
    char u8[1024] = {0};
    WideCharToMultiByte(CP_UTF8, 0, url, -1, u8, sizeof(u8) - 1, NULL, NULL);

    const char *p = strstr(u8, "/folders/");
    if (p) {
        p += 9;
    } else if ((p = strstr(u8, "id=")) != NULL) {
        p += 3;
    } else {
        p = u8;
        while (*p == ' ' || *p == '\t') p++;
    }
    int n = 0;
    while (p[n] && is_id_char((unsigned char)p[n]) && n < cap - 1) {
        out[n] = p[n];
        n++;
    }
    out[n] = '\0';
    return n >= 10;
}

static char *winhttp_get_text(HINTERNET hSession, const wchar_t *host, const wchar_t *path, volatile LONG *cancel_flag, DWORD *http_status_out) {
    if (http_status_out) *http_status_out = 0;
    HINTERNET hConn = WinHttpConnect(hSession, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) return NULL;
    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hReq) { WinHttpCloseHandle(hConn); return NULL; }

    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(hReq, NULL)) {
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        return NULL;
    }

    DWORD status = 0, ssz = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);
    if (http_status_out) *http_status_out = status;
    if (status < 200 || status >= 300) {
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        return NULL;
    }

    size_t cap = 65536, len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) { WinHttpCloseHandle(hReq); WinHttpCloseHandle(hConn); return NULL; }

    for (;;) {
        if (cancel_flag && InterlockedCompareExchange(cancel_flag, 0, 0)) {
            free(buf);
            buf = NULL;
            break;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hReq, &avail) || avail == 0) break;
        if (len + avail + 1 > cap) {
            size_t ncap = cap * 2;
            while (ncap < len + avail + 1) ncap *= 2;
            char *nb = (char *)realloc(buf, ncap);
            if (!nb) { free(buf); buf = NULL; break; }
            buf = nb;
            cap = ncap;
        }
        DWORD got = 0;
        if (!WinHttpReadData(hReq, buf + len, avail, &got) || got == 0) break;
        len += got;
    }
    if (buf) buf[len] = '\0';
    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConn);
    return buf;
}

static int list_folder(HINTERNET hSession, const char *folder_id, gd_list_t *out, volatile LONG *cancel_flag) {
    wchar_t path[256];
    wchar_t fid_w[96] = {0};
    MultiByteToWideChar(CP_UTF8, 0, folder_id, -1, fid_w, 95);
    swprintf(path, sizeof(path) / sizeof(wchar_t), L"/embeddedfolderview?id=%ls#list", fid_w);

    DWORD status = 0;
    char *html = winhttp_get_text(hSession, L"drive.google.com", path, cancel_flag, &status);
    if (!html) return 0;

    const char *p = html;
    while ((p = strstr(p, "class=\"flip-entry\"")) != NULL) {
        const char *id_attr = strstr(p, "id=\"entry-");
        if (!id_attr) break;
        const char *next_entry = strstr(p + 18, "class=\"flip-entry\"");
        if (next_entry && id_attr > next_entry) {
            p = next_entry;
            continue;
        }
        id_attr += 10;
        gd_entry_t e;
        memset(&e, 0, sizeof(e));
        int k = 0;
        while (id_attr[k] && is_id_char((unsigned char)id_attr[k]) && k < (int)sizeof(e.id) - 1) {
            e.id[k] = id_attr[k];
            k++;
        }
        e.id[k] = '\0';

        const char *title_div = strstr(id_attr, "<div class=\"flip-entry-title\">");
        if (!title_div || (next_entry && title_div > next_entry)) {
            p = id_attr;
            continue;
        }
        const char *folder_mark = strstr(id_attr, "/drive/folders/");
        e.is_folder = (folder_mark && folder_mark < title_div) ? 1 : 0;

        title_div += 30;
        const char *title_end = strstr(title_div, "</div>");
        if (!title_end) break;

        size_t tlen = (size_t)(title_end - title_div);
        char t_u8[512];
        if (tlen >= sizeof(t_u8)) tlen = sizeof(t_u8) - 1;
        memcpy(t_u8, title_div, tlen);
        t_u8[tlen] = '\0';
        html_unescape_inplace(t_u8);
        MultiByteToWideChar(CP_UTF8, 0, t_u8, -1, e.name, 259);
        sanitize_filename(e.name);

        if (e.id[0] && e.name[0]) {
            gd_list_push(out, &e);
        }
        p = title_end + 6;
    }

    free(html);
    return 1;
}

static uint64_t get_file_size_w(const wchar_t *path) {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fad)) return 0;
    if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return 0;
    return ((uint64_t)fad.nFileSizeHigh << 32) | (uint64_t)fad.nFileSizeLow;
}

static int download_drive_file(
    HINTERNET hSession,
    const char *file_id,
    const wchar_t *dest_path,
    volatile LONG *cancel_flag,
    uint64_t *bytes_out,
    int *skipped_out,
    wchar_t *err_out,
    int err_cap
) {
    if (bytes_out) *bytes_out = 0;
    if (skipped_out) *skipped_out = 0;

    wchar_t fid_w[96] = {0};
    MultiByteToWideChar(CP_UTF8, 0, file_id, -1, fid_w, 95);
    wchar_t path[320];
    swprintf(path, sizeof(path) / sizeof(wchar_t),
             L"/download?id=%ls&export=download&confirm=t", fid_w);

    HINTERNET hConn = WinHttpConnect(hSession, L"drive.usercontent.google.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConn) {
        swprintf(err_out, err_cap, L"WinHttpConnect failed (err %lu).", GetLastError());
        return 0;
    }
    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", path, NULL, WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hReq) {
        swprintf(err_out, err_cap, L"WinHttpOpenRequest failed (err %lu).", GetLastError());
        WinHttpCloseHandle(hConn);
        return 0;
    }

    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(hReq, NULL)) {
        swprintf(err_out, err_cap, L"HTTP request failed (err %lu).", GetLastError());
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        return 0;
    }

    DWORD status = 0, ssz = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssz, WINHTTP_NO_HEADER_INDEX);
    if (status < 200 || status >= 300) {
        swprintf(err_out, err_cap, L"Google Drive returned HTTP %lu for file %ls.", status, fid_w);
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        return 0;
    }

    wchar_t ctype[128] = {0};
    DWORD csz = sizeof(ctype);
    if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX,
                            ctype, &csz, WINHTTP_NO_HEADER_INDEX)) {
        if (wcsstr(ctype, L"text/html") || wcsstr(ctype, L"TEXT/HTML")) {
            swprintf(err_out, err_cap, L"Google Drive returned an HTML page (possible download quota limit).");
            WinHttpCloseHandle(hReq);
            WinHttpCloseHandle(hConn);
            return 0;
        }
    }

    uint64_t expected = 0;
    wchar_t clen[64] = {0};
    DWORD lsz = sizeof(clen);
    if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                            clen, &lsz, WINHTTP_NO_HEADER_INDEX)) {
        expected = _wcstoui64(clen, NULL, 10);
    }

    uint64_t cur_sz = get_file_size_w(dest_path);
    if (cur_sz > 0 && (expected == 0 || cur_sz == expected)) {
        if (bytes_out) *bytes_out = cur_sz;
        if (skipped_out) *skipped_out = 1;
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        return 1;
    }

    wchar_t parent[MAX_PATH + 320];
    wcsncpy(parent, dest_path, sizeof(parent) / sizeof(wchar_t) - 1);
    parent[sizeof(parent) / sizeof(wchar_t) - 1] = L'\0';
    wchar_t *slash = wcsrchr(parent, L'\\');
    if (slash) {
        *slash = L'\0';
        ensure_dir_recursive(parent);
    }

    wchar_t part_path[MAX_PATH + 332];
    swprintf(part_path, sizeof(part_path) / sizeof(wchar_t), L"%ls.part", dest_path);

    HANDLE hFile = CreateFileW(part_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        swprintf(err_out, err_cap, L"Failed to create temp file (err %lu).", GetLastError());
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        return 0;
    }

    unsigned char *buf = (unsigned char *)malloc(GD_CHUNK);
    if (!buf) {
        CloseHandle(hFile);
        DeleteFileW(part_path);
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        swprintf(err_out, err_cap, L"Out of memory during download.");
        return 0;
    }

    uint64_t written_total = 0;
    int ok = 1;
    for (;;) {
        if (cancel_flag && InterlockedCompareExchange(cancel_flag, 0, 0)) {
            swprintf(err_out, err_cap, L"Cancelled by user.");
            ok = 0;
            break;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hReq, &avail)) {
            swprintf(err_out, err_cap, L"Network read error (err %lu).", GetLastError());
            ok = 0;
            break;
        }
        if (avail == 0) break;
        if (avail > GD_CHUNK) avail = GD_CHUNK;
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
        written_total += wr;
    }

    free(buf);
    CloseHandle(hFile);
    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConn);

    if (!ok) {
        DeleteFileW(part_path);
        return 0;
    }
    if (!MoveFileExW(part_path, dest_path, MOVEFILE_REPLACE_EXISTING)) {
        swprintf(err_out, err_cap, L"Failed to finalize downloaded file (err %lu).", GetLastError());
        DeleteFileW(part_path);
        return 0;
    }
    if (bytes_out) *bytes_out = written_total;
    return 1;
}

int gdrive_download_cdn(
    const wchar_t *drive_url,
    const wchar_t *dest_dir,
    volatile LONG *cancel_flag,
    gdrive_log_fn log_cb,
    gdrive_progress_fn progress_cb,
    void *cb_ctx,
    wchar_t *err_out,
    int err_cap
) {
    char root_id[96];
    if (!extract_folder_id(drive_url, root_id, sizeof(root_id))) {
        swprintf(err_out, err_cap, L"Invalid Google Drive folder URL.");
        return 0;
    }

    HINTERNET hSession = WinHttpOpen(GD_UA, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        swprintf(err_out, err_cap, L"WinHttpOpen failed (err %lu).", GetLastError());
        return 0;
    }
    WinHttpSetTimeouts(hSession, 15000, 15000, 30000, 60000);

    wchar_t msg[512];
    if (log_cb) log_cb(cb_ctx, L"[cdn] Listing Google Drive folder...");

    gd_list_t root = {0};
    if (!list_folder(hSession, root_id, &root, cancel_flag) || root.count == 0) {
        free(root.items);
        WinHttpCloseHandle(hSession);
        swprintf(err_out, err_cap, L"Could not list Google Drive folder (check internet / public link).");
        return 0;
    }

    char lang_id[96] = {0};
    wchar_t base_out[MAX_PATH + 64];
    wcsncpy(base_out, dest_dir, MAX_PATH);
    base_out[MAX_PATH] = L'\0';

    gd_list_t subfolders = {0};
    for (size_t i = 0; i < root.count; i++) {
        if (root.items[i].is_folder && _wcsicmp(root.items[i].name, L"en") == 0) {
            strcpy(lang_id, root.items[i].id);
            swprintf(base_out, sizeof(base_out) / sizeof(wchar_t), L"%ls\\en", dest_dir);
            break;
        }
    }

    if (lang_id[0]) {
        if (log_cb) log_cb(cb_ctx, L"[cdn] Entering 'en' subfolder...");
        list_folder(hSession, lang_id, &subfolders, cancel_flag);
    } else {
        subfolders = root;
        root.items = NULL;
        root.count = 0;
    }
    free(root.items);

    gd_job_list_t jobs = {0};
    for (size_t i = 0; i < subfolders.count; i++) {
        if (!subfolders.items[i].is_folder) continue;
        if (!is_wanted_subfolder(subfolders.items[i].name)) continue;

        gd_list_t files = {0};
        if (list_folder(hSession, subfolders.items[i].id, &files, cancel_flag)) {
            swprintf(msg, sizeof(msg) / sizeof(wchar_t), L"[cdn]   %ls: %u file(s)",
                     subfolders.items[i].name, (unsigned)files.count);
            if (log_cb) log_cb(cb_ctx, msg);

            for (size_t j = 0; j < files.count; j++) {
                if (files.items[j].is_folder) continue;
                /* Skip s_asset-* (short/startup pack): 100% duplicate of asset-*. */
                if (_wcsnicmp(files.items[j].name, L"s_asset-", 8) == 0) continue;
                gd_job_t jb;
                memset(&jb, 0, sizeof(jb));
                strcpy(jb.file_id, files.items[j].id);
                swprintf(jb.rel, sizeof(jb.rel) / sizeof(wchar_t), L"%ls\\%ls",
                         subfolders.items[i].name, files.items[j].name);
                swprintf(jb.dest, sizeof(jb.dest) / sizeof(wchar_t), L"%ls\\%ls\\%ls",
                         base_out, subfolders.items[i].name, files.items[j].name);
                gd_jobs_push(&jobs, &jb);
            }
        }
        free(files.items);
    }
    free(subfolders.items);

    if (jobs.count == 0) {
        free(jobs.items);
        WinHttpCloseHandle(hSession);
        swprintf(err_out, err_cap, L"No matching EN Android CDN archive folders found in Drive link.");
        return 0;
    }

    ensure_dir_recursive(base_out);
    swprintf(msg, sizeof(msg) / sizeof(wchar_t), L"[cdn] Queued %u CDN archive file(s) -> %ls",
             (unsigned)jobs.count, base_out);
    if (log_cb) log_cb(cb_ctx, msg);

    uint64_t total_bytes = 0;
    int ok = 1;
    for (size_t i = 0; i < jobs.count; i++) {
        if (cancel_flag && InterlockedCompareExchange(cancel_flag, 0, 0)) {
            swprintf(err_out, err_cap, L"Cancelled by user.");
            ok = 0;
            break;
        }
        int pct = 600 + (int)((i * 400) / jobs.count);
        wchar_t st[384];
        swprintf(st, sizeof(st) / sizeof(wchar_t), L"CDN [%u/%u] %ls",
                 (unsigned)(i + 1), (unsigned)jobs.count, jobs.items[i].rel);
        if (progress_cb) progress_cb(cb_ctx, pct, st);

        uint64_t sz = 0;
        int skipped = 0;
        int dl_ok = 0;
        for (int attempt = 1; attempt <= 3; attempt++) {
            wchar_t try_err[256] = {0};
            dl_ok = download_drive_file(hSession, jobs.items[i].file_id, jobs.items[i].dest,
                                        cancel_flag, &sz, &skipped, try_err, 256);
            if (dl_ok) break;
            if (cancel_flag && InterlockedCompareExchange(cancel_flag, 0, 0)) {
                wcsncpy(err_out, try_err, err_cap - 1);
                break;
            }
            if (attempt < 3) {
                swprintf(msg, sizeof(msg) / sizeof(wchar_t), L"[cdn] retry %d/3 for %ls: %ls",
                         attempt, jobs.items[i].rel, try_err);
                if (log_cb) log_cb(cb_ctx, msg);
                Sleep(1500 * (DWORD)attempt);
            } else {
                wcsncpy(err_out, try_err, err_cap - 1);
            }
        }
        if (!dl_ok) {
            ok = 0;
            break;
        }
        total_bytes += sz;
        if (!skipped) {
            swprintf(msg, sizeof(msg) / sizeof(wchar_t), L"[cdn] [%u/%u] OK (%.1f MiB): %ls",
                     (unsigned)(i + 1), (unsigned)jobs.count,
                     (double)sz / (1024.0 * 1024.0), jobs.items[i].rel);
            if (log_cb) log_cb(cb_ctx, msg);
        } else if ((i + 1) % 25 == 0 || i + 1 == jobs.count) {
            swprintf(msg, sizeof(msg) / sizeof(wchar_t), L"[cdn] [%u/%u] skipped existing files...",
                     (unsigned)(i + 1), (unsigned)jobs.count);
            if (log_cb) log_cb(cb_ctx, msg);
        }
    }

    if (ok) {
        swprintf(msg, sizeof(msg) / sizeof(wchar_t),
                 L"[cdn] Done! %u file(s) ready (%.2f GiB) in %ls",
                 (unsigned)jobs.count, (double)total_bytes / (1024.0 * 1024.0 * 1024.0), base_out);
        if (log_cb) log_cb(cb_ctx, msg);
    }

    free(jobs.items);
    WinHttpCloseHandle(hSession);
    return ok;
}
