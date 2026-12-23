#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <commctrl.h>
#include <commdlg.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reflipped.h"
#include "theme.h"

#define RF_MAX_COOKIES    16
#define RF_MAX_BODY_BYTES (32 * 1024 * 1024)
#define RF_APP_ID         "561430"

/* Dialog control IDs */
#define ID_RF_SERVER      501
#define ID_RF_USER        502
#define ID_RF_PASS        503
#define ID_RF_TOTP        504
#define ID_RF_TOTP_LBL    505
#define ID_RF_STATUS      506
#define ID_RF_SYNC        507
#define ID_RF_DL_SAVE     508
#define ID_RF_SIGNOUT     509
#define ID_RF_CLOSE       510
#define ID_RF_MEGA_BTN    511
#define ID_RF_USE_SRV     512
#define ID_RF_CONFIRM     513
#define ID_RF_MODE        514

#define WM_RF_DONE        (WM_APP + 50)

enum {
    RF_ACTION_SYNC = 1,
    RF_ACTION_SAVE = 2,
    RF_ACTION_LOGOUT = 3,
    RF_ACTION_REGISTER = 4 /* create the account, then sync it like RF_ACTION_SYNC */
};

/* ---------- Dynamic Byte Buffer ---------- */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int oom;
} rf_buf_t;

static void rf_buf_init(rf_buf_t *b, size_t init_cap) {
    if (init_cap < 64) init_cap = 64;
    b->data = (char *)malloc(init_cap);
    if (!b->data) {
        b->len = 0;
        b->cap = 0;
        b->oom = 1;
        return;
    }
    b->data[0] = '\0';
    b->len = 0;
    b->cap = init_cap;
    b->oom = 0;
}

static void rf_buf_free(rf_buf_t *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->oom = 0;
}

static int rf_buf_reserve(rf_buf_t *b, size_t extra) {
    if (b->oom) return 0;
    if (extra > SIZE_MAX - b->len - 1) {
        b->oom = 1;
        return 0;
    }
    size_t need = b->len + extra + 1;
    if (need <= b->cap) return 1;
    size_t ncap = b->cap ? b->cap : 64;
    while (ncap < need) {
        if (ncap > SIZE_MAX / 2) {
            ncap = need;
            break;
        }
        ncap *= 2;
    }
    char *p = (char *)realloc(b->data, ncap);
    if (!p) {
        b->oom = 1;
        return 0;
    }
    b->data = p;
    b->cap = ncap;
    return 1;
}

static void rf_buf_append_n(rf_buf_t *b, const char *s, size_t n) {
    if (!s || n == 0 || !rf_buf_reserve(b, n)) return;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void rf_buf_append(rf_buf_t *b, const char *s) {
    if (s) rf_buf_append_n(b, s, strlen(s));
}

static void rf_buf_append_urlencode(rf_buf_t *b, const char *s) {
    static const char hex[] = "0123456789ABCDEF";
    if (!s) return;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            rf_buf_append_n(b, (const char *)p, 1);
        } else {
            char enc[3] = { '%', hex[(c >> 4) & 0xF], hex[c & 0xF] };
            rf_buf_append_n(b, enc, 3);
        }
    }
}

static void rf_buf_append_json_esc(rf_buf_t *b, const char *s) {
    if (!s) return;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        switch (*p) {
            case '"':  rf_buf_append(b, "\\\""); break;
            case '\\': rf_buf_append(b, "\\\\"); break;
            case '\b': rf_buf_append(b, "\\b"); break;
            case '\f': rf_buf_append(b, "\\f"); break;
            case '\n': rf_buf_append(b, "\\n"); break;
            case '\r': rf_buf_append(b, "\\r"); break;
            case '\t': rf_buf_append(b, "\\t"); break;
            default:
                if (*p < 0x20) {
                    char esc[8];
                    snprintf(esc, sizeof(esc), "\\u%04x", (unsigned int)*p);
                    rf_buf_append(b, esc);
                } else {
                    rf_buf_append_n(b, (const char *)p, 1);
                }
                break;
        }
    }
}

/* ---------- String / JSON / HTML Helpers ---------- */

static void rf_copy(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void trim_inplace(char *s) {
    if (!s) return;
    char *start = s;
    while (*start && isspace((unsigned char)*start)) start++;
    if (start != s) memmove(s, start, strlen(start) + 1);
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

static void normalize_server_url(const char *in, char *out, size_t cap) {
    rf_copy(out, cap, in);
    trim_inplace(out);
    size_t n = strlen(out);
    while (n > 0 && out[n - 1] == '/') out[--n] = '\0';
}

static int json_get_string(const char *json, const char *key, char *out, size_t cap) {
    if (!json || !key || !out || cap == 0) return 0;
    out[0] = '\0';
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + strlen(pat);
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q != ':') {
            p = q;
            continue;
        }
        q++;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q != '"') return 0;
        q++;
        size_t pos = 0;
        while (*q && *q != '"') {
            char c = *q++;
            if (c == '\\' && *q) {
                char e = *q++;
                switch (e) {
                    case '"':  c = '"'; break;
                    case '\\': c = '\\'; break;
                    case '/':  c = '/'; break;
                    case 'n':  c = '\n'; break;
                    case 'r':  c = '\r'; break;
                    case 't':  c = '\t'; break;
                    default:   c = e; break;
                }
            }
            if (pos + 1 < cap) out[pos++] = c;
        }
        out[pos] = '\0';
        return (*q == '"') ? 1 : 0;
    }
    return 0;
}

static int json_get_int_field(const char *json, const char *key, int *out_val) {
    if (!json || !key || !out_val) return 0;
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + strlen(pat);
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q != ':') {
            p = q;
            continue;
        }
        q++;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (!isdigit((unsigned char)*q) && *q != '-') return 0;
        *out_val = atoi(q);
        return 1;
    }
    return 0;
}

static int ci_strstr(const char *haystack, const char *needle, const char **out_pos) {
    size_t nlen = strlen(needle);
    if (nlen == 0) {
        if (out_pos) *out_pos = haystack;
        return 1;
    }
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            if (out_pos) *out_pos = p;
            return 1;
        }
    }
    return 0;
}

static int extract_csrf_from_html(const char *html, char *out, size_t cap) {
    if (!html || !out || cap == 0) return 0;
    out[0] = '\0';
    const char *p = html;
    while (ci_strstr(p, "<input", &p)) {
        const char *tag_end = strchr(p, '>');
        if (!tag_end) break;
        size_t tlen = (size_t)(tag_end - p);
        if (tlen < 512) {
            char tag[512];
            memcpy(tag, p, tlen);
            tag[tlen] = '\0';
            if (strstr(tag, "name=\"csrf\"") || strstr(tag, "name='csrf'")) {
                const char *v = strstr(tag, "value=\"");
                char quote = '"';
                if (!v) {
                    v = strstr(tag, "value='");
                    quote = '\'';
                }
                if (v) {
                    v += 7;
                    const char *ve = strchr(v, quote);
                    if (ve) {
                        size_t vlen = (size_t)(ve - v);
                        if (vlen >= cap) vlen = cap - 1;
                        memcpy(out, v, vlen);
                        out[vlen] = '\0';
                        return vlen > 0;
                    }
                }
            }
        }
        p = tag_end + 1;
    }
    return 0;
}

static int extract_query_param(const char *url, const char *name, char *out, size_t cap) {
    if (!url || !name || !out || cap == 0) return 0;
    out[0] = '\0';
    const char *q = strchr(url, '?');
    if (!q) return 0;
    q++;
    size_t nlen = strlen(name);
    while (*q && *q != '#') {
        const char *eq = strchr(q, '=');
        const char *amp = strpbrk(q, "&#");
        if (!amp) amp = q + strlen(q);
        if (eq && eq < amp && (size_t)(eq - q) == nlen && strncmp(q, name, nlen) == 0) {
            size_t vlen = (size_t)(amp - (eq + 1));
            if (vlen >= cap) vlen = cap - 1;
            memcpy(out, eq + 1, vlen);
            out[vlen] = '\0';
            return vlen > 0;
        }
        if (*amp == '&') q = amp + 1;
        else break;
    }
    return 0;
}

static void extract_filename_from_disposition(const char *disp, char *out, size_t cap) {
    if (!out || cap == 0) return;
    strncpy(out, "reflipped-save.json", cap - 1);
    out[cap - 1] = '\0';
    if (!disp || !disp[0]) return;
    const char *p = NULL;
    if (!ci_strstr(disp, "filename=", &p)) return;
    p += 9;
    while (*p == ' ' || *p == '\t') p++;
    char quote = 0;
    if (*p == '"' || *p == '\'') quote = *p++;
    size_t pos = 0;
    while (*p && pos + 1 < cap) {
        if (quote && *p == quote) break;
        if (!quote && (*p == ';' || *p == ' ' || *p == '\r' || *p == '\n')) break;
        /* Strip path separators for safety */
        if (*p == '/' || *p == '\\' || *p == ':') {
            p++;
            continue;
        }
        out[pos++] = *p++;
    }
    if (pos > 0) out[pos] = '\0';
}

