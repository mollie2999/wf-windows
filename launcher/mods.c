#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shellapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "miniz.h"
#include "mods.h"
#include "theme.h"

#define IDC_MOD_LIST     201
#define IDC_MOD_ADD      202
#define IDC_MOD_REMOVE   203
#define IDC_MOD_UP       204
#define IDC_MOD_DOWN     205
#define IDC_MOD_OPEN     206
#define IDC_MOD_VANILLA  207
#define IDC_MOD_STATUS   208
#define IDC_MOD_APPLY    209
#define IDC_MOD_TITLE    210
#define IDC_MOD_DESC     211
#define IDC_MOD_HINT     212

typedef struct {
    wchar_t name[260];
    int enabled;
    uint64_t size;
    FILETIME mtime;
    uint32_t asset_count;
} mod_entry_t;

typedef struct {
    mod_entry_t *items;
    size_t count;
    size_t cap;
} mod_list_t;

typedef struct {
    char **keys;
    size_t cap;
    size_t count;
} str_set_t;

typedef struct {
    HANDLE handle;
    mz_uint64 file_size;
} mod_zip_read_ctx_t;

typedef struct {
    HANDLE handle;
    int write_failed;
    DWORD last_error;
} mod_zip_write_ctx_t;

typedef struct {
    wchar_t *applied_sig;
    wchar_t *applied_dir;
    wchar_t *applied_base;
} mod_meta_t;

typedef struct {
    int portable_cdn;
    int dpi;
    int w;
    int h;
    int list_x, list_y, list_w, list_h;
    int card_x, card_y, card_w, card_h;
    int bar_x, bar_y, bar_w, bar_h;
    mod_list_t list;
    HWND hPanel;
    HWND hList;
    HWND hStatus;
    HWND hRemove;
    HWND hUp;
    HWND hDown;
    HWND hVanilla;
    HWND hApply;
    HFONT font;
    HFONT fontBold;
    HFONT fontSmall;
    HFONT fontTitle;
    HBRUSH hBgBrush;
    HBRUSH hCardBrush;
    int loading_list;
    int assets_loaded;
    int needs_apply;
    mods_change_cb_t on_change;
    void *userdata;
} mod_panel_ctx_t;

static wchar_t g_exe_dir[MAX_PATH];
static wchar_t g_mods_dir[MAX_PATH + 32];
static wchar_t g_cfg_path[MAX_PATH + 64];
static wchar_t g_bak_dir[MAX_PATH + 64];
static wchar_t g_bak_files[MAX_PATH + 80];
static wchar_t g_bak_manifest[MAX_PATH + 96];

static const char *const g_prod_buckets[] = {
    "upload",
    "medium_upload",
    "small_upload",
    "android_upload",
    "android_medium_upload",
    "android_small_upload",
    "ios_upload",
    "ios_medium_upload",
    "ios_small_upload",
    "bundle",
    "medium_bundle",
    "small_bundle",
};
#define NUM_PROD_BUCKETS ((int)(sizeof(g_prod_buckets) / sizeof(g_prod_buckets[0])))

static char *wide_to_utf8_dup(const wchar_t *ws) {
    if (!ws) return NULL;
    int need = WideCharToMultiByte(CP_UTF8, 0, ws, -1, NULL, 0, NULL, NULL);
    if (need <= 0) return NULL;
    char *s = (char *)malloc((size_t)need);
    if (!s) return NULL;
    if (WideCharToMultiByte(CP_UTF8, 0, ws, -1, s, need, NULL, NULL) <= 0) {
        free(s);
        return NULL;
    }
    return s;
}

static wchar_t *utf8_to_wide_dup(const char *s) {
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

static wchar_t *wcsdup_s(const wchar_t *s) {
    if (!s) s = L"";
    size_t n = wcslen(s) + 1;
    wchar_t *c = (wchar_t *)malloc(n * sizeof(wchar_t));
    if (c) memcpy(c, s, n * sizeof(wchar_t));
    return c;
}

static char *strdup_s(const char *s) {
    if (!s) s = "";
    size_t n = strlen(s) + 1;
    char *c = (char *)malloc(n);
    if (c) memcpy(c, s, n);
    return c;
}

static int file_exists_w(const wchar_t *path) {
    DWORD a = GetFileAttributesW(path);
    return (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY));
}

static int dir_exists_w(const wchar_t *path) {
    DWORD a = GetFileAttributesW(path);
    return (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY));
}

static int ensure_dir_recursive_w(const wchar_t *dir) {
    if (!dir || !dir[0]) return 0;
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
                    if (err != ERROR_ALREADY_EXISTS && !dir_exists_w(buf)) {
                        free(buf);
                        return 0;
                    }
                }
            }
            buf[i] = saved;
        }
    }

    int ok = dir_exists_w(buf);
    free(buf);
    return ok;
}

static int ensure_parent_dir_w(const wchar_t *file_path) {
    wchar_t *copy = wcsdup_s(file_path);
    if (!copy) return 0;
    wchar_t *sep = wcsrchr(copy, L'\\');
    int ok = 1;
    if (sep && sep != copy) {
        *sep = L'\0';
        ok = ensure_dir_recursive_w(copy);
    }
    free(copy);
    return ok;
}

static void delete_tree_w(const wchar_t *path) {
    if (!dir_exists_w(path)) return;
    size_t plen = wcslen(path);
    wchar_t *pat = (wchar_t *)malloc((plen + 4) * sizeof(wchar_t));
    if (!pat) return;
    swprintf(pat, plen + 4, L"%ls\\*", path);

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    free(pat);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            size_t clen = plen + 2 + wcslen(fd.cFileName);
            wchar_t *child = (wchar_t *)malloc(clen * sizeof(wchar_t));
            if (!child) continue;
            swprintf(child, clen, L"%ls\\%ls", path, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                delete_tree_w(child);
            } else {
                SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(child);
            }
            free(child);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(path);
}

static int read_file_all_utf8(const wchar_t *path, char **out_buf, size_t *out_len) {
    *out_buf = NULL;
    if (out_len) *out_len = 0;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > 64 * 1024 * 1024) {
        CloseHandle(h);
        return 0;
    }
    char *buf = (char *)malloc((size_t)sz.QuadPart + 1);
    if (!buf) { CloseHandle(h); return 0; }
    size_t got = 0;
    while (got < (size_t)sz.QuadPart) {
        DWORD chunk = ((size_t)sz.QuadPart - got > 0x4000000u) ? 0x4000000u : (DWORD)((size_t)sz.QuadPart - got);
        DWORD nr = 0;
        if (!ReadFile(h, buf + got, chunk, &nr, NULL) || nr == 0) break;
        got += nr;
    }
    CloseHandle(h);
    buf[got] = '\0';
    *out_buf = buf;
    if (out_len) *out_len = got;
    return 1;
}

static int write_file_all_utf8(const wchar_t *path, const char *data, size_t len) {
    if (!ensure_parent_dir_w(path)) return 0;
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    size_t put = 0;
    int ok = 1;
    while (put < len) {
        DWORD chunk = (len - put > 0x4000000u) ? 0x4000000u : (DWORD)(len - put);
        DWORD nw = 0;
        if (!WriteFile(h, data + put, chunk, &nw, NULL) || nw != chunk) {
            ok = 0;
            break;
        }
        put += nw;
    }
    CloseHandle(h);
    return ok;
}

static wchar_t *join_path_w(const wchar_t *base, const wchar_t *rel) {
    size_t bl = wcslen(base), rl = wcslen(rel);
    wchar_t *out = (wchar_t *)malloc((bl + rl + 2) * sizeof(wchar_t));
    if (!out) return NULL;
    swprintf(out, bl + rl + 2, L"%ls\\%ls", base, rel);
    return out;
}