/* ---------- Cookie Jar + WinHTTP Client ---------- */

typedef struct {
    char name[128];
    char value[512];
} rf_cookie_t;

typedef struct {
    char server_url[512];
    rf_cookie_t cookies[RF_MAX_COOKIES];
    int ncookies;
} rf_session_t;

typedef struct {
    DWORD status;
    char location[1024];
    char content_disp[512];
    rf_buf_t body;
} rf_resp_t;

static void rf_session_init(rf_session_t *s, const char *server_url) {
    ZeroMemory(s, sizeof(*s));
    normalize_server_url(server_url, s->server_url, sizeof(s->server_url));
}

static void rf_session_set_cookie(rf_session_t *s, const char *set_cookie) {
    if (!set_cookie || !set_cookie[0]) return;
    const char *eq = strchr(set_cookie, '=');
    if (!eq) return;
    const char *semi = strchr(eq + 1, ';');
    size_t nlen = (size_t)(eq - set_cookie);
    if (nlen == 0 || nlen >= sizeof(s->cookies[0].name)) return;
    char name[128];
    memcpy(name, set_cookie, nlen);
    name[nlen] = '\0';
    trim_inplace(name);

    size_t vlen = semi ? (size_t)(semi - (eq + 1)) : strlen(eq + 1);
    if (vlen >= sizeof(s->cookies[0].value)) vlen = sizeof(s->cookies[0].value) - 1;
    char val[512];
    memcpy(val, eq + 1, vlen);
    val[vlen] = '\0';
    trim_inplace(val);

    int cleared = (val[0] == '\0');
    if (semi && (ci_strstr(semi, "max-age=0", NULL))) cleared = 1;

    for (int i = 0; i < s->ncookies; i++) {
        if (strcmp(s->cookies[i].name, name) == 0) {
            if (cleared) {
                s->cookies[i] = s->cookies[s->ncookies - 1];
                s->ncookies--;
            } else {
                rf_copy(s->cookies[i].value, sizeof(s->cookies[i].value), val);
            }
            return;
        }
    }
    if (!cleared && s->ncookies < RF_MAX_COOKIES) {
        rf_copy(s->cookies[s->ncookies].name, sizeof(s->cookies[0].name), name);
        rf_copy(s->cookies[s->ncookies].value, sizeof(s->cookies[0].value), val);
        s->ncookies++;
    }
}

static void rf_session_build_cookie_header(const rf_session_t *s, wchar_t *out, size_t cap) {
    out[0] = L'\0';
    if (s->ncookies <= 0) return;
    char buf[2048] = "";
    size_t pos = 0;
    for (int i = 0; i < s->ncookies; i++) {
        int wrote = snprintf(buf + pos, sizeof(buf) - pos, "%s%s=%s",
                             i > 0 ? "; " : "", s->cookies[i].name, s->cookies[i].value);
        if (wrote < 0 || (size_t)wrote >= sizeof(buf) - pos) break;
        pos += (size_t)wrote;
    }
    MultiByteToWideChar(CP_UTF8, 0, buf, -1, out, (int)cap);
}

static void utf8_to_wide(const char *s, wchar_t *out, int cap) {
    if (!out || cap <= 0) return;
    out[0] = L'\0';
    if (s && s[0]) MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}

static void wide_to_utf8(const wchar_t *s, char *out, int cap) {
    if (!out || cap <= 0) return;
    out[0] = '\0';
    if (s && s[0]) WideCharToMultiByte(CP_UTF8, 0, s, -1, out, cap, NULL, NULL);
}

static int rf_http_req(
    rf_session_t *sess,
    const wchar_t *method,
    const char *path,
    const char *content_type,
    const char *body,
    size_t body_len,
    rf_resp_t *resp,
    char *err,
    size_t err_cap
) {
    ZeroMemory(resp, sizeof(*resp));
    rf_buf_init(&resp->body, 1024);

    char full_url[1024];
    snprintf(full_url, sizeof(full_url), "%s%s", sess->server_url, path);
    wchar_t wurl[1024];
    utf8_to_wide(full_url, wurl, (int)(sizeof(wurl) / sizeof(wchar_t)));

    URL_COMPONENTS uc;
    wchar_t host[256] = {0};
    wchar_t url_path[768] = {0};
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = 255;
    uc.lpszUrlPath = url_path;
    uc.dwUrlPathLength = 767;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) {
        snprintf(err, err_cap, "Invalid server URL: %.180s", sess->server_url);
        rf_buf_free(&resp->body);
        return 0;
    }

    int ok = 0;
    HINTERNET hSess = WinHttpOpen(L"WorldFlipperLauncher/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSess) {
        snprintf(err, err_cap, "WinHttpOpen failed (%lu)", GetLastError());
        rf_buf_free(&resp->body);
        return 0;
    }
    WinHttpSetTimeouts(hSess, 10000, 10000, 15000, 30000);

    HINTERNET hConn = WinHttpConnect(hSess, host, uc.nPort, 0);
    if (!hConn) {
        snprintf(err, err_cap, "Could not connect to server (%lu)", GetLastError());
        goto cleanup;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConn, method, url_path, NULL, WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) {
        snprintf(err, err_cap, "WinHttpOpenRequest failed (%lu)", GetLastError());
        goto cleanup_conn;
    }

    /* Disable automatic redirects so we capture Set-Cookie and Location ourselves */
    DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
    WinHttpSetOption(hReq, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable));

    if (content_type && content_type[0]) {
        wchar_t ct_hdr[256];
        wchar_t wct[192];
        utf8_to_wide(content_type, wct, 191);
        swprintf(ct_hdr, 255, L"Content-Type: %ls", wct);
        WinHttpAddRequestHeaders(hReq, ct_hdr, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    wchar_t cookie_val[2048];
    rf_session_build_cookie_header(sess, cookie_val, sizeof(cookie_val) / sizeof(wchar_t));
    if (cookie_val[0]) {
        wchar_t cookie_hdr[2112];
        swprintf(cookie_hdr, 2111, L"Cookie: %ls", cookie_val);
        WinHttpAddRequestHeaders(hReq, cookie_hdr, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }

    if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            body && body_len > 0 ? (LPVOID)body : WINHTTP_NO_REQUEST_DATA,
                            (DWORD)body_len, (DWORD)body_len, 0)) {
        snprintf(err, err_cap, "Request failed (%lu). Check server address and network.", GetLastError());
        goto cleanup_req;
    }

    if (!WinHttpReceiveResponse(hReq, NULL)) {
        snprintf(err, err_cap, "No response from server (%lu).", GetLastError());
        goto cleanup_req;
    }

    DWORD status = 0;
    DWORD status_sz = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_sz, WINHTTP_NO_HEADER_INDEX);
    resp->status = status;

    /* Collect Set-Cookie headers */
    DWORD idx = 0;
    for (;;) {
        wchar_t cbuf[1024];
        DWORD csz = sizeof(cbuf);
        if (!WinHttpQueryHeaders(hReq, WINHTTP_QUERY_SET_COOKIE, WINHTTP_HEADER_NAME_BY_INDEX,
                                 cbuf, &csz, &idx)) {
            break;
        }
        char utf8[1024];
        wide_to_utf8(cbuf, utf8, sizeof(utf8));
        rf_session_set_cookie(sess, utf8);
    }

    /* Location header */
    {
        wchar_t lbuf[1024];
        DWORD lsz = sizeof(lbuf);
        if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                lbuf, &lsz, WINHTTP_NO_HEADER_INDEX)) {
            wide_to_utf8(lbuf, resp->location, sizeof(resp->location));
        }
    }

    /* Content-Disposition header */
    {
        wchar_t dbuf[512];
        DWORD dsz = sizeof(dbuf);
        if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CONTENT_DISPOSITION, WINHTTP_HEADER_NAME_BY_INDEX,
                                dbuf, &dsz, WINHTTP_NO_HEADER_INDEX)) {
            wide_to_utf8(dbuf, resp->content_disp, sizeof(resp->content_disp));
        }
    }

    /* Read body */
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hReq, &avail)) break;
        if (avail == 0) break;
        if (resp->body.len + avail > RF_MAX_BODY_BYTES) {
            snprintf(err, err_cap, "Response exceeded size limit.");
            goto cleanup_req;
        }
        char chunk[8192];
        while (avail > 0) {
            DWORD to_read = avail > sizeof(chunk) ? (DWORD)sizeof(chunk) : avail;
            DWORD nread = 0;
            if (!WinHttpReadData(hReq, chunk, to_read, &nread) || nread == 0) break;
            rf_buf_append_n(&resp->body, chunk, nread);
            avail -= nread;
        }
    }

    if (resp->body.oom) {
        snprintf(err, err_cap, "Out of memory reading server response.");
        goto cleanup_req;
    }

    ok = 1;