static uint64_t fnv1a_update(uint64_t h, const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static int is_bucket_name(const char *seg, size_t len) {
    for (int i = 0; i < NUM_PROD_BUCKETS; i++) {
        if (strlen(g_prod_buckets[i]) == len && _strnicmp(seg, g_prod_buckets[i], len) == 0) {
            return 1;
        }
    }
    return 0;
}

/* Normalizes a zip entry name to a safe relative path under download_dir:
 *   production/upload/2d/5cb...         -> production\upload\2d\5cb...
 *   MyMod/production/upload/2d/5cb...   -> production\upload\2d\5cb...
 *   upload/2d/5cb...                    -> production\upload\2d\5cb...
 *   MyMod/upload/2d/5cb...              -> production\upload\2d\5cb...
 * Rejects directory entries, traversal (".."), drive letters, macOS metadata, and non-mod files.
 */
static int normalize_mod_zip_entry(const char *raw_name, char *out, size_t cap) {
    if (!raw_name || !out || cap < 16) return 0;
    size_t rlen = strlen(raw_name);
    if (rlen == 0 || raw_name[rlen - 1] == '/' || raw_name[rlen - 1] == '\\') return 0;
    if (raw_name[0] == '/' || raw_name[0] == '\\') return 0;

    const char *segs[64];
    size_t seglens[64];
    int nsegs = 0;

    const char *p = raw_name;
    while (*p) {
        while (*p == '/' || *p == '\\') p++;
        if (!*p) break;
        const char *st = p;
        while (*p && *p != '/' && *p != '\\') {
            unsigned char ch = (unsigned char)*p;
            if (ch < 0x20 || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
                return 0;
            }
            p++;
        }
        size_t sl = (size_t)(p - st);
        if (sl == 1 && st[0] == '.') continue;
        if (sl == 2 && st[0] == '.' && st[1] == '.') return 0;
        if (nsegs == 0 && sl == 8 && _strnicmp(st, "__MACOSX", 8) == 0) return 0;
        if (nsegs >= 64) return 0;
        segs[nsegs] = st;
        seglens[nsegs] = sl;
        nsegs++;
    }
    if (nsegs < 2) return 0;

    /* Ignore macOS/Windows junk files */
    if ((seglens[nsegs - 1] == 9 && _strnicmp(segs[nsegs - 1], ".DS_Store", 9) == 0) ||
        (seglens[nsegs - 1] == 9 && _strnicmp(segs[nsegs - 1], "Thumbs.db", 9) == 0)) {
        return 0;
    }

    int start_idx = -1;
    int need_prod_prefix = 0;

    for (int i = 0; i < nsegs - 1; i++) {
        if (seglens[i] == 10 && _strnicmp(segs[i], "production", 10) == 0) {
            if (i + 2 < nsegs) {
                start_idx = i;
                need_prod_prefix = 0;
            }
            break;
        }
    }

    if (start_idx < 0) {
        if (nsegs >= 3 && is_bucket_name(segs[0], seglens[0])) {
            start_idx = 0;
            need_prod_prefix = 1;
        } else if (nsegs >= 4 && is_bucket_name(segs[1], seglens[1])) {
            start_idx = 1;
            need_prod_prefix = 1;
        } else {
            return 0;
        }
    }

    size_t pos = 0;
    if (need_prod_prefix) {
        const char *pfx = "production\\";
        size_t plen = strlen(pfx);
        if (pos + plen >= cap) return 0;
        memcpy(out + pos, pfx, plen);
        pos += plen;
    }

    for (int i = start_idx; i < nsegs; i++) {
        if (i > start_idx) {
            if (pos + 1 >= cap) return 0;
            out[pos++] = '\\';
        }
        if (pos + seglens[i] >= cap) return 0;
        memcpy(out + pos, segs[i], seglens[i]);
        pos += seglens[i];
    }
    out[pos] = '\0';
    return 1;
}

static size_t mod_zip_read(void *opaque, mz_uint64 file_ofs, void *buf, size_t n) {
    mod_zip_read_ctx_t *ctx = (mod_zip_read_ctx_t *)opaque;
    if (!ctx || ctx->handle == INVALID_HANDLE_VALUE || !buf) return 0;
    if (file_ofs >= ctx->file_size) return 0;
    mz_uint64 avail = ctx->file_size - file_ofs;
    if ((mz_uint64)n > avail) n = (size_t)avail;
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)file_ofs;
    if (!SetFilePointerEx(ctx->handle, li, NULL, FILE_BEGIN)) return 0;
    size_t total = 0;
    uint8_t *dst = (uint8_t *)buf;
    while (total < n) {
        DWORD chunk = (n - total > 0x4000000u) ? 0x4000000u : (DWORD)(n - total);
        DWORD got = 0;
        if (!ReadFile(ctx->handle, dst + total, chunk, &got, NULL) || got == 0) break;
        total += got;
    }
    return total;
}

static size_t mod_zip_write(void *opaque, mz_uint64 file_ofs, const void *buf, size_t n) {
    (void)file_ofs;
    mod_zip_write_ctx_t *ctx = (mod_zip_write_ctx_t *)opaque;
    if (!ctx || ctx->handle == INVALID_HANDLE_VALUE) return 0;
    size_t total = 0;
    const uint8_t *src = (const uint8_t *)buf;
    while (total < n) {
        DWORD chunk = (n - total > 0x4000000u) ? 0x4000000u : (DWORD)(n - total);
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

static int inspect_mod_zip(const wchar_t *zip_path, uint32_t *out_asset_count, wchar_t *out_err, size_t err_cap) {
    if (out_asset_count) *out_asset_count = 0;
    HANDLE h = CreateFileW(zip_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        if (out_err) swprintf(out_err, err_cap, L"Cannot open zip file (error %lu).", (unsigned long)GetLastError());
        return 0;
    }
    LARGE_INTEGER fsz;
    if (!GetFileSizeEx(h, &fsz) || fsz.QuadPart <= 0) {
        CloseHandle(h);
        if (out_err) swprintf(out_err, err_cap, L"Zip file is empty or unreadable.");
        return 0;
    }

    mod_zip_read_ctx_t rctx = { h, (mz_uint64)fsz.QuadPart };
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    zip.m_pRead = mod_zip_read;
    zip.m_pIO_opaque = &rctx;
    if (!mz_zip_reader_init(&zip, rctx.file_size, 0)) {
        mz_zip_error ze = mz_zip_get_last_error(&zip);
        CloseHandle(h);
        if (out_err) {
            wchar_t *ew = utf8_to_wide_dup(mz_zip_get_error_string(ze));
            swprintf(out_err, err_cap, L"Not a valid zip archive: %ls", ew ? ew : L"invalid format");
            free(ew);
        }
        return 0;
    }

    mz_uint num = mz_zip_reader_get_num_files(&zip);
    uint32_t valid = 0;
    for (mz_uint i = 0; i < num; i++) {
        if (mz_zip_reader_is_file_a_directory(&zip, i)) continue;
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
        char norm[1024];
        if (normalize_mod_zip_entry(st.m_filename, norm, sizeof(norm))) {
            valid++;
        }
    }
    mz_zip_reader_end(&zip);
    CloseHandle(h);

    if (out_asset_count) *out_asset_count = valid;
    if (valid == 0) {
        if (out_err) {
            swprintf(out_err, err_cap,
                     L"No Starpoint mod assets found inside this zip.\n\n"
                     L"Expected layout (from wfax pack):\n"
                     L"  production/upload/<2hex>/<hash>\n"
                     L"  (or medium_upload/, android_upload/, etc.)");
        }
        return 0;
    }
    return 1;
}

static void str_set_free(str_set_t *s) {
    if (!s) return;
    if (s->keys) {
        for (size_t i = 0; i < s->cap; i++) free(s->keys[i]);
        free(s->keys);
    }
    s->keys = NULL;
    s->cap = 0;
    s->count = 0;
}

static uint64_t hash_ci(const char *s) {
    uint64_t h = 14695981039346656037ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = (*p >= 'A' && *p <= 'Z') ? (unsigned char)(*p + 32) : *p;
        h ^= (uint64_t)c;
        h *= 1099511628211ULL;
    }
    return h;
}

static int str_set_insert(str_set_t *s, const char *key) {
    if (s->cap == 0 || (s->count + 1) * 2 >= s->cap) {
        size_t new_cap = s->cap ? s->cap * 2 : 64;
        char **new_keys = (char **)calloc(new_cap, sizeof(char *));
        if (!new_keys) return -1;
        for (size_t i = 0; i < s->cap; i++) {
            if (s->keys[i]) {
                size_t idx = (size_t)(hash_ci(s->keys[i]) & (new_cap - 1));
                while (new_keys[idx]) idx = (idx + 1) & (new_cap - 1);
                new_keys[idx] = s->keys[i];
            }
        }
        free(s->keys);
        s->keys = new_keys;
        s->cap = new_cap;
    }
    size_t idx = (size_t)(hash_ci(key) & (s->cap - 1));
    while (s->keys[idx]) {
        if (_stricmp(s->keys[idx], key) == 0) return 0; /* already present */
        idx = (idx + 1) & (s->cap - 1);
    }
    s->keys[idx] = strdup_s(key);
    s->count++;
    return 1;
}

static void mod_list_free(mod_list_t *l) {
    free(l->items);
    l->items = NULL;
    l->count = 0;
    l->cap = 0;
}

static void mod_list_push(mod_list_t *l, const mod_entry_t *e) {
    if (l->count == l->cap) {
        size_t nc = l->cap ? l->cap * 2 : 16;
        mod_entry_t *ni = (mod_entry_t *)realloc(l->items, nc * sizeof(mod_entry_t));
        if (!ni) return;
        l->items = ni;
        l->cap = nc;
    }
    l->items[l->count++] = *e;
}

static void mod_meta_free(mod_meta_t *m) {
    free(m->applied_sig); m->applied_sig = NULL;
    free(m->applied_dir); m->applied_dir = NULL;
    free(m->applied_base); m->applied_base = NULL;
}

static void resolve_download_dir(int portable_cdn, wchar_t *out, size_t cap) {
    if (portable_cdn) {
        swprintf(out, cap, L"%ls\\asset_download\\production---latest\\download", g_exe_dir);
        return;
    }
    wchar_t appdata[MAX_PATH] = {0};
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata) == S_OK && appdata[0]) {
        swprintf(out, cap, L"%ls\\com.kakaogames.wdfp\\Local Store\\asset_download\\production---latest\\download", appdata);
    } else {
        swprintf(out, cap, L"%ls\\asset_download\\production---latest\\download", g_exe_dir);
    }
}

/* bundle.zip is always extracted to %APPDATA%: portable mode only links asset_download. */
static void resolve_asset_dir(wchar_t *out, size_t cap) {
    wchar_t appdata[MAX_PATH] = {0};
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata) == S_OK && appdata[0]) {
        swprintf(out, cap, L"%ls\\com.kakaogames.wdfp\\Local Store\\asset", appdata);
    } else {
        swprintf(out, cap, L"%ls\\asset", g_exe_dir);
    }
}

static int is_bundle_rel_w(const wchar_t *rel) {
    if (!rel) return 0;
    return (_wcsnicmp(rel, L"production\\bundle\\", 18) == 0 ||
            _wcsnicmp(rel, L"production\\medium_bundle\\", 25) == 0 ||
            _wcsnicmp(rel, L"production\\small_bundle\\", 24) == 0);
}

void mods_read_base_version(const wchar_t *download_dir, wchar_t *out, size_t cap) {
    out[0] = L'\0';
    size_t dl = wcslen(download_dir);
    wchar_t *info_path = (wchar_t *)malloc((dl + 32) * sizeof(wchar_t));
    if (!info_path) return;
    swprintf(info_path, dl + 32, L"%ls\\..\\info.json", download_dir);
    char *buf = NULL;
    if (read_file_all_utf8(info_path, &buf, NULL) && buf) {
        const char *k = strstr(buf, "\"version\"");
        if (k) {
            const char *colon = strchr(k + 9, ':');
            const char *q1 = colon ? strchr(colon + 1, '"') : NULL;
            const char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            if (q1 && q2 && q2 > q1 + 1 && (size_t)(q2 - q1 - 1) < 128) {
                char ver[128];
                size_t vl = (size_t)(q2 - q1 - 1);
                memcpy(ver, q1 + 1, vl);
                ver[vl] = '\0';
                wchar_t *vw = utf8_to_wide_dup(ver);
                if (vw) {
                    wcsncpy(out, vw, cap - 1);
                    out[cap - 1] = L'\0';
                    free(vw);
                }
            }
        }
        free(buf);
    }
    free(info_path);
}