cleanup_req:
    WinHttpCloseHandle(hReq);
cleanup_conn:
    WinHttpCloseHandle(hConn);
cleanup:
    WinHttpCloseHandle(hSess);
    if (!ok) rf_buf_free(&resp->body);
    return ok;
}

/* ---------- Device Secret Storage (matches ane-kakao/kakao_ane.c) ---------- */

static void gen_uuid_v4(char *out, size_t cap) {
    unsigned char b[16];
    HCRYPTPROV hProv = 0;
    if (CryptAcquireContextW(&hProv, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        CryptGenRandom(hProv, sizeof(b), b);
        CryptReleaseContext(hProv, 0);
    } else {
        DWORD t = GetTickCount();
        for (int i = 0; i < 16; i++) {
            t = t * 1103515245u + 12345u;
            b[i] = (unsigned char)((t >> 16) & 0xFF);
        }
    }
    b[6] = (unsigned char)((b[6] & 0x0F) | 0x40);
    b[8] = (unsigned char)((b[8] & 0x3F) | 0x80);
    snprintf(out, cap,
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
             b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

/* Save folder of the window this launcher starts; see claim_window() in launcher.c */
static const char *data_name(void) {
    static char name[64];
    if (!name[0] && !GetEnvironmentVariableA("WF_DATA_NAME", name, sizeof(name))) strcpy(name, "com.kakaogames.wdfp");
    return name;
}

/* starpoint.ini section with that window's account: [reflipped], [reflipped.2], ... */
static const char *rf_section(void) {
    static char sec[80];
    if (!sec[0]) snprintf(sec, sizeof(sec), "reflipped%s", data_name() + strlen("com.kakaogames.wdfp"));
    return sec;
}

static void get_device_file_path(char *out, size_t cap) {
    char appdata[MAX_PATH] = "";
    DWORD len = GetEnvironmentVariableA("APPDATA", appdata, sizeof(appdata));
    if (len > 0 && len < sizeof(appdata)) {
        char dir[MAX_PATH + 64];
        snprintf(dir, sizeof(dir), "%s\\%s", appdata, data_name());
        CreateDirectoryA(dir, NULL);
        snprintf(out, cap, "%s\\starpoint_device.txt", dir);
    } else {
        snprintf(out, cap, "starpoint_device.txt");
    }
}

static void trim_line(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static void read_device_file(char *dev_out, size_t dev_cap, char *wkey_out, size_t wkey_cap) {
    dev_out[0] = '\0';
    wkey_out[0] = '\0';
    char path[MAX_PATH + 96];
    get_device_file_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (f) {
        char line[256];
        if (fgets(line, sizeof(line), f)) {
            trim_line(line);
            strncpy(dev_out, line, dev_cap - 1);
            dev_out[dev_cap - 1] = '\0';
        }
        if (fgets(line, sizeof(line), f)) {
            trim_line(line);
            strncpy(wkey_out, line, wkey_cap - 1);
            wkey_out[wkey_cap - 1] = '\0';
        }
        fclose(f);
    }
}

static int write_device_file(const char *dev, const char *wkey) {
    char path[MAX_PATH + 96];
    get_device_file_path(path, sizeof(path));
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "%s\n%s\n", dev, wkey);
    fclose(f);
    return 1;
}

static int is_device_token(const char *s) {
    return s && strncmp(s, "rfp1.", 5) == 0;
}

/* ---------- High-Level Portal Operations ---------- */

static const char *portal_error_text(const char *code) {
    if (!code || !code[0]) return "Sign-in failed.";
    if (strcmp(code, "invalid") == 0) return "Incorrect username, password, or 2FA code.";
    if (strcmp(code, "locked") == 0 || strcmp(code, "totp-locked") == 0)
        return "Too many failed attempts. Wait 15 minutes and try again.";
    if (strcmp(code, "totp-expired") == 0) return "2FA session expired. Please try again.";
    if (strcmp(code, "no-player") == 0)
        return "No game save exists for this account yet. Start playing on this account first.";
    if (strcmp(code, "taken") == 0) return "That username is taken.";
    if (strcmp(code, "username-length") == 0) return "A username needs 3 to 24 characters.";
    if (strcmp(code, "username-characters") == 0)
        return "A username may only use letters, digits, dots, dashes and underscores.";
    if (strcmp(code, "password-short") == 0) return "The password is too short. Use at least 10 characters.";
    if (strcmp(code, "password-long") == 0) return "The password is too long.";
    if (strcmp(code, "password-is-username") == 0) return "The password can't be the username.";
    if (strcmp(code, "password-mismatch") == 0) return "The two passwords are different.";
    return "Server rejected the request.";
}

static int rf_check_portal(rf_session_t *sess, char *srv_name, size_t name_cap, char *err, size_t err_cap) {
    rf_resp_t resp;
    if (!rf_http_req(sess, L"GET", "/shell/config", NULL, NULL, 0, &resp, err, err_cap)) return 0;
    if (resp.status != 200) {
        rf_buf_free(&resp.body);
        snprintf(err, err_cap, "This server does not look like a Reflipped server (HTTP %lu on /shell/config).", resp.status);
        return 0;
    }
    int is_rf = 0, portal = 0;
    json_get_int_field(resp.body.data, "reflipped", &is_rf);
    json_get_int_field(resp.body.data, "portal", &portal);
    if (!json_get_string(resp.body.data, "name", srv_name, name_cap)) {
        strncpy(srv_name, "Reflipped", name_cap - 1);
    }
    rf_buf_free(&resp.body);
    if (is_rf != 1 || portal != 1) {
        snprintf(err, err_cap, "This server does not have Reflipped account login enabled.");
        return 0;
    }
    return 1;
}

static int rf_portal_login_full(
    rf_session_t *sess,
    const char *username,
    const char *password,
    const char *totp_code,
    int *out_need_totp,
    char *err,
    size_t err_cap
) {
    *out_need_totp = 0;
    rf_buf_t form;
    rf_buf_init(&form, 256);
    rf_buf_append(&form, "username=");
    rf_buf_append_urlencode(&form, username);
    rf_buf_append(&form, "&password=");
    rf_buf_append_urlencode(&form, password);

    rf_resp_t resp;
    int ok = rf_http_req(sess, L"POST", "/portal/login",
                         "application/x-www-form-urlencoded", form.data, form.len, &resp, err, err_cap);
    if (form.data) SecureZeroMemory(form.data, form.len);
    rf_buf_free(&form);
    if (!ok) return 0;

    if (resp.status == 429) {
        rf_buf_free(&resp.body);
        snprintf(err, err_cap, "Too many requests. Please wait a moment and try again.");
        return 0;
    }
    if (resp.status != 302 && resp.status != 303) {
        rf_buf_free(&resp.body);
        snprintf(err, err_cap, "Unexpected login response (HTTP %lu).", resp.status);
        return 0;
    }

    char loc[1024];
    strncpy(loc, resp.location, sizeof(loc) - 1);
    loc[sizeof(loc) - 1] = '\0';
    rf_buf_free(&resp.body);

    char qerr[64];
    if (extract_query_param(loc, "error", qerr, sizeof(qerr))) {
        snprintf(err, err_cap, "%s", portal_error_text(qerr));
        return 0;
    }

    /* TOTP two-step login requested */
    if (strstr(loc, "/portal/login/totp")) {
        if (!totp_code || !totp_code[0]) {
            *out_need_totp = 1;
            snprintf(err, err_cap, "Two-step login is enabled. Enter your 6-digit authenticator code and click again.");
            return 0;
        }
        if (!rf_http_req(sess, L"GET", "/portal/login/totp", NULL, NULL, 0, &resp, err, err_cap)) return 0;
        char csrf[128] = "";
        int got_csrf = (resp.status == 200) && extract_csrf_from_html(resp.body.data, csrf, sizeof(csrf));
        rf_buf_free(&resp.body);
        if (!got_csrf) {
            snprintf(err, err_cap, "Could not read 2FA verification token from server.");
            return 0;
        }

        rf_buf_init(&form, 128);
        rf_buf_append(&form, "code=");
        rf_buf_append_urlencode(&form, totp_code);
        rf_buf_append(&form, "&csrf=");
        rf_buf_append_urlencode(&form, csrf);
        ok = rf_http_req(sess, L"POST", "/portal/login/totp",
                         "application/x-www-form-urlencoded", form.data, form.len, &resp, err, err_cap);
        rf_buf_free(&form);
        if (!ok) return 0;

        strncpy(loc, resp.location, sizeof(loc) - 1);
        loc[sizeof(loc) - 1] = '\0';
        DWORD st = resp.status;
        rf_buf_free(&resp.body);

        if (st != 302 && st != 303) {
            snprintf(err, err_cap, "Unexpected 2FA response (HTTP %lu).", st);
            return 0;
        }
        if (extract_query_param(loc, "error", qerr, sizeof(qerr))) {
            snprintf(err, err_cap, "%s", portal_error_text(qerr));
            return 0;
        }
        if (strstr(loc, "/portal/login/totp")) {
            *out_need_totp = 1;
            snprintf(err, err_cap, "Incorrect 2FA code. Please try again.");
            return 0;
        }
    }

    return 1;
}

/* Creates the account; on success the session is logged in to it. */
static int rf_portal_register(rf_session_t *sess, const char *username, const char *password, char *err, size_t err_cap) {
    rf_buf_t form;
    rf_buf_init(&form, 1024);
    rf_buf_append(&form, "username=");
    rf_buf_append_urlencode(&form, username);
    rf_buf_append(&form, "&password=");
    rf_buf_append_urlencode(&form, password);
    rf_buf_append(&form, "&confirm="); /* the dialog already compared the two fields */
    rf_buf_append_urlencode(&form, password);

    rf_resp_t resp;
    int ok = rf_http_req(sess, L"POST", "/portal/register",
                         "application/x-www-form-urlencoded", form.data, form.len, &resp, err, err_cap);
    if (form.data) SecureZeroMemory(form.data, form.len);
    rf_buf_free(&form);
    if (!ok) return 0;
    rf_buf_free(&resp.body);

    char qerr[64];
    if (resp.status == 429) {
        snprintf(err, err_cap, "Too many requests. Please wait a moment and try again.");
    } else if (resp.status != 302 && resp.status != 303) {
        snprintf(err, err_cap, "Unexpected sign-up response (HTTP %lu).", resp.status);
    } else if (extract_query_param(resp.location, "error", qerr, sizeof(qerr))) {
        snprintf(err, err_cap, "%s", portal_error_text(qerr));
    } else if (strstr(resp.location, "/portal/login")) {
        snprintf(err, err_cap, "Sign-up is closed on this server. Ask the person who runs it for an account.");
    } else {
        return 1;
    }
    return 0;
}

static int rf_exchange_shell_token(
    rf_session_t *sess,
    const char *guest_key,
    char *out_token,
    size_t token_cap,
    char *out_player_id,
    size_t pid_cap,
    char *err,
    size_t err_cap
) {
    rf_resp_t resp;
    if (!rf_http_req(sess, L"GET", "/portal/shell", NULL, NULL, 0, &resp, err, err_cap)) return 0;
    char csrf[128] = "";
    int got_csrf = (resp.status == 200) && extract_csrf_from_html(resp.body.data, csrf, sizeof(csrf));
    DWORD st = resp.status;
    rf_buf_free(&resp.body);
    if (!got_csrf) {
        snprintf(err, err_cap, "Could not start device sign-in (HTTP %lu on /portal/shell).", st);
        return 0;
    }

    rf_buf_t form;
    rf_buf_init(&form, 128);
    rf_buf_append(&form, "csrf=");
    rf_buf_append_urlencode(&form, csrf);
    int ok = rf_http_req(sess, L"POST", "/portal/shell",
                         "application/x-www-form-urlencoded", form.data, form.len, &resp, err, err_cap);
    rf_buf_free(&form);
    if (!ok) return 0;

    char code[128] = "";
    int got_code = (resp.status == 302 || resp.status == 303) &&
                   extract_query_param(resp.location, "code", code, sizeof(code));
    rf_buf_free(&resp.body);
    if (!got_code) {
        snprintf(err, err_cap, "Server did not return a device sign-in code.");
        return 0;
    }

    rf_buf_t jbody;
    rf_buf_init(&jbody, 256);
    rf_buf_append(&jbody, "{\"code\":\"");
    rf_buf_append_json_esc(&jbody, code);
    if (guest_key && guest_key[0] && !is_device_token(guest_key)) {
        rf_buf_append(&jbody, "\",\"whiteKey\":\"");
        rf_buf_append_json_esc(&jbody, guest_key);
    }
    rf_buf_append(&jbody, "\",\"appId\":\"" RF_APP_ID "\"}");

    ok = rf_http_req(sess, L"POST", "/portal/shell/token",
                     "application/json", jbody.data, jbody.len, &resp, err, err_cap);
    rf_buf_free(&jbody);
    if (!ok) return 0;

    if (resp.status != 200) {
        rf_buf_free(&resp.body);
        snprintf(err, err_cap, "Token exchange failed (HTTP %lu).", resp.status);
        return 0;
    }

    int got_tok = json_get_string(resp.body.data, "deviceToken", out_token, token_cap);
    if (!json_get_string(resp.body.data, "playerId", out_player_id, pid_cap)) {
        out_player_id[0] = '\0';
    }
    rf_buf_free(&resp.body);
    if (!got_tok || !out_token[0]) {
        snprintf(err, err_cap, "Server returned an invalid device token.");
        return 0;
    }
    return 1;
}

static int rf_fetch_save(
    rf_session_t *sess,
    char **out_data,
    size_t *out_len,
    char *out_filename,
    size_t fname_cap,
    char *err,
    size_t err_cap
) {
    *out_data = NULL;
    *out_len = 0;
    rf_resp_t resp;
    if (!rf_http_req(sess, L"GET", "/portal/save", NULL, NULL, 0, &resp, err, err_cap)) return 0;

    if (resp.status == 302 || resp.status == 303) {
        char qerr[64];
        if (extract_query_param(resp.location, "error", qerr, sizeof(qerr))) {
            snprintf(err, err_cap, "%s", portal_error_text(qerr));
        } else {
            snprintf(err, err_cap, "Could not download save (redirected to %.180s).", resp.location);
        }
        rf_buf_free(&resp.body);
        return 0;
    }
    if (resp.status != 200) {
        rf_buf_free(&resp.body);
        snprintf(err, err_cap, "Save download failed (HTTP %lu).", resp.status);
        return 0;
    }

    extract_filename_from_disposition(resp.content_disp, out_filename, fname_cap);
    *out_data = resp.body.data;
    *out_len = resp.body.len;
    /* caller takes ownership of resp.body.data */
    return 1;
}

static void rf_shell_logout_best_effort(const char *server_url, const char *device_token) {
    if (!server_url || !server_url[0] || !device_token || !device_token[0]) return;
    rf_session_t sess;
    rf_session_init(&sess, server_url);
    rf_buf_t jbody;
    rf_buf_init(&jbody, 128);
    rf_buf_append(&jbody, "{\"deviceToken\":\"");
    rf_buf_append_json_esc(&jbody, device_token);
    rf_buf_append(&jbody, "\"}");
    rf_resp_t resp;
    char err[128];
    if (rf_http_req(&sess, L"POST", "/portal/shell/logout",
                    "application/json", jbody.data, jbody.len, &resp, err, sizeof(err))) {
        rf_buf_free(&resp.body);
    }
    rf_buf_free(&jbody);
}

/* The ID of this PC's guest save, from the same request the game sends at launch; 0 if the server can't tell. */
static int rf_guest_player_id(rf_session_t *sess, const char *dev, const char *guest_key, char *out, size_t cap) {
    rf_buf_t b;
    rf_buf_init(&b, 256);
    rf_buf_append(&b, "{\"appId\":\"" RF_APP_ID "\",\"deviceId\":\"");
    rf_buf_append_json_esc(&b, dev);
    rf_buf_append(&b, "\",\"serialNo\":\"wf-windows-pc\",\"whiteKey\":\"");
    rf_buf_append_json_esc(&b, guest_key);
    rf_buf_append(&b, "\",\"lang\":\"en\",\"country\":\"US\"}");
    rf_resp_t resp;
    char err[256];
    out[0] = '\0';
    if (rf_http_req(sess, L"POST", "/openapi/service/v4/auth/loginDevice", "application/json", b.data, b.len, &resp, err, sizeof(err))) {
        if (resp.status != 200 || !json_get_string(resp.body.data, "playerId", out, cap)) out[0] = '\0';
        rf_buf_free(&resp.body);
    }
    rf_buf_free(&b);
    return out[0] != '\0';
}

/* ---------- Public Status Summary ---------- */

void reflipped_get_status_summary(const char *ini_path, wchar_t *out, size_t cap, int *out_signed_in) {
    if (out_signed_in) *out_signed_in = 0;
    if (!out || cap == 0) return;
    out[0] = L'\0';

    char tok[128] = "", user[64] = "", pid[64] = "", srv[256] = "";
    if (ini_path && ini_path[0]) {
        GetPrivateProfileStringA(rf_section(), "device_token", "", tok, sizeof(tok), ini_path);
        GetPrivateProfileStringA(rf_section(), "username", "", user, sizeof(user), ini_path);
        GetPrivateProfileStringA(rf_section(), "player_id", "", pid, sizeof(pid), ini_path);
        GetPrivateProfileStringA(rf_section(), "server_url", "", srv, sizeof(srv), ini_path);
    }

    char dev[128], wkey[128];
    read_device_file(dev, sizeof(dev), wkey, sizeof(wkey));

    if (tok[0] && is_device_token(wkey) && strcmp(tok, wkey) == 0) {
        if (out_signed_in) *out_signed_in = 1;
        wchar_t wu[64], wp[64];
        utf8_to_wide(user[0] ? user : "Account", wu, 64);
        utf8_to_wide(pid, wp, 64);
        if (wp[0]) {
            swprintf(out, cap, L"Signed in as %ls (ID %ls)", wu, wp);
        } else {
            swprintf(out, cap, L"Signed in as %ls", wu);
        }
    } else if (is_device_token(wkey)) {
        if (out_signed_in) *out_signed_in = 1;
        wcsncpy(out, L"Signed in with Reflipped account", cap - 1);
        out[cap - 1] = L'\0';
    } else {
        wcsncpy(out, L"Not signed in (using local guest device ID)", cap - 1);
        out[cap - 1] = L'\0';
    }
}

/* ---------- Modal Dialog State & Worker Thread ---------- */

typedef struct {
    int action;
    char server_url[512];
    char username[64];
    char password[256];
    char totp[16];
    char ini_path[MAX_PATH + 32];
    HWND hDlg;
} rf_job_t;

typedef struct {
    int action;
    int ok;
    int need_totp;
    int registered; /* the account now exists, even if syncing it failed */
    char server_url[512];
    char server_name[128];
    char username[64];
    char player_id[64];
    char error[256];
    char filename[128];
    char *save_data;
    size_t save_len;
} rf_result_t;

typedef struct {
    HWND hDlg;
    HWND hServer;
    HWND hUser;
    HWND hPass;
    HWND hTotpLbl;
    HWND hTotp;
    HWND hConfirm;
    HWND hMode;
    HWND hStatus;
    HWND hSync;
    HWND hSave;
    HWND hSignOut;
    HWND hClose;
    HWND hMegaBtn;
    int dpi;
    int busy;
    int changed;
    int done;
    int need_totp_shown;
    int signup; /* showing the create-account form */
    char ini_path[MAX_PATH + 32];
    char orig_server_url[512];
    char out_new_server[512];
    char out_new_cdn[512];
    HFONT font;
    HFONT font_bold;
    HFONT font_small;
    HFONT font_title;
} rf_dlg_state_t;

static rf_dlg_state_t *g_rf = NULL;

static DWORD WINAPI rf_worker_proc(LPVOID param) {
    rf_job_t *job = (rf_job_t *)param;
    rf_result_t *res = (rf_result_t *)calloc(1, sizeof(rf_result_t));
    if (!res) {
        SecureZeroMemory(job->password, sizeof(job->password));
        free(job);
        return 0;
    }
    res->action = job->action;
    normalize_server_url(job->server_url, res->server_url, sizeof(res->server_url));
    rf_copy(res->username, sizeof(res->username), job->username);

    if (job->action == RF_ACTION_LOGOUT) {
        char tok[128] = "", srv[512] = "", guest[128] = "";
        GetPrivateProfileStringA(rf_section(), "device_token", "", tok, sizeof(tok), job->ini_path);
        GetPrivateProfileStringA(rf_section(), "server_url", "", srv, sizeof(srv), job->ini_path);
        GetPrivateProfileStringA(rf_section(), "guest_white_key", "", guest, sizeof(guest), job->ini_path);

        char dev[128], wkey[128];
        read_device_file(dev, sizeof(dev), wkey, sizeof(wkey));
        if (!tok[0] && is_device_token(wkey)) {
            rf_copy(tok, sizeof(tok), wkey);
        }
        if (!srv[0]) {
            rf_copy(srv, sizeof(srv), res->server_url);
        }

        if (tok[0] && srv[0]) {
            rf_shell_logout_best_effort(srv, tok);
        }

        if (!dev[0]) gen_uuid_v4(dev, sizeof(dev));
        if (!guest[0] || is_device_token(guest)) {
            strncpy(guest, dev, sizeof(guest) - 1);
            guest[sizeof(guest) - 1] = '\0';
        }
        write_device_file(dev, guest);

        WritePrivateProfileStringA(rf_section(), "device_token", NULL, job->ini_path);
        WritePrivateProfileStringA(rf_section(), "player_id", NULL, job->ini_path);
        WritePrivateProfileStringA(rf_section(), "username", NULL, job->ini_path);
        WritePrivateProfileStringA(rf_section(), "server_url", NULL, job->ini_path);
        res->ok = 1;
    } else {
        rf_session_t sess;
        rf_session_init(&sess, res->server_url);

        if (!rf_check_portal(&sess, res->server_name, sizeof(res->server_name), res->error, sizeof(res->error))) {
            goto finish;
        }
        /* Which save this PC plays as a guest, so signing in never swaps it for another one unasked */
        char guest_id[64] = "";
        if (job->action != RF_ACTION_SAVE) {
            char gdev[128], gkey[128];
            read_device_file(gdev, sizeof(gdev), gkey, sizeof(gkey));
            if (gdev[0] && gkey[0] && !is_device_token(gkey) &&
                !rf_guest_player_id(&sess, gdev, gkey, guest_id, sizeof(guest_id))) {
                snprintf(res->error, sizeof(res->error), "Could not check this PC's save. Nothing was changed; try again.");
                goto finish;
            }
        }
        if (job->action == RF_ACTION_REGISTER && guest_id[0]) {
            wchar_t wid[64], q[320];
            utf8_to_wide(guest_id, wid, 64);
            swprintf(q, 320, L"The save on this PC (ID %ls) will be attached to the new account.\n\nContinue?", wid);
            if (MessageBoxW(job->hDlg, q, L"Create Account", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) {
                snprintf(res->error, sizeof(res->error), "Cancelled. Nothing was changed.");
                goto finish;
            }
        }

        if (job->action == RF_ACTION_REGISTER) {
            if (!rf_portal_register(&sess, job->username, job->password, res->error, sizeof(res->error))) goto finish;
            res->registered = 1;
        } else if (!rf_portal_login_full(&sess, job->username, job->password, job->totp,
                                         &res->need_totp, res->error, sizeof(res->error))) {
            goto finish;
        }

        if (job->action == RF_ACTION_SYNC || job->action == RF_ACTION_REGISTER) {
            char dev[128], wkey[128], prev_guest[128] = "";
            read_device_file(dev, sizeof(dev), wkey, sizeof(wkey));
            if (!dev[0]) gen_uuid_v4(dev, sizeof(dev));

            /* Preserve the previous non-token key so Sign Out can restore it */
            if (wkey[0] && !is_device_token(wkey)) {
                rf_copy(prev_guest, sizeof(prev_guest), wkey);
            } else {
                GetPrivateProfileStringA(rf_section(), "guest_white_key", "", prev_guest, sizeof(prev_guest), job->ini_path);
            }

            char new_tok[128] = "";
            if (!rf_exchange_shell_token(&sess, prev_guest[0] ? prev_guest : dev,
                                         new_tok, sizeof(new_tok),
                                         res->player_id, sizeof(res->player_id),
                                         res->error, sizeof(res->error))) {
                goto finish;
            }

            if (guest_id[0] && strcmp(guest_id, res->player_id) != 0) {
                wchar_t wold[64], wnew[64], q[512];
                utf8_to_wide(guest_id, wold, 64);
                utf8_to_wide(res->player_id, wnew, 64);
                swprintf(q, 512,
                         L"This account uses a different save (ID %ls), not the one on this PC (ID %ls).\n\n"
                         L"Switch this PC to save %ls?\n\nChoose No to keep playing save %ls as a guest.",
                         wnew, wold, wnew, wold);
                if (MessageBoxW(job->hDlg, q, L"Different Save", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) {
                    rf_shell_logout_best_effort(res->server_url, new_tok);
                    res->registered = 0;
                    snprintf(res->error, sizeof(res->error), "Not switched. This PC still plays save %.60s.", guest_id);
                    goto finish;
                }
            }

            if (prev_guest[0] && !is_device_token(prev_guest)) {
                WritePrivateProfileStringA(rf_section(), "guest_white_key", prev_guest, job->ini_path);
            }
            if (!write_device_file(dev, new_tok)) {
                snprintf(res->error, sizeof(res->error), "Signed in, but failed to write starpoint_device.txt.");
                goto finish;
            }
            WritePrivateProfileStringA(rf_section(), "device_token", new_tok, job->ini_path);
            WritePrivateProfileStringA(rf_section(), "player_id", res->player_id, job->ini_path);
            WritePrivateProfileStringA(rf_section(), "username", job->username, job->ini_path);
            WritePrivateProfileStringA(rf_section(), "server_url", res->server_url, job->ini_path);
            res->ok = 1;
        } else if (job->action == RF_ACTION_SAVE) {
            if (!rf_fetch_save(&sess, &res->save_data, &res->save_len,
                               res->filename, sizeof(res->filename),
                               res->error, sizeof(res->error))) {
                goto finish;
            }
            res->ok = 1;
        }
    }

finish:
    SecureZeroMemory(job->password, sizeof(job->password));
    PostMessageW(job->hDlg, WM_RF_DONE, 0, (LPARAM)res);
    free(job);
    return 0;
}

static void rf_set_status(const wchar_t *msg, COLORREF clr) {
    if (!g_rf || !g_rf->hStatus) return;
    SetPropW(g_rf->hStatus, L"wf_clr", (HANDLE)(INT_PTR)clr);
    SetWindowTextW(g_rf->hStatus, msg);
    InvalidateRect(g_rf->hStatus, NULL, TRUE);
}

static void rf_update_controls(void) {
    if (!g_rf) return;
    int idle = !g_rf->busy;
    int signed_in = 0;
    wchar_t dummy[160];
    reflipped_get_status_summary(g_rf->ini_path, dummy, 160, &signed_in);

    EnableWindow(g_rf->hServer, idle);
    EnableWindow(g_rf->hUser, idle);
    EnableWindow(g_rf->hPass, idle);
    EnableWindow(g_rf->hTotp, idle);
    EnableWindow(g_rf->hConfirm, idle);
    EnableWindow(g_rf->hMode, idle);
    EnableWindow(g_rf->hSync, idle);
    EnableWindow(g_rf->hSave, idle);
    EnableWindow(g_rf->hSignOut, idle && signed_in);
    EnableWindow(g_rf->hMegaBtn, idle);
    EnableWindow(g_rf->hClose, idle);
}

/* Swaps the card between signing in and creating an account; the server, username and password fields are shared. */
static void rf_set_signup(int signup) {
    g_rf->signup = signup;
    SetWindowTextW(g_rf->hConfirm, L"");
    SetWindowTextW(g_rf->hTotp, L"");
    SetWindowTextW(g_rf->hTotpLbl, signup ? L"Password again (at least 10 characters)" : L"2FA Code (only if enabled on account)");
    SetWindowTextW(g_rf->hMode, signup ? L"Back to sign in" : L"New here? Create an account");
    SetWindowTextW(g_rf->hSync, signup ? L"Create Account" : L"Sign In & Sync Account");
    ShowWindow(g_rf->hTotp, signup ? SW_HIDE : SW_SHOW);
    ShowWindow(g_rf->hConfirm, signup ? SW_SHOW : SW_HIDE);
    ShowWindow(g_rf->hSave, signup ? SW_HIDE : SW_SHOW);

    int iw = wf_sc(468, g_rf->dpi) - wf_sc(20, g_rf->dpi) * 2 - wf_sc(32, g_rf->dpi);
    SetWindowPos(g_rf->hSync, NULL, 0, 0, signup ? iw : (iw - wf_sc(10, g_rf->dpi)) / 2, wf_sc(42, g_rf->dpi),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(g_rf->hSync, NULL, TRUE);
    InvalidateRect(g_rf->hDlg, NULL, TRUE);
}

static void rf_start_action(int action) {
    if (!g_rf || g_rf->busy) return;
    rf_job_t *job = (rf_job_t *)calloc(1, sizeof(rf_job_t));
    if (!job) return;
    job->action = action;
    job->hDlg = g_rf->hDlg;
    rf_copy(job->ini_path, sizeof(job->ini_path), g_rf->ini_path);

    wchar_t wbuf[512];
    GetWindowTextW(g_rf->hServer, wbuf, 511);
    wide_to_utf8(wbuf, job->server_url, sizeof(job->server_url));
    trim_inplace(job->server_url);

    if (action != RF_ACTION_LOGOUT) {
        if (!job->server_url[0]) {
            rf_set_status(L"Enter a Reflipped server URL.", WF_CLR_DANGER);
            free(job);
            return;
        }
        GetWindowTextW(g_rf->hUser, wbuf, 63);
        wide_to_utf8(wbuf, job->username, sizeof(job->username));
        trim_inplace(job->username);
        GetWindowTextW(g_rf->hPass, wbuf, 255);
        wide_to_utf8(wbuf, job->password, sizeof(job->password));
        GetWindowTextW(g_rf->hTotp, wbuf, 15);
        wide_to_utf8(wbuf, job->totp, sizeof(job->totp));
        trim_inplace(job->totp);

        if (!job->username[0] || !job->password[0]) {
            SecureZeroMemory(job->password, sizeof(job->password));
            rf_set_status(L"Enter both your username and password.", WF_CLR_DANGER);
            free(job);
            return;
        }

        if (action == RF_ACTION_REGISTER) {
            wchar_t wconf[512];
            GetWindowTextW(g_rf->hPass, wbuf, 512);
            GetWindowTextW(g_rf->hConfirm, wconf, 512);
            const wchar_t *problem = wcscmp(wbuf, wconf) != 0 ? L"The two passwords are different."
                                   : wcslen(wbuf) > 80 ? L"Use a password of at most 80 characters." /* fits job->password as UTF-8 */
                                   : NULL;
            SecureZeroMemory(wbuf, sizeof(wbuf));
            SecureZeroMemory(wconf, sizeof(wconf));
            int signed_in = 0;
            wchar_t who[160];
            reflipped_get_status_summary(g_rf->ini_path, who, 160, &signed_in);
            if (problem) {
                rf_set_status(problem, WF_CLR_DANGER);
            } else if (signed_in && MessageBoxW(
                           g_rf->hDlg,
                           L"This PC is already signed in to an account.\n\n"
                           L"Creating a new one switches this PC to it. Your current account and its save stay on the "
                           L"server; sign in again to go back.\n\nContinue?",
                           L"Create Account", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) {
                problem = L"";
            }
            if (problem) {
                SecureZeroMemory(job->password, sizeof(job->password));
                free(job);
                return;
            }
        }

        if (action == RF_ACTION_SYNC) {
            int ans = MessageBoxW(
                g_rf->hDlg,
                L"Signing in moves your account's active save session to this PC.\n\n"
                L"Your phone or other device will be signed out until you log in there again.\n"
                L"(If you only want a backup file without signing out your phone, click Cancel and use \"Download Save (.json)\".)\n\n"
                L"Continue?",
                L"Sync Account to PC",
                MB_OKCANCEL | MB_ICONINFORMATION
            );
            if (ans != IDOK) {
                SecureZeroMemory(job->password, sizeof(job->password));
                free(job);
                return;
            }
        }
    }

    g_rf->busy = 1;
    rf_update_controls();
    if (action == RF_ACTION_SYNC) rf_set_status(L"Connecting and syncing account...", WF_CLR_AMBER);
    else if (action == RF_ACTION_REGISTER) rf_set_status(L"Creating your account...", WF_CLR_AMBER);
    else if (action == RF_ACTION_SAVE) rf_set_status(L"Signing in and downloading save file...", WF_CLR_AMBER);
    else rf_set_status(L"Signing out and restoring local guest ID...", WF_CLR_AMBER);

    HANDLE hThread = CreateThread(NULL, 0, rf_worker_proc, job, 0, NULL);
    if (hThread) {
        CloseHandle(hThread);
    } else {
        g_rf->busy = 0;
        SecureZeroMemory(job->password, sizeof(job->password));
        free(job);
        rf_update_controls();
        rf_set_status(L"Failed to start background task.", WF_CLR_DANGER);
    }
}

static void rf_save_dialog_write(HWND hwnd, const char *filename, const char *data, size_t len) {
    wchar_t path[MAX_PATH] = {0};
    utf8_to_wide(filename[0] ? filename : "reflipped-save.json", path, MAX_PATH);

    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"JSON Save Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"json";
    ofn.lpstrTitle = L"Save Reflipped Save File";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetSaveFileNameW(&ofn)) {
        rf_set_status(L"Save cancelled.", WF_CLR_MUTED);
        return;
    }

    HANDLE hf = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) {
        rf_set_status(L"Could not write save file to disk.", WF_CLR_DANGER);
        return;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(hf, data, (DWORD)len, &written, NULL);
    CloseHandle(hf);
    if (ok && written == len) {
        wchar_t msg[256];
        swprintf(msg, 256, L"Saved %lu KB to disk.", (unsigned long)((len + 1023) / 1024));
        rf_set_status(msg, WF_CLR_GREEN);
    } else {
        rf_set_status(L"Failed writing complete save file.", WF_CLR_DANGER);
    }
}

static LRESULT CALLBACK rf_dlg_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            if (!g_rf) break;
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            int d = g_rf->dpi;
            wf_fill_rect(hdc, 0, 0, rc.right, rc.bottom, WF_CLR_BG);
            SetBkMode(hdc, TRANSPARENT);

            int pad = wf_sc(20, d);
            int cw = rc.right - pad * 2;
            HGDIOBJ of = SelectObject(hdc, g_rf->font_title);
            SetTextColor(hdc, WF_CLR_TEXT);
            RECT tr = { pad, wf_sc(14, d), pad + cw, wf_sc(38, d) };
            DrawTextW(hdc, L"Reflipped Account & Save", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            SelectObject(hdc, g_rf->font_small);
            SetTextColor(hdc, WF_CLR_MUTED);
            RECT sub = { pad, wf_sc(38, d), pad + cw, wf_sc(56, d) };
            DrawTextW(hdc, L"Sync your Megaflipped / Reflipped save to PC or download a .json backup.",
                      -1, &sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            wf_draw_card(hdc, pad, wf_sc(64, d), cw, wf_sc(256, d), d);
            wf_draw_input_box(hdc, g_rf->hServer, hwnd, d);
            wf_draw_input_box(hdc, g_rf->hUser, hwnd, d);
            wf_draw_input_box(hdc, g_rf->hPass, hwnd, d);
            wf_draw_input_box(hdc, g_rf->signup ? g_rf->hConfirm : g_rf->hTotp, hwnd, d);

            SelectObject(hdc, of);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wp;
            HWND ctrl = (HWND)lp;
            COLORREF clr = g_rf && ctrl == g_rf->hStatus ? (COLORREF)(INT_PTR)GetPropW(ctrl, L"wf_clr") : 0;
            SetBkColor(hdc, WF_CLR_CARD);
            SetTextColor(hdc, clr ? clr : IsWindowEnabled(ctrl) ? WF_CLR_MUTED : WF_CLR_FAINT);
            return (LRESULT)wf_dc_brush(hdc, WF_CLR_CARD);
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, WF_CLR_FIELD);
            SetTextColor(hdc, WF_CLR_TEXT);
            return (LRESULT)wf_dc_brush(hdc, WF_CLR_FIELD);
        }
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lp;
            if (dis->CtlType == ODT_BUTTON && g_rf) {
                COLORREF bg = (dis->CtlID == ID_RF_CLOSE || dis->CtlID == ID_RF_SIGNOUT) ? WF_CLR_BG : WF_CLR_CARD;
                wf_draw_button(dis, g_rf->dpi, bg);
                return TRUE;
            }
            break;
        }
        case WM_RF_DONE: {
            rf_result_t *res = (rf_result_t *)lp;
            if (g_rf && res) {
                g_rf->busy = 0;
                if (!res->ok) {
                    wchar_t werr[320];
                    utf8_to_wide(res->error, werr, 320);
                    if (res->registered) {
                        /* a second sign-up would only say "taken": go on from the sign-in form */
                        wcscpy(werr, L"Account created, but not synced. Click Sign In to retry.");
                        rf_set_signup(0);
                    }
                    rf_set_status(werr, WF_CLR_DANGER);
                    if (res->need_totp) {
                        SetFocus(g_rf->hTotp);
                    }
                } else if (res->action == RF_ACTION_SYNC || res->action == RF_ACTION_REGISTER) {
                    g_rf->changed = 1;
                    SetWindowTextW(g_rf->hPass, L"");
                    SetWindowTextW(g_rf->hTotp, L"");
                    wchar_t wu[64], wp[64], ws[128], msg[320];
                    utf8_to_wide(res->username, wu, 64);
                    utf8_to_wide(res->player_id, wp, 64);
                    utf8_to_wide(res->server_name, ws, 128);
                    swprintf(msg, 320, res->registered ? L"Created and signed in as %ls (ID %ls) on %ls!"
                                                    : L"Synced %ls (ID %ls) on %ls!", wu, wp[0] ? wp : L"?", ws);
                    if (res->registered) rf_set_signup(0);
                    rf_set_status(msg, WF_CLR_GREEN);

                    if (_stricmp(res->server_url, g_rf->orig_server_url) != 0) {
                        wchar_t wnew[512], q[640];
                        utf8_to_wide(res->server_url, wnew, 512);
                        swprintf(q, 640,
                                 L"Your account is now synced to this PC.\n\n"
                                 L"Switch the launcher's Server URL to:\n%ls ?", wnew);
                        if (MessageBoxW(hwnd, q, L"Switch Server URL?", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                            rf_copy(g_rf->out_new_server, sizeof(g_rf->out_new_server), res->server_url);
                            snprintf(g_rf->out_new_cdn, sizeof(g_rf->out_new_cdn),
                                     "%.480s/patch/Live/2.0.0", res->server_url);
                            rf_copy(g_rf->orig_server_url, sizeof(g_rf->orig_server_url), res->server_url);
                        }
                    }
                } else if (res->action == RF_ACTION_SAVE) {
                    SetWindowTextW(g_rf->hPass, L"");
                    SetWindowTextW(g_rf->hTotp, L"");
                    rf_save_dialog_write(hwnd, res->filename, res->save_data, res->save_len);
                } else if (res->action == RF_ACTION_LOGOUT) {
                    g_rf->changed = 1;
                    rf_set_status(L"Signed out. Restored local guest device ID.", WF_CLR_GREEN);
                }
                if (res->save_data) free(res->save_data);
                free(res);
                rf_update_controls();
            } else if (res) {
                if (res->save_data) free(res->save_data);
                free(res);
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_RF_MEGA_BTN && g_rf) {
                wchar_t wurl[256];
                utf8_to_wide(WF_MEGAFLIPPED_URL, wurl, 256);
                SetWindowTextW(g_rf->hServer, wurl);
            } else if (id == ID_RF_SYNC) {
                if (g_rf) rf_start_action(g_rf->signup ? RF_ACTION_REGISTER : RF_ACTION_SYNC);
            } else if (id == ID_RF_MODE && g_rf && !g_rf->busy) {
                rf_set_signup(!g_rf->signup);
                wchar_t line[160];
                int signed_in = 0;
                GetWindowTextW(g_rf->hServer, line, 160);
                if (g_rf->signup && _wcsnicmp(line, L"https://", 8) != 0) {
                    rf_set_status(L"Not encrypted: use a password you don't use elsewhere.", WF_CLR_AMBER);
                } else {
                    reflipped_get_status_summary(g_rf->ini_path, line, 160, &signed_in);
                    rf_set_status(line, signed_in ? WF_CLR_GREEN : WF_CLR_MUTED);
                }
                SetFocus(g_rf->hUser);
            } else if (id == ID_RF_DL_SAVE) {
                rf_start_action(RF_ACTION_SAVE);
            } else if (id == ID_RF_SIGNOUT) {
                if (g_rf && !g_rf->busy) {
                    int ans = MessageBoxW(
                        hwnd,
                        L"Sign out from this PC and restore your local guest device ID?\n\n"
                        L"Your account save stays safe on the server.",
                        L"Sign Out",
                        MB_OKCANCEL | MB_ICONQUESTION
                    );
                    if (ans == IDOK) rf_start_action(RF_ACTION_LOGOUT);
                }
            } else if (id == ID_RF_CLOSE) {
                if (g_rf && !g_rf->busy) g_rf->done = 1;
            }
            return 0;
        }
        case WM_CLOSE:
            if (g_rf && !g_rf->busy) g_rf->done = 1;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND rf_add(HWND parent, HFONT font, const wchar_t *cls, const wchar_t *txt,
                   DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (c && font) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}

int reflipped_show_dialog(
    HWND parent,
    const char *server_url_utf8,
    const char *ini_path,
    int dpi,
    HFONT font,
    HFONT font_bold,
    HFONT font_small,
    HFONT font_title,
    char *out_new_server_utf8,
    size_t out_new_server_cap,
    char *out_new_cdn_utf8,
    size_t out_new_cdn_cap
) {
    if (out_new_server_utf8 && out_new_server_cap > 0) out_new_server_utf8[0] = '\0';
    if (out_new_cdn_utf8 && out_new_cdn_cap > 0) out_new_cdn_utf8[0] = '\0';

    static int reg = 0;
    if (!reg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = rf_dlg_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.lpszClassName = L"WFReflippedDlg";
        RegisterClassExW(&wc);
        reg = 1;
    }

    rf_dlg_state_t st;
    ZeroMemory(&st, sizeof(st));
    st.dpi = dpi;
    st.font = font;
    st.font_bold = font_bold;
    st.font_small = font_small;
    st.font_title = font_title;
    if (ini_path) strncpy(st.ini_path, ini_path, sizeof(st.ini_path) - 1);
    normalize_server_url(server_url_utf8, st.orig_server_url, sizeof(st.orig_server_url));
    g_rf = &st;

    int dw = wf_sc(468, dpi);
    int dh = wf_sc(376, dpi);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    RECT wr = { 0, 0, dw, dh };
    AdjustWindowRect(&wr, style, FALSE);
    int ow = wr.right - wr.left;
    int oh = wr.bottom - wr.top;

    RECT prc = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (parent) GetWindowRect(parent, &prc);
    int px = prc.left + ((prc.right - prc.left) - ow) / 2;
    int py = prc.top + ((prc.bottom - prc.top) - oh) / 2;

    st.hDlg = CreateWindowExW(
        0, L"WFReflippedDlg", L"Megaflipped / Reflipped Account",
        style, px, py, ow, oh, parent, NULL, GetModuleHandleW(NULL), NULL
    );

    int pad = wf_sc(20, dpi);
    int lx = pad + wf_sc(16, dpi);
    int iw = dw - pad * 2 - wf_sc(32, dpi);
    int inset = wf_sc(8, dpi);
    int eh = wf_sc(18, dpi);

    /* Server URL */
    rf_add(st.hDlg, font_small, L"STATIC", L"Server URL", 0, lx, wf_sc(76, dpi), iw - wf_sc(120, dpi), wf_sc(16, dpi), 0);
    st.hMegaBtn = rf_add(st.hDlg, font_small, L"BUTTON", L"Use Megaflipped", BS_OWNERDRAW | WS_TABSTOP,
                         lx + iw - wf_sc(110, dpi), wf_sc(73, dpi), wf_sc(110, dpi), wf_sc(20, dpi), ID_RF_MEGA_BTN);
    wf_attach_hover(st.hMegaBtn, WF_BTN_LINK);
    st.hServer = rf_add(st.hDlg, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP,
                        lx + inset, wf_sc(98, dpi), iw - inset * 2, eh, ID_RF_SERVER);

    /* Username */
    int half = (iw - wf_sc(14, dpi)) / 2;
    rf_add(st.hDlg, font_small, L"STATIC", L"Username", 0, lx, wf_sc(130, dpi), half, wf_sc(16, dpi), 0);
    st.hUser = rf_add(st.hDlg, font, L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP,
                      lx + inset, wf_sc(152, dpi), half - inset * 2, eh, ID_RF_USER);

    /* Password */
    int rx = lx + half + wf_sc(14, dpi);
    rf_add(st.hDlg, font_small, L"STATIC", L"Password", 0, rx, wf_sc(130, dpi), half, wf_sc(16, dpi), 0);
    st.hPass = rf_add(st.hDlg, font, L"EDIT", L"", ES_PASSWORD | ES_AUTOHSCROLL | WS_TABSTOP,
                      rx + inset, wf_sc(152, dpi), half - inset * 2, eh, ID_RF_PASS);

    /* Optional 2FA */
    st.hTotpLbl = rf_add(st.hDlg, font_small, L"STATIC", L"2FA Code (only if enabled on account)", 0,
                         lx, wf_sc(184, dpi), iw, wf_sc(16, dpi), ID_RF_TOTP_LBL);
    st.hTotp = rf_add(st.hDlg, font, L"EDIT", L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP,
                      lx + inset, wf_sc(206, dpi), wf_sc(132, dpi) - inset * 2, eh, ID_RF_TOTP);

    /* Sign-up form: the password again, in place of the 2FA code (see rf_set_signup) */
    st.hConfirm = rf_add(st.hDlg, font, L"EDIT", L"", ES_PASSWORD | ES_AUTOHSCROLL | WS_TABSTOP,
                         lx + inset, wf_sc(206, dpi), half - inset * 2, eh, ID_RF_CONFIRM);
    ShowWindow(st.hConfirm, SW_HIDE);
    st.hMode = rf_add(st.hDlg, font_small, L"BUTTON", L"New here? Create an account", BS_OWNERDRAW | WS_TABSTOP,
                      rx, wf_sc(203, dpi), half, wf_sc(24, dpi), ID_RF_MODE);
    wf_attach_hover(st.hMode, WF_BTN_LINK);

    /* Status text */
    st.hStatus = rf_add(st.hDlg, font_small, L"STATIC", L"", 0,
                        lx, wf_sc(234, dpi), iw, wf_sc(32, dpi), ID_RF_STATUS);

    /* Action buttons inside card */
    int btn_w = (iw - wf_sc(10, dpi)) / 2;
    st.hSync = rf_add(st.hDlg, font_bold, L"BUTTON", L"Sign In & Sync Account", BS_OWNERDRAW | WS_TABSTOP,
                      lx, wf_sc(268, dpi), btn_w, wf_sc(42, dpi), ID_RF_SYNC);
    wf_attach_hover(st.hSync, WF_BTN_PRIMARY);

    st.hSave = rf_add(st.hDlg, font, L"BUTTON", L"Download Save (.json)", BS_OWNERDRAW | WS_TABSTOP,
                      lx + btn_w + wf_sc(10, dpi), wf_sc(268, dpi), btn_w, wf_sc(42, dpi), ID_RF_DL_SAVE);
    wf_attach_hover(st.hSave, WF_BTN_SOFT_ACCENT);

    /* Bottom row */
    st.hSignOut = rf_add(st.hDlg, font_small, L"BUTTON", L"Sign Out", BS_OWNERDRAW | WS_TABSTOP,
                         pad, wf_sc(328, dpi), wf_sc(100, dpi), wf_sc(40, dpi), ID_RF_SIGNOUT);
    wf_attach_hover(st.hSignOut, WF_BTN_SECONDARY);

    st.hClose = rf_add(st.hDlg, font, L"BUTTON", L"Close", BS_OWNERDRAW | WS_TABSTOP,
                       dw - pad - wf_sc(100, dpi), wf_sc(328, dpi), wf_sc(100, dpi), wf_sc(40, dpi), ID_RF_CLOSE);
    wf_attach_hover(st.hClose, WF_BTN_SECONDARY);

    /* Default Server URL: prefer current server unless it's empty or dns.worldfp.com */
    const char *init_srv = st.orig_server_url;
    if (!init_srv[0] || strstr(init_srv, "dns.worldfp.com") != NULL) {
        init_srv = WF_MEGAFLIPPED_URL;
    }
    wchar_t winit[512];
    utf8_to_wide(init_srv, winit, 512);
    SetWindowTextW(st.hServer, winit);

    char saved_user[64] = "";
    if (ini_path) GetPrivateProfileStringA(rf_section(), "username", "", saved_user, sizeof(saved_user), ini_path);
    if (saved_user[0]) {
        wchar_t wu[64];
        utf8_to_wide(saved_user, wu, 64);
        SetWindowTextW(st.hUser, wu);
    }

    wchar_t init_status[160];
    int signed_in = 0;
    reflipped_get_status_summary(ini_path, init_status, 160, &signed_in);
    rf_set_status(init_status, signed_in ? WF_CLR_GREEN : WF_CLR_MUTED);
    rf_update_controls();

    wf_dark_titlebar(st.hDlg);
    if (parent) EnableWindow(parent, FALSE);
    ShowWindow(st.hDlg, SW_SHOW);
    UpdateWindow(st.hDlg);
    SetFocus(saved_user[0] ? st.hPass : st.hUser);

    MSG msg;
    while (!st.done && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && !st.busy) {
            st.done = 1;
            continue;
        }
        if (!IsDialogMessageW(st.hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (parent) {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }
    DestroyWindow(st.hDlg);

    if (st.out_new_server[0] && out_new_server_utf8 && out_new_server_cap > 0) {
        strncpy(out_new_server_utf8, st.out_new_server, out_new_server_cap - 1);
        out_new_server_utf8[out_new_server_cap - 1] = '\0';
    }
    if (st.out_new_cdn[0] && out_new_cdn_utf8 && out_new_cdn_cap > 0) {
        strncpy(out_new_cdn_utf8, st.out_new_cdn, out_new_cdn_cap - 1);
        out_new_cdn_utf8[out_new_cdn_cap - 1] = '\0';
    }
    int changed = st.changed;
    g_rf = NULL;
    return changed;
}