static void load_mods_state(mod_list_t *list, mod_meta_t *meta, int count_assets) {
    if (list) memset(list, 0, sizeof(*list));
    if (meta) memset(meta, 0, sizeof(*meta));

    /* 1. Read saved order, enabled flags, and applied metadata from mods.cfg */
    char *cfg = NULL;
    if (read_file_all_utf8(g_cfg_path, &cfg, NULL) && cfg) {
        char *line = cfg;
        while (*line) {
            char *eol = strpbrk(line, "\r\n");
            if (eol) *eol = '\0';
            if (line[0] != '\0' && line[0] != '#') {
                if (strncmp(line, "applied_sig=", 12) == 0) {
                    if (meta) { free(meta->applied_sig); meta->applied_sig = utf8_to_wide_dup(line + 12); }
                } else if (strncmp(line, "applied_dir=", 12) == 0) {
                    if (meta) { free(meta->applied_dir); meta->applied_dir = utf8_to_wide_dup(line + 12); }
                } else if (strncmp(line, "applied_base=", 13) == 0) {
                    if (meta) { free(meta->applied_base); meta->applied_base = utf8_to_wide_dup(line + 13); }
                } else if (list && (line[0] == '0' || line[0] == '1') && line[1] == '|') {
                    wchar_t *name_w = utf8_to_wide_dup(line + 2);
                    if (name_w && name_w[0] && wcslen(name_w) < 260) {
                        wchar_t *zp = join_path_w(g_mods_dir, name_w);
                        WIN32_FILE_ATTRIBUTE_DATA fad;
                        if (zp && GetFileAttributesExW(zp, GetFileExInfoStandard, &fad) &&
                            !(fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                            mod_entry_t e;
                            memset(&e, 0, sizeof(e));
                            wcsncpy(e.name, name_w, 259);
                            e.enabled = (line[0] == '1');
                            e.size = ((uint64_t)fad.nFileSizeHigh << 32) | (uint64_t)fad.nFileSizeLow;
                            e.mtime = fad.ftLastWriteTime;
                            if (count_assets) inspect_mod_zip(zp, &e.asset_count, NULL, 0);
                            mod_list_push(list, &e);
                        }
                        free(zp);
                    }
                    free(name_w);
                }
            }
            if (!eol) break;
            line = eol + 1;
            while (*line == '\r' || *line == '\n') line++;
        }
        free(cfg);
    }

    if (!list) return;

    /* 2. Discover any new *.zip files placed directly into mods\ (enabled by default). */
    wchar_t pat[MAX_PATH + 48];
    swprintf(pat, sizeof(pat) / sizeof(wchar_t), L"%ls\\*.zip", g_mods_dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (fd.cFileName[0] == L'.') continue;
            int found = 0;
            for (size_t i = 0; i < list->count; i++) {
                if (_wcsicmp(list->items[i].name, fd.cFileName) == 0) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                mod_entry_t e;
                memset(&e, 0, sizeof(e));
                wcsncpy(e.name, fd.cFileName, 259);
                e.enabled = 1;
                e.size = ((uint64_t)fd.nFileSizeHigh << 32) | (uint64_t)fd.nFileSizeLow;
                e.mtime = fd.ftLastWriteTime;
                if (count_assets) {
                    wchar_t *zp = join_path_w(g_mods_dir, e.name);
                    if (zp) {
                        inspect_mod_zip(zp, &e.asset_count, NULL, 0);
                        free(zp);
                    }
                }
                mod_list_push(list, &e);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

static int save_mods_state(const mod_list_t *list, const mod_meta_t *meta) {
    ensure_dir_recursive_w(g_mods_dir);
    size_t cap = 512 + (list ? list->count * 512 : 0);
    char *buf = (char *)malloc(cap);
    if (!buf) return 0;
    size_t len = 0;

    len += (size_t)snprintf(buf + len, cap - len,
                            "# World Flipper Launcher mod order (top = first, bottom = highest priority)\n");
    if (meta && meta->applied_sig && meta->applied_sig[0]) {
        char *s = wide_to_utf8_dup(meta->applied_sig);
        if (s) { len += (size_t)snprintf(buf + len, cap - len, "applied_sig=%s\n", s); free(s); }
    }
    if (meta && meta->applied_dir && meta->applied_dir[0]) {
        char *s = wide_to_utf8_dup(meta->applied_dir);
        if (s) { len += (size_t)snprintf(buf + len, cap - len, "applied_dir=%s\n", s); free(s); }
    }
    if (meta && meta->applied_base && meta->applied_base[0]) {
        char *s = wide_to_utf8_dup(meta->applied_base);
        if (s) { len += (size_t)snprintf(buf + len, cap - len, "applied_base=%s\n", s); free(s); }
    }
    if (list) {
        for (size_t i = 0; i < list->count; i++) {
            char *n = wide_to_utf8_dup(list->items[i].name);
            if (!n) continue;
            size_t need = strlen(n) + 8;
            if (len + need >= cap) {
                cap = (cap + need) * 2;
                char *nb = (char *)realloc(buf, cap);
                if (!nb) { free(n); free(buf); return 0; }
                buf = nb;
            }
            len += (size_t)snprintf(buf + len, cap - len, "%d|%s\n", list->items[i].enabled ? 1 : 0, n);
            free(n);
        }
    }
    int ok = write_file_all_utf8(g_cfg_path, buf, len);
    free(buf);
    return ok;
}

static void compute_target_sig(const mod_list_t *list, const wchar_t *download_dir, const wchar_t *base_ver, wchar_t *out, size_t cap) {
    uint64_t h = 14695981039346656037ULL;
    char *du = wide_to_utf8_dup(download_dir);
    if (du) { h = fnv1a_update(h, du, strlen(du)); free(du); }
    h = fnv1a_update(h, "\n", 1);
    char *bu = wide_to_utf8_dup(base_ver);
    if (bu) { h = fnv1a_update(h, bu, strlen(bu)); free(bu); }
    h = fnv1a_update(h, "\n", 1);
    int enabled_count = 0;
    for (size_t i = 0; i < list->count; i++) {
        if (!list->items[i].enabled) continue;
        enabled_count++;
        char *nu = wide_to_utf8_dup(list->items[i].name);
        if (nu) { h = fnv1a_update(h, nu, strlen(nu)); free(nu); }
        h = fnv1a_update(h, &list->items[i].size, sizeof(list->items[i].size));
        h = fnv1a_update(h, &list->items[i].mtime, sizeof(list->items[i].mtime));
        h = fnv1a_update(h, "|", 1);
    }
    if (enabled_count == 0) {
        swprintf(out, cap, L"none");
    } else {
        swprintf(out, cap, L"%016llx", (unsigned long long)h);
    }
}

/* Was `path` written more than a minute after mods were applied, i.e. by a game update? */
static int updated_since_apply(const wchar_t *path) {
    WIN32_FILE_ATTRIBUTE_DATA f, m;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &f) ||
        !GetFileAttributesExW(g_bak_manifest, GetFileExInfoStandard, &m)) return 0;
    uint64_t ft = (uint64_t)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime;
    uint64_t mt = (uint64_t)m.ftLastWriteTime.dwHighDateTime << 32 | m.ftLastWriteTime.dwLowDateTime;
    return ft > mt + 600000000ULL;
}

/* keep_updated: the game data changed since; leave files the update replaced alone. */
static void restore_backup_files(const wchar_t *target_dir, const wchar_t *asset_dir, int keep_updated) {
    char *manifest = NULL;
    /* Older launchers put bundle files next to the exe in portable mode; undo them there. */
    wchar_t old_asset[MAX_PATH + 16];
    swprintf(old_asset, sizeof(old_asset) / sizeof(wchar_t), L"%ls\\asset", g_exe_dir);
    size_t exe_len = wcslen(g_exe_dir);
    int in_exe_dir = target_dir && _wcsnicmp(target_dir, g_exe_dir, exe_len) == 0 && target_dir[exe_len] == L'\\';
    if (read_file_all_utf8(g_bak_manifest, &manifest, NULL) && manifest && target_dir) {
        if (in_exe_dir && strncmp(manifest, "ASSET|", 6) != 0) asset_dir = old_asset;
        char *line = manifest;
        while (*line) {
            char *eol = strpbrk(line, "\r\n");
            if (eol) *eol = '\0';
            if (strncmp(line, "BAK|", 4) == 0 && line[4]) {
                wchar_t *rel_w = utf8_to_wide_dup(line + 4);
                if (rel_w) {
                    const wchar_t *base = (asset_dir && is_bundle_rel_w(rel_w)) ? asset_dir : target_dir;
                    if (dir_exists_w(base)) {
                        wchar_t *src = join_path_w(g_bak_files, rel_w);
                        wchar_t *dst = join_path_w(base, rel_w);
                        if (src && dst && file_exists_w(src) && !(keep_updated && updated_since_apply(dst))) {
                            ensure_parent_dir_w(dst);
                            SetFileAttributesW(dst, FILE_ATTRIBUTE_NORMAL);
                            CopyFileW(src, dst, FALSE);
                        }
                        free(src);
                        free(dst);
                    }
                    free(rel_w);
                }
            } else if (strncmp(line, "NEW|", 4) == 0 && line[4]) {
                wchar_t *rel_w = utf8_to_wide_dup(line + 4);
                if (rel_w) {
                    const wchar_t *base = (asset_dir && is_bundle_rel_w(rel_w)) ? asset_dir : target_dir;
                    if (dir_exists_w(base)) {
                        wchar_t *dst = join_path_w(base, rel_w);
                        if (dst && file_exists_w(dst) && !(keep_updated && updated_since_apply(dst))) {
                            SetFileAttributesW(dst, FILE_ATTRIBUTE_NORMAL);
                            DeleteFileW(dst);
                        }
                        free(dst);
                    }
                    free(rel_w);
                }
            }
            if (!eol) break;
            line = eol + 1;
            while (*line == '\r' || *line == '\n') line++;
        }
    }
    free(manifest);
    delete_tree_w(g_bak_dir);
}

static void append_manifest_line(HANDLE hManifest, const char *kind, const char *rel_utf8) {
    if (hManifest == INVALID_HANDLE_VALUE) return;
    char line[1100];
    int n = snprintf(line, sizeof(line), "%s|%s\r\n", kind, rel_utf8);
    if (n > 0 && n < (int)sizeof(line)) {
        DWORD nw = 0;
        WriteFile(hManifest, line, (DWORD)n, &nw, NULL);
    }
}

static int extract_mod_zip_with_backup(
    const wchar_t *zip_path,
    const wchar_t *download_dir,
    const wchar_t *asset_dir,
    str_set_t *backed_up,
    HANDLE hManifest,
    wchar_t *out_err,
    size_t err_cap
) {
    HANDLE hZip = CreateFileW(zip_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hZip == INVALID_HANDLE_VALUE) {
        swprintf(out_err, err_cap, L"Failed to open mod archive (error %lu).", (unsigned long)GetLastError());
        return 0;
    }
    LARGE_INTEGER fsz;
    if (!GetFileSizeEx(hZip, &fsz) || fsz.QuadPart <= 0) {
        CloseHandle(hZip);
        swprintf(out_err, err_cap, L"Mod archive is empty or unreadable.");
        return 0;
    }

    mod_zip_read_ctx_t rctx = { hZip, (mz_uint64)fsz.QuadPart };
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    zip.m_pRead = mod_zip_read;
    zip.m_pIO_opaque = &rctx;
    if (!mz_zip_reader_init(&zip, rctx.file_size, 0)) {
        CloseHandle(hZip);
        swprintf(out_err, err_cap, L"Failed to parse mod zip archive.");
        return 0;
    }

    int ok = 1;
    mz_uint num = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < num; i++) {
        if (mz_zip_reader_is_file_a_directory(&zip, i)) continue;
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;

        char rel_norm[1024];
        if (!normalize_mod_zip_entry(st.m_filename, rel_norm, sizeof(rel_norm))) continue;

        wchar_t *rel_w = utf8_to_wide_dup(rel_norm);
        if (!rel_w) continue;
        const wchar_t *target_base = (asset_dir && is_bundle_rel_w(rel_w)) ? asset_dir : download_dir;
        wchar_t *dst = join_path_w(target_base, rel_w);
        if (!dst) { free(rel_w); ok = 0; swprintf(out_err, err_cap, L"Out of memory."); break; }

        int ins = str_set_insert(backed_up, rel_norm);
        if (ins < 0) { free(dst); free(rel_w); ok = 0; swprintf(out_err, err_cap, L"Out of memory."); break; }
        if (ins == 1) {
            if (file_exists_w(dst)) {
                wchar_t *bak_dst = join_path_w(g_bak_files, rel_w);
                if (!bak_dst || !ensure_parent_dir_w(bak_dst) || !CopyFileW(dst, bak_dst, FALSE)) {
                    free(bak_dst); free(dst); free(rel_w);
                    ok = 0;
                    swprintf(out_err, err_cap, L"Failed to back up original asset before applying mod.");
                    break;
                }
                free(bak_dst);
                append_manifest_line(hManifest, "BAK", rel_norm);
            } else {
                append_manifest_line(hManifest, "NEW", rel_norm);
            }
        }
        free(rel_w);

        if (!ensure_parent_dir_w(dst)) {
            free(dst);
            ok = 0;
            swprintf(out_err, err_cap, L"Failed to create target directory in game data.");
            break;
        }
        SetFileAttributesW(dst, FILE_ATTRIBUTE_NORMAL);
        HANDLE hOut = CreateFileW(dst, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hOut == INVALID_HANDLE_VALUE) {
            DWORD e = GetLastError();
            free(dst);
            ok = 0;
            swprintf(out_err, err_cap, L"Failed writing modded file (error %lu). Is World Flipper running?", (unsigned long)e);
            break;
        }

        mod_zip_write_ctx_t wctx = { hOut, 0, 0 };
        mz_bool ext = mz_zip_reader_extract_to_callback(&zip, i, mod_zip_write, &wctx, 0);
        CloseHandle(hOut);
        if (!ext) {
            free(dst);
            ok = 0;
            swprintf(out_err, err_cap, L"Failed extracting entry from mod zip (error %lu).", (unsigned long)wctx.last_error);
            break;
        }
        free(dst);
    }

    mz_zip_reader_end(&zip);
    CloseHandle(hZip);
    return ok;
}

void mods_init(const wchar_t *exe_dir) {
    wcsncpy(g_exe_dir, exe_dir, MAX_PATH - 1);
    g_exe_dir[MAX_PATH - 1] = L'\0';
    swprintf(g_mods_dir, sizeof(g_mods_dir) / sizeof(wchar_t), L"%ls\\mods", g_exe_dir);
    swprintf(g_cfg_path, sizeof(g_cfg_path) / sizeof(wchar_t), L"%ls\\mods.cfg", g_mods_dir);
    swprintf(g_bak_dir, sizeof(g_bak_dir) / sizeof(wchar_t), L"%ls\\.backup", g_mods_dir);
    swprintf(g_bak_files, sizeof(g_bak_files) / sizeof(wchar_t), L"%ls\\files", g_bak_dir);
    swprintf(g_bak_manifest, sizeof(g_bak_manifest) / sizeof(wchar_t), L"%ls\\manifest.txt", g_bak_dir);
}

int mods_apply_if_needed(int portable_cdn, wchar_t *out_err, size_t err_cap, int *out_deferred) {
    if (out_err && err_cap) out_err[0] = L'\0';
    if (out_deferred) *out_deferred = 0;

    mod_list_t list;
    mod_meta_t meta;
    load_mods_state(&list, &meta, 0);

    wchar_t download_dir[MAX_PATH + 128];
    resolve_download_dir(portable_cdn, download_dir, sizeof(download_dir) / sizeof(wchar_t));
    wchar_t asset_dir[MAX_PATH + 128];
    resolve_asset_dir(asset_dir, sizeof(asset_dir) / sizeof(wchar_t));
    wchar_t prod_dir[MAX_PATH + 160];
    swprintf(prod_dir, sizeof(prod_dir) / sizeof(wchar_t), L"%ls\\production", download_dir);

    wchar_t base_ver[128];
    mods_read_base_version(download_dir, base_ver, sizeof(base_ver) / sizeof(wchar_t));

    int enabled_count = 0;
    for (size_t i = 0; i < list.count; i++) {
        if (list.items[i].enabled) enabled_count++;
    }

    int has_backup = file_exists_w(g_bak_manifest);
    if (enabled_count == 0 && !has_backup) {
        mod_list_free(&list);
        mod_meta_free(&meta);
        return 1;
    }

    wchar_t target_sig[64];
    compute_target_sig(&list, download_dir, base_ver, target_sig, sizeof(target_sig) / sizeof(wchar_t));

    if (meta.applied_sig && wcscmp(meta.applied_sig, target_sig) == 0 &&
        meta.applied_dir && _wcsicmp(meta.applied_dir, download_dir) == 0 &&
        (enabled_count == 0 || has_backup)) {
        mod_list_free(&list);
        mod_meta_free(&meta);
        return 1;
    }

    /* Restore previously modified files before re-applying. */
    if (has_backup) {
        int same_dir = (meta.applied_dir && _wcsicmp(meta.applied_dir, download_dir) == 0);
        int same_base = (!base_ver[0] || !meta.applied_base || !meta.applied_base[0] ||
                         wcscmp(meta.applied_base, base_ver) == 0);
        restore_backup_files(same_dir ? download_dir : meta.applied_dir, asset_dir, !same_base);
    }

    if (enabled_count == 0) {
        free(meta.applied_sig); meta.applied_sig = wcsdup_s(L"none");
        free(meta.applied_dir); meta.applied_dir = wcsdup_s(download_dir);
        free(meta.applied_base); meta.applied_base = wcsdup_s(base_ver);
        save_mods_state(&list, &meta);
        mod_list_free(&list);
        mod_meta_free(&meta);
        return 1;
    }

    if (!dir_exists_w(prod_dir)) {
        if (out_deferred) *out_deferred = 1;
        free(meta.applied_sig); meta.applied_sig = wcsdup_s(L"pending");
        free(meta.applied_dir); meta.applied_dir = wcsdup_s(download_dir);
        free(meta.applied_base); meta.applied_base = wcsdup_s(base_ver);
        save_mods_state(&list, &meta);
        mod_list_free(&list);
        mod_meta_free(&meta);
        return 1;
    }

    if (!ensure_dir_recursive_w(g_bak_files)) {
        if (out_err && err_cap) swprintf(out_err, err_cap, L"Failed to create mods backup folder.");
        mod_list_free(&list);
        mod_meta_free(&meta);
        return 0;
    }

    HANDLE hManifest = CreateFileW(g_bak_manifest, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hManifest == INVALID_HANDLE_VALUE) {
        if (out_err && err_cap) swprintf(out_err, err_cap, L"Failed to create mods backup manifest.");
        mod_list_free(&list);
        mod_meta_free(&meta);
        return 0;
    }

    append_manifest_line(hManifest, "ASSET", "appdata"); /* where bundle files went, see restore_backup_files */

    str_set_t backed_up = {0};
    int ok = 1;
    for (size_t i = 0; i < list.count; i++) {
        if (!list.items[i].enabled) continue;
        wchar_t *zp = join_path_w(g_mods_dir, list.items[i].name);
        if (!zp) { ok = 0; break; }
        wchar_t err[512] = {0};
        if (!extract_mod_zip_with_backup(zp, download_dir, asset_dir, &backed_up, hManifest, err, 512)) {
            if (out_err && err_cap) {
                swprintf(out_err, err_cap, L"%ls:\n%ls", list.items[i].name, err);
            }
            free(zp);
            ok = 0;
            break;
        }
        free(zp);
    }

    CloseHandle(hManifest);
    str_set_free(&backed_up);

    if (!ok) {
        restore_backup_files(download_dir, asset_dir, 0);
        free(meta.applied_sig); meta.applied_sig = wcsdup_s(L"none");
        save_mods_state(&list, &meta);
        mod_list_free(&list);
        mod_meta_free(&meta);
        return 0;
    }

    free(meta.applied_sig); meta.applied_sig = wcsdup_s(target_sig);
    free(meta.applied_dir); meta.applied_dir = wcsdup_s(download_dir);
    free(meta.applied_base); meta.applied_base = wcsdup_s(base_ver);
    save_mods_state(&list, &meta);
    mod_list_free(&list);
    mod_meta_free(&meta);
    return 1;
}

void mods_undo_outdated(int portable_cdn) {
    mod_list_t list;
    mod_meta_t meta;
    wchar_t download_dir[MAX_PATH + 128], asset_dir[MAX_PATH + 128], base_ver[128];
    load_mods_state(&list, &meta, 0);
    resolve_download_dir(portable_cdn, download_dir, sizeof(download_dir) / sizeof(wchar_t));
    resolve_asset_dir(asset_dir, sizeof(asset_dir) / sizeof(wchar_t));
    mods_read_base_version(download_dir, base_ver, sizeof(base_ver) / sizeof(wchar_t));
    if (file_exists_w(g_bak_manifest) && meta.applied_dir && _wcsicmp(meta.applied_dir, download_dir) == 0 &&
        base_ver[0] && meta.applied_base && meta.applied_base[0] && wcscmp(meta.applied_base, base_ver) != 0) {
        restore_backup_files(download_dir, asset_dir, 1);
        free(meta.applied_sig); meta.applied_sig = wcsdup_s(L"none");
        free(meta.applied_base); meta.applied_base = wcsdup_s(base_ver);
        save_mods_state(&list, &meta);
    }
    mod_list_free(&list);
    mod_meta_free(&meta);
}

int mods_set_enabled_by_name(const wchar_t *zip_name, int enabled) {
    if (!zip_name || !zip_name[0]) return 0;
    mod_list_t list;
    mod_meta_t meta;
    load_mods_state(&list, &meta, 0);
    int found = 0;
    for (size_t i = 0; i < list.count; i++) {
        if (_wcsicmp(list.items[i].name, zip_name) == 0) {
            list.items[i].enabled = enabled ? 1 : 0;
            found = 1;
            break;
        }
    }
    if (found) {
        save_mods_state(&list, &meta);
    }
    mod_list_free(&list);
    mod_meta_free(&meta);
    return found;
}

void mods_get_counts(int *out_enabled, int *out_total) {
    mod_list_t list;
    load_mods_state(&list, NULL, 0);
    int enabled = 0;
    for (size_t i = 0; i < list.count; i++) {
        if (list.items[i].enabled) enabled++;
    }
    if (out_enabled) *out_enabled = enabled;
    if (out_total) *out_total = (int)list.count;
    mod_list_free(&list);
}

int mods_needs_apply(int portable_cdn) {
    mod_list_t list;
    mod_meta_t meta;
    load_mods_state(&list, &meta, 0);

    wchar_t download_dir[MAX_PATH + 128];
    resolve_download_dir(portable_cdn, download_dir, sizeof(download_dir) / sizeof(wchar_t));
    wchar_t base_ver[128];
    mods_read_base_version(download_dir, base_ver, sizeof(base_ver) / sizeof(wchar_t));

    int enabled_count = 0;
    for (size_t i = 0; i < list.count; i++) {
        if (list.items[i].enabled) enabled_count++;
    }
    int has_backup = file_exists_w(g_bak_manifest);
    int dirty = 0;

    if (enabled_count == 0 && !has_backup) {
        dirty = 0;
    } else {
        wchar_t target_sig[64];
        compute_target_sig(&list, download_dir, base_ver, target_sig, sizeof(target_sig) / sizeof(wchar_t));
        if (!(meta.applied_sig && wcscmp(meta.applied_sig, target_sig) == 0 &&
              meta.applied_dir && _wcsicmp(meta.applied_dir, download_dir) == 0 &&
              (enabled_count == 0 || has_backup))) {
            dirty = 1;
        }
    }

    mod_list_free(&list);
    mod_meta_free(&meta);
    return dirty;
}

void mods_get_summary(int portable_cdn, wchar_t *out_short, size_t short_cap, wchar_t *out_status, size_t status_cap) {
    mod_list_t list;
    load_mods_state(&list, NULL, 0);
    int enabled = 0;
    for (size_t i = 0; i < list.count; i++) {
        if (list.items[i].enabled) enabled++;
    }
    if (out_short) {
        if (enabled == 0) swprintf(out_short, short_cap, L"No mods");
        else if (enabled == 1) swprintf(out_short, short_cap, L"1 mod");
        else swprintf(out_short, short_cap, L"%d mods", enabled);
    }
    if (out_status) {
        wchar_t download_dir[MAX_PATH + 128];
        resolve_download_dir(portable_cdn, download_dir, sizeof(download_dir) / sizeof(wchar_t));
        wchar_t prod_dir[MAX_PATH + 160];
        swprintf(prod_dir, sizeof(prod_dir) / sizeof(wchar_t), L"%ls\\production", download_dir);
        if (list.count == 0) {
            swprintf(out_status, status_cap, L"None installed");
        } else if (!dir_exists_w(prod_dir) && enabled > 0) {
            swprintf(out_status, status_cap, L"%d of %u enabled (applies after first download)", enabled, (unsigned)list.count);
        } else if (enabled == 0) {
            swprintf(out_status, status_cap, L"%u installed, all disabled", (unsigned)list.count);
        } else {
            swprintf(out_status, status_cap, L"%d of %u enabled", enabled, (unsigned)list.count);
        }
    }
    mod_list_free(&list);
}

static void format_size_w(uint64_t bytes, wchar_t *out, size_t cap) {
    if (bytes >= 1024ULL * 1024ULL) {
        swprintf(out, cap, L"%.1f MB", (double)bytes / (1024.0 * 1024.0));
    } else if (bytes >= 1024ULL) {
        swprintf(out, cap, L"%.1f KB", (double)bytes / 1024.0);
    } else {
        swprintf(out, cap, L"%llu B", (unsigned long long)bytes);
    }
}

static void persist_list_preserving_meta(const mod_list_t *list) {
    mod_meta_t meta;
    load_mods_state(NULL, &meta, 0);
    save_mods_state(list, &meta);
    mod_meta_free(&meta);
}

static void update_panel_buttons(mod_panel_ctx_t *ctx) {
    int sel = ListView_GetNextItem(ctx->hList, -1, LVNI_SELECTED);
    int has_sel = (sel >= 0 && (size_t)sel < ctx->list.count);
    EnableWindow(ctx->hRemove, has_sel);
    EnableWindow(ctx->hUp, has_sel && sel > 0);
    EnableWindow(ctx->hDown, has_sel && (size_t)(sel + 1) < ctx->list.count);

    int has_enabled = 0;
    for (size_t i = 0; i < ctx->list.count; i++) {
        if (ctx->list.items[i].enabled) { has_enabled = 1; break; }
    }
    EnableWindow(ctx->hVanilla, has_enabled || file_exists_w(g_bak_manifest));

    ctx->needs_apply = mods_needs_apply(ctx->portable_cdn);
    SetPropW(ctx->hApply, L"wf_bst", (HANDLE)(INT_PTR)(ctx->needs_apply ? WF_BTN_SOFT_ACCENT : WF_BTN_SECONDARY));
    EnableWindow(ctx->hApply, ctx->needs_apply);
    InvalidateRect(ctx->hApply, NULL, FALSE);
}

static void refresh_listview(mod_panel_ctx_t *ctx, int keep_sel) {
    ctx->loading_list = 1;
    ListView_DeleteAllItems(ctx->hList);
    for (size_t i = 0; i < ctx->list.count; i++) {
        LVITEMW lvi;
        memset(&lvi, 0, sizeof(lvi));
        lvi.mask = LVIF_TEXT;
        lvi.iItem = (int)i;
        lvi.pszText = ctx->list.items[i].name;
        ListView_InsertItem(ctx->hList, &lvi);

        wchar_t cnt[32];
        if (ctx->list.items[i].asset_count > 0) {
            swprintf(cnt, 32, L"%u", ctx->list.items[i].asset_count);
        } else {
            wcscpy(cnt, L"Invalid");
        }
        ListView_SetItemText(ctx->hList, (int)i, 1, cnt);

        wchar_t sz[32];
        format_size_w(ctx->list.items[i].size, sz, 32);
        ListView_SetItemText(ctx->hList, (int)i, 2, sz);

        ListView_SetCheckState(ctx->hList, (int)i, ctx->list.items[i].enabled ? TRUE : FALSE);
    }
    if (keep_sel >= 0 && (size_t)keep_sel < ctx->list.count) {
        ListView_SetItemState(ctx->hList, keep_sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    ctx->loading_list = 0;
    update_panel_buttons(ctx);
}

static void sync_checks_from_listview(mod_panel_ctx_t *ctx) {
    for (size_t i = 0; i < ctx->list.count; i++) {
        ctx->list.items[i].enabled = ListView_GetCheckState(ctx->hList, (int)i) ? 1 : 0;
    }
}

static void update_panel_status(mod_panel_ctx_t *ctx, const wchar_t *override_msg) {
    if (override_msg && override_msg[0]) {
        SetWindowTextW(ctx->hStatus, override_msg);
        return;
    }
    wchar_t download_dir[MAX_PATH + 128];
    resolve_download_dir(ctx->portable_cdn, download_dir, sizeof(download_dir) / sizeof(wchar_t));
    wchar_t prod_dir[MAX_PATH + 160];
    swprintf(prod_dir, sizeof(prod_dir) / sizeof(wchar_t), L"%ls\\production", download_dir);

    int en = 0;
    for (size_t i = 0; i < ctx->list.count; i++) {
        if (ctx->list.items[i].enabled) en++;
    }

    if (ctx->list.count == 0) {
        SetWindowTextW(ctx->hStatus, L"No mods installed. Add Starpoint .zip archives to begin.");
    } else if (!dir_exists_w(prod_dir) && en > 0) {
        wchar_t msg[256];
        swprintf(msg, 256, L"%d of %u enabled — applies after first download.", en, (unsigned)ctx->list.count);
        SetWindowTextW(ctx->hStatus, msg);
    } else if (ctx->needs_apply) {
        wchar_t msg[256];
        swprintf(msg, 256, L"%d of %u enabled — pending changes (click Apply or Launch).", en, (unsigned)ctx->list.count);
        SetWindowTextW(ctx->hStatus, msg);
    } else if (en == 0) {
        SetWindowTextW(ctx->hStatus, L"All mods disabled — vanilla assets active.");
    } else {
        wchar_t msg[256];
        swprintf(msg, 256, L"%d of %u enabled — up to date.", en, (unsigned)ctx->list.count);
        SetWindowTextW(ctx->hStatus, msg);
    }
}

static void notify_change(mod_panel_ctx_t *ctx) {
    if (ctx->on_change) ctx->on_change(ctx->userdata);
}

static void add_mod_files(mod_panel_ctx_t *ctx) {
    wchar_t *file_buf = (wchar_t *)calloc(32768, sizeof(wchar_t));
    if (!file_buf) return;

    HWND owner = GetParent(ctx->hPanel);
    if (!owner) owner = ctx->hPanel;

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Starpoint Mod Archives (*.zip)\0*.zip\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = 32768;
    ofn.lpstrTitle = L"Select Starpoint Mod (.zip)";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_NOCHANGEDIR;

    if (!GetOpenFileNameW(&ofn)) {
        free(file_buf);
        return;
    }

    ensure_dir_recursive_w(g_mods_dir);
    sync_checks_from_listview(ctx);

    wchar_t *first = file_buf;
    size_t flen = wcslen(first);
    int added = 0;
    if (file_buf[flen + 1] == L'\0') {
        wchar_t *base = wcsrchr(first, L'\\');
        base = base ? (base + 1) : first;
        uint32_t assets = 0;
        wchar_t err[512] = {0};
        if (!inspect_mod_zip(first, &assets, err, 512)) {
            MessageBoxW(owner, err, L"Invalid Mod Archive", MB_ICONWARNING);
        } else {
            wchar_t *dst = join_path_w(g_mods_dir, base);
            if (dst && (!file_exists_w(dst) ||
                MessageBoxW(owner, L"A mod with this filename already exists. Replace it?", L"Replace Mod", MB_YESNO | MB_ICONQUESTION) == IDYES)) {
                if (CopyFileW(first, dst, FALSE)) {
                    WIN32_FILE_ATTRIBUTE_DATA fad;
                    mod_entry_t e;
                    memset(&e, 0, sizeof(e));
                    wcsncpy(e.name, base, 259);
                    e.enabled = 1;
                    e.asset_count = assets;
                    if (GetFileAttributesExW(dst, GetFileExInfoStandard, &fad)) {
                        e.size = ((uint64_t)fad.nFileSizeHigh << 32) | (uint64_t)fad.nFileSizeLow;
                        e.mtime = fad.ftLastWriteTime;
                    }
                    int replaced = 0;
                    for (size_t i = 0; i < ctx->list.count; i++) {
                        if (_wcsicmp(ctx->list.items[i].name, e.name) == 0) {
                            ctx->list.items[i] = e;
                            replaced = 1;
                            break;
                        }
                    }
                    if (!replaced) mod_list_push(&ctx->list, &e);
                    added++;
                } else {
                    MessageBoxW(owner, L"Failed to copy mod file into mods folder.", L"Add Mod", MB_ICONERROR);
                }
            }
            free(dst);
        }
    } else {
        wchar_t *p = file_buf + flen + 1;
        while (*p) {
            wchar_t *src = join_path_w(first, p);
            uint32_t assets = 0;
            wchar_t err[512] = {0};
            if (src && inspect_mod_zip(src, &assets, err, 512)) {
                wchar_t *dst = join_path_w(g_mods_dir, p);
                if (dst && CopyFileW(src, dst, FALSE)) {
                    WIN32_FILE_ATTRIBUTE_DATA fad;
                    mod_entry_t e;
                    memset(&e, 0, sizeof(e));
                    wcsncpy(e.name, p, 259);
                    e.enabled = 1;
                    e.asset_count = assets;
                    if (GetFileAttributesExW(dst, GetFileExInfoStandard, &fad)) {
                        e.size = ((uint64_t)fad.nFileSizeHigh << 32) | (uint64_t)fad.nFileSizeLow;
                        e.mtime = fad.ftLastWriteTime;
                    }
                    int replaced = 0;
                    for (size_t i = 0; i < ctx->list.count; i++) {
                        if (_wcsicmp(ctx->list.items[i].name, e.name) == 0) {
                            ctx->list.items[i] = e;
                            replaced = 1;
                            break;
                        }
                    }
                    if (!replaced) mod_list_push(&ctx->list, &e);
                    added++;
                }
                free(dst);
            } else if (err[0]) {
                wchar_t msg[768];
                swprintf(msg, 768, L"%ls:\n%ls", p, err);
                MessageBoxW(owner, msg, L"Skipped Invalid Mod", MB_ICONWARNING);
            }
            free(src);
            p += wcslen(p) + 1;
        }
    }

    free(file_buf);
    if (added > 0) {
        persist_list_preserving_meta(&ctx->list);
        refresh_listview(ctx, (int)ctx->list.count - 1);
        update_panel_status(ctx, NULL);
        notify_change(ctx);
    }
}

static LRESULT CALLBACK mods_panel_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    mod_panel_ctx_t *ctx = (mod_panel_ctx_t *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
            ctx = (mod_panel_ctx_t *)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)ctx);
            ctx->hPanel = hwnd;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (ctx) {
                wf_fill_rect(hdc, 0, 0, ctx->w, ctx->h, WF_CLR_BG);
                wf_draw_card(hdc, ctx->card_x, ctx->card_y, ctx->card_w, ctx->card_h, ctx->dpi);
                /* Subtle divider between ListView and toolbar strip */
                wf_fill_rect(hdc, ctx->card_x + 1, ctx->bar_y - wf_sc(7, ctx->dpi),
                             ctx->card_w - 2, 1, WF_CLR_BORDER);
                /* Clean thin border around ListView */
                wf_draw_frame(hdc, ctx->hList, hwnd, WF_CLR_BORDER);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            if (!ctx) break;
            HDC hdc = (HDC)wp;
            HWND ctrl = (HWND)lp;
            int id = GetDlgCtrlID(ctrl);
            SetBkMode(hdc, TRANSPARENT);
            if (id == IDC_MOD_TITLE) {
                SetTextColor(hdc, WF_CLR_TEXT);
            } else if (id == IDC_MOD_STATUS) {
                SetTextColor(hdc, ctx->needs_apply ? WF_CLR_AMBER : WF_CLR_MUTED);
            } else {
                SetTextColor(hdc, WF_CLR_MUTED);
            }
            return (LRESULT)ctx->hBgBrush;
        }
        case WM_DRAWITEM: {
            if (!ctx) break;
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lp;
            if (dis->CtlType == ODT_BUTTON) {
                COLORREF bg = (dis->CtlID == IDC_MOD_APPLY) ? WF_CLR_BG : WF_CLR_CARD;
                wf_draw_button(dis, ctx->dpi, bg);
                return TRUE;
            }
            break;
        }
        case WM_NOTIFY: {
            if (ctx && !ctx->loading_list) {
                NMHDR *nm = (NMHDR *)lp;
                if (nm->idFrom == IDC_MOD_LIST && nm->code == LVN_ITEMCHANGED) {
                    NMLISTVIEW *lv = (NMLISTVIEW *)lp;
                    if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_STATEIMAGEMASK)) {
                        sync_checks_from_listview(ctx);
                        persist_list_preserving_meta(&ctx->list);
                        update_panel_buttons(ctx);
                        update_panel_status(ctx, NULL);
                        notify_change(ctx);
                    } else if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_SELECTED)) {
                        update_panel_buttons(ctx);
                    }
                }
            }
            return 0;
        }
        case WM_COMMAND: {
            if (!ctx) return 0;
            HWND owner = GetParent(hwnd);
            if (!owner) owner = hwnd;
            int id = LOWORD(wp);
            if (id == IDC_MOD_ADD) {
                add_mod_files(ctx);
            } else if (id == IDC_MOD_REMOVE) {
                int sel = ListView_GetNextItem(ctx->hList, -1, LVNI_SELECTED);
                if (sel >= 0 && (size_t)sel < ctx->list.count) {
                    sync_checks_from_listview(ctx);
                    wchar_t prompt[384];
                    swprintf(prompt, 384, L"Delete '%ls' from the mods folder?", ctx->list.items[sel].name);
                    if (MessageBoxW(owner, prompt, L"Remove Mod", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        wchar_t *zp = join_path_w(g_mods_dir, ctx->list.items[sel].name);
                        if (zp) { DeleteFileW(zp); free(zp); }
                        for (size_t i = (size_t)sel; i + 1 < ctx->list.count; i++) {
                            ctx->list.items[i] = ctx->list.items[i + 1];
                        }
                        ctx->list.count--;
                        persist_list_preserving_meta(&ctx->list);
                        int nsel = (ctx->list.count == 0) ? -1 : (sel < (int)ctx->list.count ? sel : (int)ctx->list.count - 1);
                        refresh_listview(ctx, nsel);
                        update_panel_status(ctx, NULL);
                        notify_change(ctx);
                    }
                }
            } else if (id == IDC_MOD_UP || id == IDC_MOD_DOWN) {
                int sel = ListView_GetNextItem(ctx->hList, -1, LVNI_SELECTED);
                if (sel >= 0 && (size_t)sel < ctx->list.count) {
                    sync_checks_from_listview(ctx);
                    int dst = (id == IDC_MOD_UP) ? (sel - 1) : (sel + 1);
                    if (dst >= 0 && (size_t)dst < ctx->list.count) {
                        mod_entry_t tmp = ctx->list.items[sel];
                        ctx->list.items[sel] = ctx->list.items[dst];
                        ctx->list.items[dst] = tmp;
                        persist_list_preserving_meta(&ctx->list);
                        refresh_listview(ctx, dst);
                        update_panel_status(ctx, NULL);
                        notify_change(ctx);
                    }
                }
            } else if (id == IDC_MOD_OPEN) {
                ensure_dir_recursive_w(g_mods_dir);
                ShellExecuteW(owner, L"open", g_mods_dir, NULL, NULL, SW_SHOWNORMAL);
            } else if (id == IDC_MOD_VANILLA) {
                sync_checks_from_listview(ctx);
                if (MessageBoxW(owner, L"Disable all mods and restore backed-up vanilla game assets?",
                                L"Restore Vanilla", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    for (size_t i = 0; i < ctx->list.count; i++) ctx->list.items[i].enabled = 0;
                    persist_list_preserving_meta(&ctx->list);
                    wchar_t err[512] = {0};
                    int deferred = 0;
                    if (mods_apply_if_needed(ctx->portable_cdn, err, 512, &deferred)) {
                        refresh_listview(ctx, -1);
                        update_panel_status(ctx, L"All mods disabled — vanilla assets restored.");
                        notify_change(ctx);
                    } else {
                        refresh_listview(ctx, -1);
                        MessageBoxW(owner, err, L"Restore Vanilla Failed", MB_ICONERROR);
                    }
                }
            } else if (id == IDC_MOD_APPLY) {
                sync_checks_from_listview(ctx);
                persist_list_preserving_meta(&ctx->list);
                wchar_t err[512] = {0};
                int deferred = 0;
                update_panel_status(ctx, L"Applying mods...");
                UpdateWindow(hwnd);
                if (!mods_apply_if_needed(ctx->portable_cdn, err, 512, &deferred)) {
                    MessageBoxW(owner, err, L"Mod Apply Failed", MB_ICONERROR);
                    update_panel_buttons(ctx);
                    update_panel_status(ctx, L"Failed to apply mods.");
                    return 0;
                }
                update_panel_buttons(ctx);
                if (deferred) {
                    update_panel_status(ctx, L"Saved — will apply automatically after first download.");
                } else {
                    update_panel_status(ctx, NULL);
                }
                notify_change(ctx);
            }
            return 0;
        }
        case WM_DESTROY:
            if (ctx) {
                mod_list_free(&ctx->list);
                free(ctx);
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            }
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND panel_ctrl(HWND parent, HFONT font, const wchar_t *cls, const wchar_t *text,
                       DWORD style, DWORD exstyle, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(exstyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (c && font) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}

HWND mods_create_panel(HWND parent, HINSTANCE hInst, int x, int y, int w, int h,
                       int portable_cdn, int dpi,
                       HFONT font, HFONT fontBold, HFONT fontSmall, HFONT fontTitle,
                       HBRUSH hBgBrush, HBRUSH hCardBrush,
                       mods_change_cb_t on_change, void *userdata) {
    static int class_reg = 0;
    if (!class_reg) {
        WNDCLASSEXW wc = {0};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = mods_panel_proc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = NULL;
        wc.lpszClassName = L"WFStarpointModsPanel";
        RegisterClassExW(&wc);
        class_reg = 1;
    }

    ensure_dir_recursive_w(g_mods_dir);

    mod_panel_ctx_t *ctx = (mod_panel_ctx_t *)calloc(1, sizeof(mod_panel_ctx_t));
    if (!ctx) return NULL;
    ctx->portable_cdn = portable_cdn;
    ctx->dpi = dpi;
    ctx->w = w;
    ctx->h = h;
    ctx->font = font;
    ctx->fontBold = fontBold;
    ctx->fontSmall = fontSmall;
    ctx->fontTitle = fontTitle;
    ctx->hBgBrush = hBgBrush;
    ctx->hCardBrush = hCardBrush;
    ctx->on_change = on_change;
    ctx->userdata = userdata;

    int pad = wf_sc(24, dpi);
    int cw = w - pad * 2;
    ctx->card_x = pad;
    ctx->card_y = wf_sc(66, dpi);
    ctx->card_w = cw;
    ctx->card_h = h - ctx->card_y - wf_sc(56, dpi);

    int bar_h = wf_sc(30, dpi);
    ctx->bar_x = ctx->card_x + wf_sc(10, dpi);
    ctx->bar_y = ctx->card_y + ctx->card_h - bar_h - wf_sc(9, dpi);
    ctx->bar_w = ctx->card_w - wf_sc(20, dpi);
    ctx->bar_h = bar_h;

    ctx->list_x = ctx->card_x + wf_sc(10, dpi);
    ctx->list_y = ctx->card_y + wf_sc(10, dpi);
    ctx->list_w = ctx->card_w - wf_sc(20, dpi);
    ctx->list_h = ctx->bar_y - ctx->list_y - wf_sc(15, dpi);

    HWND panel = CreateWindowExW(
        0, L"WFStarpointModsPanel", L"",
        WS_CHILD | WS_CLIPCHILDREN,
        x, y, w, h, parent, NULL, hInst, ctx
    );
    if (!panel) { free(ctx); return NULL; }

    panel_ctrl(panel, fontTitle, L"STATIC", L"Mods", 0, 0, pad, wf_sc(18, dpi), cw, wf_sc(26, dpi), IDC_MOD_TITLE);
    panel_ctrl(panel, fontSmall, L"STATIC",
               L"Starpoint .zip archives (production/upload/...). Lower rows take priority.",
               0, 0, pad, wf_sc(44, dpi), cw, wf_sc(18, dpi), IDC_MOD_DESC);

    ctx->hList = panel_ctrl(panel, font, WC_LISTVIEWW, L"",
                            LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP,
                            0, ctx->list_x, ctx->list_y, ctx->list_w, ctx->list_h, IDC_MOD_LIST);
    ListView_SetExtendedListViewStyle(ctx->hList, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    int col_files = wf_sc(62, dpi);
    int col_size = wf_sc(76, dpi);
    int col_name = ctx->list_w - col_files - col_size;
    if (col_name < wf_sc(160, dpi)) col_name = wf_sc(160, dpi);

    LVCOLUMNW col;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.pszText = (LPWSTR)L"Mod Archive"; col.cx = col_name;  ListView_InsertColumn(ctx->hList, 0, &col);
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    col.fmt = LVCFMT_RIGHT;
    col.pszText = (LPWSTR)L"Files";       col.cx = col_files; ListView_InsertColumn(ctx->hList, 1, &col);
    col.pszText = (LPWSTR)L"Size";        col.cx = col_size;  ListView_InsertColumn(ctx->hList, 2, &col);

    int bx = ctx->bar_x, by = ctx->bar_y, bh = wf_sc(28, dpi), gap = wf_sc(6, dpi);
    HWND hAdd = panel_ctrl(panel, fontSmall, L"BUTTON", L"Add .zip...", BS_OWNERDRAW | WS_TABSTOP, 0,
                           bx, by, wf_sc(78, dpi), bh, IDC_MOD_ADD);
    wf_attach_hover(hAdd, WF_BTN_SECONDARY);
    bx += wf_sc(78, dpi) + gap;

    ctx->hRemove = panel_ctrl(panel, fontSmall, L"BUTTON", L"Remove", BS_OWNERDRAW | WS_TABSTOP, 0,
                              bx, by, wf_sc(62, dpi), bh, IDC_MOD_REMOVE);
    wf_attach_hover(ctx->hRemove, WF_BTN_SECONDARY);
    bx += wf_sc(62, dpi) + gap;

    ctx->hUp = panel_ctrl(panel, fontSmall, L"BUTTON", L"Up", BS_OWNERDRAW | WS_TABSTOP, 0,
                          bx, by, wf_sc(38, dpi), bh, IDC_MOD_UP);
    wf_attach_hover(ctx->hUp, WF_BTN_SECONDARY);
    bx += wf_sc(38, dpi) + gap;

    ctx->hDown = panel_ctrl(panel, fontSmall, L"BUTTON", L"Down", BS_OWNERDRAW | WS_TABSTOP, 0,
                            bx, by, wf_sc(48, dpi), bh, IDC_MOD_DOWN);
    wf_attach_hover(ctx->hDown, WF_BTN_SECONDARY);

    int r_open_w = wf_sc(82, dpi);
    int r_van_w = wf_sc(64, dpi);
    int rx = ctx->card_x + ctx->card_w - wf_sc(10, dpi) - r_open_w;
    HWND hOpen = panel_ctrl(panel, fontSmall, L"BUTTON", L"Open Folder", BS_OWNERDRAW | WS_TABSTOP, 0,
                            rx, by, r_open_w, bh, IDC_MOD_OPEN);
    wf_attach_hover(hOpen, WF_BTN_SECONDARY);
    rx -= (r_van_w + gap);
    ctx->hVanilla = panel_ctrl(panel, fontSmall, L"BUTTON", L"Vanilla", BS_OWNERDRAW | WS_TABSTOP, 0,
                               rx, by, r_van_w, bh, IDC_MOD_VANILLA);
    wf_attach_hover(ctx->hVanilla, WF_BTN_SECONDARY);

    int sy = ctx->card_y + ctx->card_h + wf_sc(12, dpi);
    int apply_w = wf_sc(90, dpi);
    ctx->hStatus = panel_ctrl(panel, fontSmall, L"STATIC", L"", SS_CENTERIMAGE, 0,
                              pad, sy, cw - apply_w - wf_sc(10, dpi), wf_sc(28, dpi), IDC_MOD_STATUS);
    ctx->hApply = panel_ctrl(panel, fontSmall, L"BUTTON", L"Apply Now", BS_OWNERDRAW | WS_TABSTOP, 0,
                             pad + cw - apply_w, sy, apply_w, wf_sc(28, dpi), IDC_MOD_APPLY);
    wf_attach_hover(ctx->hApply, WF_BTN_SECONDARY);

    update_panel_buttons(ctx);
    return panel;
}

void mods_panel_set_portable(HWND panel, int portable_cdn) {
    mod_panel_ctx_t *ctx = panel ? (mod_panel_ctx_t *)GetWindowLongPtrW(panel, GWLP_USERDATA) : NULL;
    if (!ctx) return;
    ctx->portable_cdn = portable_cdn;
    if (ctx->assets_loaded) {
        update_panel_buttons(ctx);
        update_panel_status(ctx, NULL);
    }
}

void mods_panel_refresh(HWND panel) {
    mod_panel_ctx_t *ctx = panel ? (mod_panel_ctx_t *)GetWindowLongPtrW(panel, GWLP_USERDATA) : NULL;
    if (!ctx) return;
    int sel = ListView_GetNextItem(ctx->hList, -1, LVNI_SELECTED);
    mod_list_free(&ctx->list);
    load_mods_state(&ctx->list, NULL, 1);
    ctx->assets_loaded = 1;
    if (sel >= (int)ctx->list.count) sel = ctx->list.count ? (int)ctx->list.count - 1 : -1;
    refresh_listview(ctx, sel);
    update_panel_status(ctx, NULL);
}
