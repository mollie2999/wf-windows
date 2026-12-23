#include "fre_helpers.h"
#include "news_reader.h"
#include <winhttp.h>
#include <wincrypt.h>
#include <shellapi.h>
#include <ctype.h>

#define KAKAO_MAX_RESP_BYTES (1024 * 1024)
#define KAKAO_DEFAULT_OK "{\"isSuccess\":\"true\"}"

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int oom;
} wf_buf_t;

typedef struct {
    FREContext ctx;
    uint64_t gen;
    const char *event_code;
    char server_url[512];
    char app_id[128];
    char device_id[128];
    char white_key[128];
    char lang[64];
    char country[64];
} login_task_t;

static CRITICAL_SECTION g_cs;
static int g_cs_ready = 0;
static int g_config_loaded = 0;

static FREContext g_active_ctx = NULL;
static uint64_t g_ctx_gen = 0;

static char g_server_url[512] = "http://127.0.0.1:8000";
static char g_cdn_url[512] = "http://127.0.0.1:8000/patch/Live/2.0.0";
static char g_app_id[128] = "561430";
static char g_country_lower[64] = "us";
static char g_country_upper[64] = "US";
static char g_lang[64] = "en";
static int g_dark_mode_enabled = 0;
static char g_device_id[128] = "";
static char g_white_key[128] = "";

static char *g_last_result = NULL;

/* ---------- Growable Buffer Helpers ---------- */

static void wf_buf_init(wf_buf_t *b, size_t initial_cap) {
    if (initial_cap < 64) initial_cap = 64;
    b->data = (char *)malloc(initial_cap);
    if (!b->data) {
        b->len = 0;
        b->cap = 0;
        b->oom = 1;
        return;
    }
    b->data[0] = '\0';
    b->len = 0;
    b->cap = initial_cap;
    b->oom = 0;
}

static void wf_buf_free(wf_buf_t *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->oom = 0;
}

static int wf_buf_reserve(wf_buf_t *b, size_t extra) {
    if (b->oom) return 0;
    if (extra > SIZE_MAX - b->len - 1) {
        b->oom = 1;
        return 0;
    }
    size_t needed = b->len + extra + 1;
    if (needed <= b->cap) return 1;
    size_t new_cap = b->cap ? b->cap : 64;
    while (new_cap < needed) {
        if (new_cap > SIZE_MAX / 2) {
            new_cap = needed;
            break;
        }
        new_cap *= 2;
    }
    char *p = (char *)realloc(b->data, new_cap);
    if (!p) {
        b->oom = 1;
        return 0;
    }
    b->data = p;
    b->cap = new_cap;
    return 1;
}

static void wf_buf_append_n(wf_buf_t *b, const char *s, size_t n) {
    if (!s || n == 0 || !wf_buf_reserve(b, n)) return;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void wf_buf_append(wf_buf_t *b, const char *s) {
    if (!s) return;
    wf_buf_append_n(b, s, strlen(s));
}

static void wf_buf_append_char(wf_buf_t *b, char c) {
    wf_buf_append_n(b, &c, 1);
}

static void wf_buf_append_json_escaped(wf_buf_t *b, const char *s) {
    if (!s) return;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        switch (*p) {
            case '"':  wf_buf_append(b, "\\\""); break;
            case '\\': wf_buf_append(b, "\\\\"); break;
            case '\b': wf_buf_append(b, "\\b"); break;
            case '\f': wf_buf_append(b, "\\f"); break;
            case '\n': wf_buf_append(b, "\\n"); break;
            case '\r': wf_buf_append(b, "\\r"); break;
            case '\t': wf_buf_append(b, "\\t"); break;
            default:
                if (*p < 0x20) {
                    char esc[8];
                    snprintf(esc, sizeof(esc), "\\u%04x", (unsigned int)*p);
                    wf_buf_append(b, esc);
                } else {
                    wf_buf_append_char(b, (char)*p);
                }
                break;
        }
    }
}

/* ---------- Pure-C JSON Helpers ---------- */

static const char *json_skip_ws(const char *p) {
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
        p++;
    }
    return p;
}

static int json_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static void json_emit_char(char *out, size_t cap, size_t *pos, char c) {
    if (out && cap > 0 && *pos + 1 < cap) {
        out[*pos] = c;
    }
    (*pos)++;
}

static void json_emit_utf8(char *out, size_t cap, size_t *pos, unsigned int cp) {
    if (cp <= 0x7F) {
        json_emit_char(out, cap, pos, (char)cp);
    } else if (cp <= 0x7FF) {
        json_emit_char(out, cap, pos, (char)(0xC0 | (cp >> 6)));
        json_emit_char(out, cap, pos, (char)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        json_emit_char(out, cap, pos, (char)(0xE0 | (cp >> 12)));
        json_emit_char(out, cap, pos, (char)(0x80 | ((cp >> 6) & 0x3F)));
        json_emit_char(out, cap, pos, (char)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        json_emit_char(out, cap, pos, (char)(0xF0 | (cp >> 18)));
        json_emit_char(out, cap, pos, (char)(0x80 | ((cp >> 12) & 0x3F)));
        json_emit_char(out, cap, pos, (char)(0x80 | ((cp >> 6) & 0x3F)));
        json_emit_char(out, cap, pos, (char)(0x80 | (cp & 0x3F)));
    }
}

static const char *json_parse_string(const char *p, char *out, size_t cap) {
    if (!p || *p != '"') return NULL;
    p++;
    size_t pos = 0;
    while (*p) {
        char c = *p++;
        if (c == '"') {
            if (out && cap > 0) {
                size_t end = (pos < cap) ? pos : (cap - 1);
                out[end] = '\0';
            }
            return p;
        }
        if (c == '\\') {
            char e = *p++;
            if (!e) return NULL;
            switch (e) {
                case '"':  json_emit_char(out, cap, &pos, '"'); break;
                case '\\': json_emit_char(out, cap, &pos, '\\'); break;
                case '/':  json_emit_char(out, cap, &pos, '/'); break;
                case 'b':  json_emit_char(out, cap, &pos, '\b'); break;
                case 'f':  json_emit_char(out, cap, &pos, '\f'); break;
                case 'n':  json_emit_char(out, cap, &pos, '\n'); break;
                case 'r':  json_emit_char(out, cap, &pos, '\r'); break;
                case 't':  json_emit_char(out, cap, &pos, '\t'); break;
                case 'u': {
                    int h0 = json_hex_val(p[0]);
                    int h1 = (h0 >= 0) ? json_hex_val(p[1]) : -1;
                    int h2 = (h1 >= 0) ? json_hex_val(p[2]) : -1;
                    int h3 = (h2 >= 0) ? json_hex_val(p[3]) : -1;
                    if (h3 < 0) return NULL;
                    unsigned int cp = (unsigned int)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                    p += 4;
                    if (cp >= 0xD800 && cp <= 0xDBFF && p[0] == '\\' && p[1] == 'u') {
                        int l0 = json_hex_val(p[2]);
                        int l1 = (l0 >= 0) ? json_hex_val(p[3]) : -1;
                        int l2 = (l1 >= 0) ? json_hex_val(p[4]) : -1;
                        int l3 = (l2 >= 0) ? json_hex_val(p[5]) : -1;
                        if (l3 >= 0) {
                            unsigned int low = (unsigned int)((l0 << 12) | (l1 << 8) | (l2 << 4) | l3);
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                                p += 6;
                            }
                        }
                    }
                    json_emit_utf8(out, cap, &pos, cp);
                    break;
                }
                default:
                    json_emit_char(out, cap, &pos, e);
                    break;
            }
        } else {
            json_emit_char(out, cap, &pos, c);
        }
    }
    return NULL;
}

static const char *json_skip_value(const char *p) {
    p = json_skip_ws(p);
    if (!p || !*p) return NULL;
    if (*p == '"') return json_parse_string(p, NULL, 0);
    if (*p == '{' || *p == '[') {
        char open = *p++;
        char close = (open == '{') ? '}' : ']';
        int depth = 1;
        while (*p && depth > 0) {
            if (*p == '"') {
                p = json_parse_string(p, NULL, 0);
                if (!p) return NULL;
                continue;
            }
            if (*p == open) depth++;
            else if (*p == close) depth--;
            p++;
        }
        return (depth == 0) ? p : NULL;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' &&
           *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
        p++;
    }
    return p;
}

static int json_extract_scalar(const char *val, char *out, size_t cap) {
    if (!val || !out || cap == 0) return 0;
    out[0] = '\0';
    val = json_skip_ws(val);
    if (!val || !*val) return 0;
    if (*val == '"') {
        return json_parse_string(val, out, cap) != NULL;
    }
    if (*val == '{' || *val == '[') {
        return 0;
    }
    size_t i = 0;
    while (*val && *val != ',' && *val != '}' && *val != ']' &&
           *val != ' ' && *val != '\t' && *val != '\r' && *val != '\n') {
        if (i + 1 < cap) out[i++] = *val;
        val++;
    }
    out[i] = '\0';
    if (strcmp(out, "null") == 0) {
        out[0] = '\0';
        return 0;
    }
    return i > 0;
}

static int json_find_key_in_object(const char *obj, const char *target_key, const char **val_out) {
    const char *p = json_skip_ws(obj);
    if (!p || *p != '{') return 0;
    p = json_skip_ws(p + 1);
    while (p && *p && *p != '}') {
        char key[128];
        if (*p != '"') return 0;
        p = json_parse_string(p, key, sizeof(key));
        if (!p) return 0;
        p = json_skip_ws(p);
        if (!p || *p != ':') return 0;
        p = json_skip_ws(p + 1);
        if (!p) return 0;
        if (strcmp(key, target_key) == 0) {
            *val_out = p;
            return 1;
        }
        p = json_skip_value(p);
        if (!p) return 0;
        p = json_skip_ws(p);
        if (*p == ',') p = json_skip_ws(p + 1);
    }
    return 0;
}

static int json_find_scalar_recursive(const char *node, const char *target_key, char *out, size_t cap, int depth) {
    if (!node || depth > 8) return 0;
    const char *p = json_skip_ws(node);
    if (!p) return 0;
    if (*p == '{') {
        const char *val = NULL;
        if (json_find_key_in_object(p, target_key, &val)) {
            if (json_extract_scalar(val, out, cap) && out[0] != '\0') {
                return 1;
            }
        }
        p = json_skip_ws(p + 1);
        while (p && *p && *p != '}') {
            char key[128];
            if (*p != '"') return 0;
            p = json_parse_string(p, key, sizeof(key));
            if (!p) return 0;
            p = json_skip_ws(p);
            if (!p || *p != ':') return 0;
            p = json_skip_ws(p + 1);
            if (!p) return 0;
            if (*p == '{' || *p == '[') {
                if (json_find_scalar_recursive(p, target_key, out, cap, depth + 1)) {
                    return 1;
                }
            }
            p = json_skip_value(p);
            if (!p) return 0;
            p = json_skip_ws(p);
            if (*p == ',') p = json_skip_ws(p + 1);
        }
    } else if (*p == '[') {
        p = json_skip_ws(p + 1);
        while (p && *p && *p != ']') {
            if (*p == '{' || *p == '[') {
                if (json_find_scalar_recursive(p, target_key, out, cap, depth + 1)) {
                    return 1;
                }
            }
            p = json_skip_value(p);
            if (!p) return 0;
            p = json_skip_ws(p);
            if (*p == ',') p = json_skip_ws(p + 1);
        }
    }
    return 0;
}

static void extract_login_fields(const char *json, char *player_id, size_t pid_cap, char *zat, size_t zat_cap) {
    player_id[0] = '\0';
    zat[0] = '\0';
    if (!json) return;

    const char *val = NULL;
    if (json_find_key_in_object(json, "playerId", &val)) {
        json_extract_scalar(val, player_id, pid_cap);
    }
    if (player_id[0] == '\0' && json_find_key_in_object(json, "player", &val) && *json_skip_ws(val) == '{') {
        const char *pid_val = NULL;
        if (json_find_key_in_object(val, "playerId", &pid_val)) {
            json_extract_scalar(pid_val, player_id, pid_cap);
        }
    }
    if (player_id[0] == '\0') {
        json_find_scalar_recursive(json, "playerId", player_id, pid_cap, 0);
    }

    if (json_find_key_in_object(json, "zat", &val)) {
        json_extract_scalar(val, zat, zat_cap);
    }
    if (zat[0] == '\0') {
        json_find_scalar_recursive(json, "zat", zat, zat_cap, 0);
    }
}

/* ---------- Config, Device Identity & State Helpers ---------- */

static void trim_trailing(char *s, int strip_slashes) {
    size_t n = strlen(s);
    while (n > 0) {
        char c = s[n - 1];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || (strip_slashes && c == '/')) {
            s[--n] = '\0';
        } else {
            break;
        }
    }
}

static void copy_trimmed_line(char *dst, size_t dst_cap, const char *src) {
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') src++;
    strncpy(dst, src, dst_cap - 1);
    dst[dst_cap - 1] = '\0';
    trim_trailing(dst, 0);
}

static void generate_uuid_v4(char *out, size_t cap) {
    unsigned char b[16];
    int got_crypto = 0;

    HCRYPTPROV hProv = 0;
    if (CryptAcquireContextA(&hProv, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        if (CryptGenRandom(hProv, (DWORD)sizeof(b), b)) {
            got_crypto = 1;
        }
        CryptReleaseContext(hProv, 0);
    }

    if (!got_crypto) {
        LARGE_INTEGER pc;
        QueryPerformanceCounter(&pc);
        unsigned int seed = (unsigned int)(GetTickCount64() ^ GetCurrentProcessId() ^ GetCurrentThreadId() ^ (unsigned long long)pc.QuadPart);
        srand(seed);
        for (size_t i = 0; i < sizeof(b); i++) {
            b[i] = (unsigned char)(rand() & 0xFF);
        }
    }

    b[6] = (unsigned char)((b[6] & 0x0F) | 0x40);
    b[8] = (unsigned char)((b[8] & 0x3F) | 0x80);

    snprintf(out, cap,
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
             b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

static void load_or_create_device_id(void) {
    char exe_dir[MAX_PATH];
    char legacy_path[MAX_PATH + 64];
    char appdata[MAX_PATH] = "";
    char appdata_dir[MAX_PATH + 64] = "";
    char path[MAX_PATH + 96] = "";
    char name[64] = ""; /* set by the launcher; windows after the first have their own folder */

    if (!GetEnvironmentVariableA("WF_DATA_NAME", name, sizeof(name))) strcpy(name, "com.kakaogames.wdfp");
    int first_window = strcmp(name, "com.kakaogames.wdfp") == 0;

    wf_get_exe_dir(exe_dir, sizeof(exe_dir));
    snprintf(legacy_path, sizeof(legacy_path), "%s\\starpoint_device.txt", exe_dir);

    DWORD adlen = GetEnvironmentVariableA("APPDATA", appdata, sizeof(appdata));
    if (adlen > 0 && adlen < sizeof(appdata)) {
        snprintf(appdata_dir, sizeof(appdata_dir), "%s\\%s", appdata, name);
        CreateDirectoryA(appdata_dir, NULL);
        snprintf(path, sizeof(path), "%s\\starpoint_device.txt", appdata_dir);
    } else {
        strncpy(path, legacy_path, sizeof(path) - 1);
        path[sizeof(path) - 1] = '\0';
    }

    char dev[128] = "";
    char wkey[128] = "";
    int loaded_from_legacy = 0;

    FILE *f = fopen(path, "r");
    if (!f && first_window && strcmp(path, legacy_path) != 0) {
        f = fopen(legacy_path, "r");
        if (f) loaded_from_legacy = 1;
    }
    if (f) {
        char line[256];
        if (fgets(line, sizeof(line), f)) {
            copy_trimmed_line(dev, sizeof(dev), line);
        }
        if (fgets(line, sizeof(line), f)) {
            copy_trimmed_line(wkey, sizeof(wkey), line);
        }
        fclose(f);
    }

    if (dev[0] == '\0') {
        generate_uuid_v4(dev, sizeof(dev));
        strncpy(wkey, dev, sizeof(wkey) - 1);
        wkey[sizeof(wkey) - 1] = '\0';

        f = fopen(path, "w");
        if (f) {
            fprintf(f, "%s\n%s\n", dev, wkey);
            fclose(f);
            wf_log("KAKAO", "Generated new device UUID in %s: %s", path, dev);
        } else {
            wf_log("KAKAO", "WARNING: could not persist device UUID to %s (using %s)", path, dev);
        }
    } else {
        if (wkey[0] == '\0') {
            strncpy(wkey, dev, sizeof(wkey) - 1);
            wkey[sizeof(wkey) - 1] = '\0';
        }
        if (loaded_from_legacy) {
            f = fopen(path, "w");
            if (f) {
                fprintf(f, "%s\n%s\n", dev, wkey);
                fclose(f);
                wf_log("KAKAO", "Migrated device UUID from %s to %s: %s", legacy_path, path, dev);
            } else {
                wf_log("KAKAO", "Loaded device UUID from %s: %s", legacy_path, dev);
            }
        } else {
            wf_log("KAKAO", "Loaded device UUID from %s: %s", path, dev);
        }
    }

    strncpy(g_device_id, dev, sizeof(g_device_id) - 1);
    g_device_id[sizeof(g_device_id) - 1] = '\0';
    strncpy(g_white_key, wkey, sizeof(g_white_key) - 1);
    g_white_key[sizeof(g_white_key) - 1] = '\0';
}

static void set_last_result_locked(const char *json) {
    if (!json) json = KAKAO_DEFAULT_OK;
    size_t len = strlen(json);
    char *copy = (char *)malloc(len + 1);
    if (!copy) return;
    memcpy(copy, json, len + 1);
    free(g_last_result);
    g_last_result = copy;
}

static void load_config_locked(void) {
    if (g_config_loaded) return;

    char country_raw[64];
    char dark_mode_raw[16];
    wf_read_ini("server_url", "http://127.0.0.1:8000", g_server_url, sizeof(g_server_url));
    wf_read_ini("cdn_url", "http://127.0.0.1:8000/patch/Live/2.0.0", g_cdn_url, sizeof(g_cdn_url));
    wf_read_ini("app_id", "561430", g_app_id, sizeof(g_app_id));
    wf_read_ini("country", "us", country_raw, sizeof(country_raw));
    wf_read_ini("lang", "en", g_lang, sizeof(g_lang));
    wf_read_ini("dark_mode", "0", dark_mode_raw, sizeof(dark_mode_raw));
    trim_trailing(dark_mode_raw, 0);
    g_dark_mode_enabled = (strcmp(dark_mode_raw, "1") == 0);
    {
        char env_buf[16] = {0};
        DWORD el = GetEnvironmentVariableA("WF_DARK_MODE", env_buf, sizeof(env_buf));
        if (el > 0) g_dark_mode_enabled = (strcmp(env_buf, "1") == 0);
    }

    trim_trailing(g_server_url, 1);
    trim_trailing(g_cdn_url, 1);
    trim_trailing(g_app_id, 0);
    trim_trailing(country_raw, 0);
    trim_trailing(g_lang, 0);

    if (g_server_url[0] == '\0') strcpy(g_server_url, "http://127.0.0.1:8000");
    if (g_cdn_url[0] == '\0') strcpy(g_cdn_url, "http://127.0.0.1:8000/patch/Live/2.0.0");
    if (g_app_id[0] == '\0') strcpy(g_app_id, "561430");
    if (country_raw[0] == '\0') strcpy(country_raw, "us");
    if (g_lang[0] == '\0') strcpy(g_lang, "en");

    size_t i;
    for (i = 0; i + 1 < sizeof(g_country_lower) && country_raw[i]; i++) {
        unsigned char c = (unsigned char)country_raw[i];
        g_country_lower[i] = (char)tolower(c);
        g_country_upper[i] = (char)toupper(c);
    }
    g_country_lower[i] = '\0';
    g_country_upper[i] = '\0';

    load_or_create_device_id();
    if (!g_last_result) {
        set_last_result_locked(KAKAO_DEFAULT_OK);
    }
    g_config_loaded = 1;

    wf_log("KAKAO", "Config: server_url=%s cdn_url=%s app_id=%s country=%s lang=%s",
           g_server_url, g_cdn_url, g_app_id, g_country_lower, g_lang);
}

static void dispatch_result_and_event(FREContext ctx, uint64_t gen, int check_gen, const char *event_code, const char *json) {
    EnterCriticalSection(&g_cs);
    int alive = (!check_gen || (gen == g_ctx_gen && g_active_ctx == ctx));
    if (alive) {
        set_last_result_locked(json);
        if (ctx && event_code) {
            FREDispatchStatusEventAsync(ctx, (const uint8_t *)event_code, (const uint8_t *)"");
        }
    }
    LeaveCriticalSection(&g_cs);
    if (!alive) {
        wf_log("KAKAO", "Dropped stale event %s (context disposed)", event_code ? event_code : "?");
    }
}

/* ---------- WinHTTP POST Helper ---------- */

static int wf_http_post_json(
    const char *url,
    const char *json_body,
    DWORD *status_out,
    wf_buf_t *resp_out,
    char *err_out,
    size_t err_cap
) {
    int ok = 0;
    *status_out = 0;
    err_out[0] = '\0';

    wchar_t wurl[2048];
    if (MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, (int)(sizeof(wurl) / sizeof(wurl[0]))) <= 0) {
        snprintf(err_out, err_cap, "Invalid URL encoding");
        return 0;
    }

    wchar_t host[512] = {0};
    wchar_t path[1024] = {0};
    wchar_t extra[1024] = {0};
    URL_COMPONENTSW uc;
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = (DWORD)(sizeof(host) / sizeof(host[0]) - 1);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = (DWORD)(sizeof(path) / sizeof(path[0]) - 1);
    uc.lpszExtraInfo = extra;
    uc.dwExtraInfoLength = (DWORD)(sizeof(extra) / sizeof(extra[0]) - 1);

    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) {
        snprintf(err_out, err_cap, "WinHttpCrackUrl failed (err=%lu)", GetLastError());
        return 0;
    }
    if (uc.nScheme != INTERNET_SCHEME_HTTP && uc.nScheme != INTERNET_SCHEME_HTTPS) {
        snprintf(err_out, err_cap, "Unsupported URL scheme (%d)", (int)uc.nScheme);
        return 0;
    }

    wchar_t obj_path[2048];
    if (path[0] == L'\0') {
        wcscpy(path, L"/");
    }
    _snwprintf(obj_path, sizeof(obj_path) / sizeof(obj_path[0]), L"%s%s", path, extra);
    obj_path[sizeof(obj_path) / sizeof(obj_path[0]) - 1] = L'\0';

    HINTERNET hSession = NULL;
    HINTERNET hConnect = NULL;
    HINTERNET hRequest = NULL;

    hSession = WinHttpOpen(
        L"WorldFlipper-Windows/1.0",
        WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );
    if (!hSession) {
        snprintf(err_out, err_cap, "WinHttpOpen failed (err=%lu)", GetLastError());
        goto cleanup;
    }

    WinHttpSetTimeouts(hSession, 5000, 5000, 10000, 15000);

    hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) {
        snprintf(err_out, err_cap, "WinHttpConnect failed (err=%lu)", GetLastError());
        goto cleanup;
    }

    DWORD req_flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    hRequest = WinHttpOpenRequest(
        hConnect,
        L"POST",
        obj_path,
        NULL,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        req_flags
    );
    if (!hRequest) {
        snprintf(err_out, err_cap, "WinHttpOpenRequest failed (err=%lu)", GetLastError());
        goto cleanup;
    }

    const wchar_t *headers = L"Content-Type: application/json\r\n";
    DWORD body_len = (DWORD)strlen(json_body);
    if (!WinHttpSendRequest(
            hRequest,
            headers,
            (DWORD)-1L,
            (LPVOID)json_body,
            body_len,
            body_len,
            0)) {
        snprintf(err_out, err_cap, "WinHttpSendRequest failed (err=%lu)", GetLastError());
        goto cleanup;
    }

    if (!WinHttpReceiveResponse(hRequest, NULL)) {
        snprintf(err_out, err_cap, "WinHttpReceiveResponse failed (err=%lu)", GetLastError());
        goto cleanup;
    }

    DWORD status = 0;
    DWORD status_size = sizeof(status);
    if (!WinHttpQueryHeaders(
            hRequest,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &status,
            &status_size,
            WINHTTP_NO_HEADER_INDEX)) {
        snprintf(err_out, err_cap, "WinHttpQueryHeaders failed (err=%lu)", GetLastError());
        goto cleanup;
    }
    *status_out = status;

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
            snprintf(err_out, err_cap, "WinHttpQueryDataAvailable failed (err=%lu)", GetLastError());
            goto cleanup;
        }
        if (avail == 0) break;
        if (resp_out->len + avail > KAKAO_MAX_RESP_BYTES) {
            snprintf(err_out, err_cap, "Response exceeded %d bytes", KAKAO_MAX_RESP_BYTES);
            goto cleanup;
        }
        if (!wf_buf_reserve(resp_out, avail)) {
            snprintf(err_out, err_cap, "Out of memory reading response");
            goto cleanup;
        }
        DWORD read_bytes = 0;
        if (!WinHttpReadData(hRequest, resp_out->data + resp_out->len, avail, &read_bytes)) {
            snprintf(err_out, err_cap, "WinHttpReadData failed (err=%lu)", GetLastError());
            goto cleanup;
        }
        resp_out->len += read_bytes;
        resp_out->data[resp_out->len] = '\0';
        if (read_bytes == 0) break;
    }

    ok = 1;

cleanup:
    if (hRequest) WinHttpCloseHandle(hRequest);
    if (hConnect) WinHttpCloseHandle(hConnect);
    if (hSession) WinHttpCloseHandle(hSession);
    return ok;
}

static void build_login_failure_json(wf_buf_t *out, const char *desc) {
    wf_buf_append(out, "{\"isSuccess\":\"false\",\"isLoggedIn\":\"false\",\"resultCode\":\"-1\",\"description\":\"");
    wf_buf_append_json_escaped(out, desc ? desc : "Login failed");
    wf_buf_append(out, "\"}");
}

static void build_login_success_json(wf_buf_t *out, const char *player_id, const char *device_id, const char *zat) {
    wf_buf_t idp;
    wf_buf_init(&idp, 256);
    wf_buf_append(&idp, "{\"idpCode\":\"Guest\",\"idpUserId\":\"");
    wf_buf_append_json_escaped(&idp, device_id);
    wf_buf_append(&idp, "\",\"idpAccessToken\":\"");
    wf_buf_append_json_escaped(&idp, zat);
    wf_buf_append(&idp, "\"}");

    wf_buf_append(out, "{\"isSuccess\":\"true\",\"isLoggedIn\":\"true\",\"playerId\":\"");
    wf_buf_append_json_escaped(out, player_id);
    wf_buf_append(out, "\",\"accessToken\":\"");
    wf_buf_append_json_escaped(out, zat);
    wf_buf_append(out, "\",\"idpProfile\":\"");
    if (!idp.oom && idp.data) {
        wf_buf_append_json_escaped(out, idp.data);
    }
    wf_buf_append(out, "\"}");
    wf_buf_free(&idp);
}

static DWORD WINAPI login_thread_proc(LPVOID param) {
    login_task_t *task = (login_task_t *)param;
    wf_buf_t req_body;
    wf_buf_t resp_body;
    wf_buf_t result_json;
    wf_buf_init(&req_body, 512);
    wf_buf_init(&resp_body, 1024);
    wf_buf_init(&result_json, 512);

    char url[768];
    snprintf(url, sizeof(url), "%s/openapi/service/v4/auth/loginDevice", task->server_url);

    wf_buf_append(&req_body, "{\"appId\":\"");
    wf_buf_append_json_escaped(&req_body, task->app_id);
    wf_buf_append(&req_body, "\",\"deviceId\":\"");
    wf_buf_append_json_escaped(&req_body, task->device_id);
    wf_buf_append(&req_body, "\",\"serialNo\":\"wf-windows-pc\",\"whiteKey\":\"");
    wf_buf_append_json_escaped(&req_body, task->white_key);
    wf_buf_append(&req_body, "\",\"lang\":\"");
    wf_buf_append_json_escaped(&req_body, task->lang);
    wf_buf_append(&req_body, "\",\"country\":\"");
    wf_buf_append_json_escaped(&req_body, task->country);
    wf_buf_append(&req_body, "\"}");

    wf_log("KAKAO", "%s -> POST %s", task->event_code, url);

    DWORD status = 0;
    char err[256] = "";
    if (req_body.oom || !req_body.data) {
        snprintf(err, sizeof(err), "Out of memory building request");
        wf_log("KAKAO", "%s FAILED: %s", task->event_code, err);
        build_login_failure_json(&result_json, err);
    } else if (!wf_http_post_json(url, req_body.data, &status, &resp_body, err, sizeof(err))) {
        wf_log("KAKAO", "%s HTTP error: %s", task->event_code, err);
        build_login_failure_json(&result_json, err);
    } else if (status < 200 || status >= 300) {
        char snippet[200];
        size_t slen = (resp_body.data && resp_body.len < sizeof(snippet) - 1) ? resp_body.len : (sizeof(snippet) - 1);
        if (resp_body.data && slen > 0) {
            memcpy(snippet, resp_body.data, slen);
            snippet[slen] = '\0';
        } else {
            snippet[0] = '\0';
        }
        snprintf(err, sizeof(err), "HTTP %lu", status);
        wf_log("KAKAO", "%s HTTP status %lu, body=%s", task->event_code, status, snippet);
        build_login_failure_json(&result_json, err);
    } else {
        char player_id[128] = "";
        char zat[512] = "";
        extract_login_fields(resp_body.data ? resp_body.data : "", player_id, sizeof(player_id), zat, sizeof(zat));
        if (player_id[0] == '\0' || zat[0] == '\0') {
            char snippet[200];
            size_t slen = (resp_body.data && resp_body.len < sizeof(snippet) - 1) ? resp_body.len : (sizeof(snippet) - 1);
            if (resp_body.data && slen > 0) {
                memcpy(snippet, resp_body.data, slen);
                snippet[slen] = '\0';
            } else {
                snippet[0] = '\0';
            }
            snprintf(err, sizeof(err), "Missing playerId or zat in HTTP %lu response", status);
            wf_log("KAKAO", "%s parse error: %s body=%s", task->event_code, err, snippet);
            build_login_failure_json(&result_json, err);
        } else {
            wf_log("KAKAO", "%s OK: HTTP %lu playerId=%s zat_len=%zu",
                   task->event_code, status, player_id, strlen(zat));
            build_login_success_json(&result_json, player_id, task->device_id, zat);
        }
    }

    const char *final_json = (!result_json.oom && result_json.data)
        ? result_json.data
        : "{\"isSuccess\":\"false\",\"isLoggedIn\":\"false\",\"resultCode\":\"-1\",\"description\":\"Out of memory\"}";

    dispatch_result_and_event(task->ctx, task->gen, 1, task->event_code, final_json);

    wf_buf_free(&req_body);
    wf_buf_free(&resp_body);
    wf_buf_free(&result_json);
    free(task);
    return 0;
}

/* ---------- FRE Functions ---------- */

static FREObject fn_get_last_result(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    EnterCriticalSection(&g_cs);
    load_config_locked();
    const char *src = g_last_result ? g_last_result : KAKAO_DEFAULT_OK;
    char *copy = strdup(src);
    LeaveCriticalSection(&g_cs);
    FREObject res = fre_str(copy ? copy : KAKAO_DEFAULT_OK);
    free(copy);
    return res;
}

static FREObject fn_noop_null(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)argc; (void)argv;
    const char *name = (const char *)data;
    wf_log("KAKAO", "%s (no-op -> NULL)", name ? name : "UNKNOWN");
    return NULL;
}

static FREObject fn_async_ok(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)argc; (void)argv;
    const char *event_code = (const char *)data;
    wf_log("KAKAO", "%s -> async ok", event_code ? event_code : "UNKNOWN");
    dispatch_result_and_event(ctx, 0, 0, event_code, KAKAO_DEFAULT_OK);
    return NULL;
}

static FREObject fn_load_app_infos(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)data; (void)argc; (void)argv;
    char app_id[128];
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(app_id, g_app_id, sizeof(app_id) - 1);
    app_id[sizeof(app_id) - 1] = '\0';
    LeaveCriticalSection(&g_cs);

    wf_buf_t inner;
    wf_buf_t outer;
    wf_buf_init(&inner, 384);
    wf_buf_init(&outer, 512);

    wf_buf_append(&inner, "[{\"appId\":\"");
    wf_buf_append_json_escaped(&inner, app_id);
    wf_buf_append(&inner,
        "\",\"dataMap\":{\"countryCodeList\":[\"us\",\"fr\",\"de\",\"es\",\"gb\",\"ca\",\"au\",\"nl\",\"se\"],"
        "\"bannedCountryCodeList\":\"\",\"forceServerSelectDeviceList\":\"\","
        "\"displayName\":\"NA\",\"isServiceAvailable\":true}}]");

    wf_buf_append(&outer, "{\"isSuccess\":\"true\",\"serverInfos\":\"");
    if (!inner.oom && inner.data) {
        wf_buf_append_json_escaped(&outer, inner.data);
    }
    wf_buf_append(&outer, "\"}");

    const char *payload = (!outer.oom && outer.data) ? outer.data : KAKAO_DEFAULT_OK;
    wf_log("KAKAO", "KGSESSION_LOADAPPINFOS -> app_id=%s", app_id);
    dispatch_result_and_event(ctx, 0, 0, "KGSESSION_LOADAPPINFOS", payload);

    wf_buf_free(&inner);
    wf_buf_free(&outer);
    return NULL;
}

static FREObject fn_login_async(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)argc; (void)argv;
    const char *event_code = (const char *)data;

    login_task_t *task = (login_task_t *)calloc(1, sizeof(login_task_t));
    if (!task) {
        dispatch_result_and_event(ctx, 0, 0, event_code,
            "{\"isSuccess\":\"false\",\"isLoggedIn\":\"false\",\"resultCode\":\"-1\",\"description\":\"Out of memory\"}");
        return NULL;
    }

    EnterCriticalSection(&g_cs);
    load_config_locked();
    task->ctx = ctx;
    task->gen = g_ctx_gen;
    task->event_code = event_code;
    strncpy(task->server_url, g_server_url, sizeof(task->server_url) - 1);
    strncpy(task->app_id, g_app_id, sizeof(task->app_id) - 1);
    strncpy(task->device_id, g_device_id, sizeof(task->device_id) - 1);
    strncpy(task->white_key, g_white_key, sizeof(task->white_key) - 1);
    strncpy(task->lang, g_lang, sizeof(task->lang) - 1);
    strncpy(task->country, g_country_lower, sizeof(task->country) - 1);
    LeaveCriticalSection(&g_cs);

    HANDLE hThread = CreateThread(NULL, 0, login_thread_proc, task, 0, NULL);
    if (!hThread) {
        DWORD err = GetLastError();
        char desc[128];
        snprintf(desc, sizeof(desc), "CreateThread failed (err=%lu)", err);
        wf_log("KAKAO", "%s %s", event_code, desc);
        wf_buf_t fail_json;
        wf_buf_init(&fail_json, 256);
        build_login_failure_json(&fail_json, desc);
        dispatch_result_and_event(ctx, 0, 0, event_code,
            (!fail_json.oom && fail_json.data) ? fail_json.data : KAKAO_DEFAULT_OK);
        wf_buf_free(&fail_json);
        free(task);
        return NULL;
    }
    CloseHandle(hThread);
    return NULL;
}

static FREObject fn_get_server_url(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    char buf[512];
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(buf, g_server_url, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    LeaveCriticalSection(&g_cs);
    wf_log("KAKAO", "KGAPPOPTION_GETGAMESERVERADDRESS -> %s", buf);
    return fre_str(buf);
}

static FREObject fn_get_cdn_url(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    char buf[512];
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(buf, g_cdn_url, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    LeaveCriticalSection(&g_cs);
    wf_log("KAKAO", "KGAPPOPTION_GETCDNADDRESS -> %s", buf);
    return fre_str(buf);
}

static int is_safe_http_url(const char *url) {
    if (!url || !url[0]) return 0;
    const char *rest = NULL;
    if (_strnicmp(url, "http://", 7) == 0) {
        rest = url + 7;
    } else if (_strnicmp(url, "https://", 8) == 0) {
        rest = url + 8;
    } else {
        return 0;
    }
    if (!*rest || *rest == '/' || *rest == '?' || *rest == '#') return 0;
    for (const unsigned char *p = (const unsigned char *)url; *p; p++) {
        if (*p <= 0x20 || *p == 0x7f) return 0;
    }
    return 1;
}

static void open_url_in_browser(const char *tag, const char *url) {
    if (!is_safe_http_url(url)) {
        wf_log("KAKAO", "%s skipped invalid URL: %s", tag ? tag : "OPEN_URL", url ? url : "<null>");
        return;
    }
    int wlen = MultiByteToWideChar(CP_UTF8, 0, url, -1, NULL, 0);
    if (wlen <= 0) {
        wf_log("KAKAO", "%s UTF-8 conversion failed for URL: %s", tag ? tag : "OPEN_URL", url);
        return;
    }
    wchar_t *wurl = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wurl) {
        wf_log("KAKAO", "%s OOM converting URL: %s", tag ? tag : "OPEN_URL", url);
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, wlen);
    HINSTANCE res = ShellExecuteW(NULL, L"open", wurl, NULL, NULL, SW_SHOWNORMAL);
    free(wurl);
    INT_PTR code = (INT_PTR)res;
    if (code <= 32) {
        wf_log("KAKAO", "%s ShellExecuteW failed (code=%lld) for %s",
               tag ? tag : "OPEN_URL", (long long)code, url);
    } else {
        wf_log("KAKAO", "%s opened browser -> %s", tag ? tag : "OPEN_URL", url);
    }
}

static void build_server_url(const char *path, char *out, size_t cap) {
    char base[512];
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(base, g_server_url, sizeof(base) - 1);
    base[sizeof(base) - 1] = '\0';
    LeaveCriticalSection(&g_cs);
    snprintf(out, cap, "%s%s", base, path ? path : "");
}

static void strip_lang_suffix(const char *key, char *out, size_t cap) {
    size_t len = strlen(key);
    if (len > 2 &&
        ((key[len - 2] == 'E' && key[len - 1] == 'N') ||
         (key[len - 2] == 'K' && key[len - 1] == 'O') ||
         (key[len - 2] == 'T' && key[len - 1] == 'H'))) {
        len -= 2;
    }
    if (len >= cap) len = cap - 1;
    memcpy(out, key, len);
    out[len] = '\0';
}

static int is_same_server_url(const char *url) {
    char base[512];
    if (!url || !url[0]) return 0;
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(base, g_server_url, sizeof(base) - 1);
    base[sizeof(base) - 1] = '\0';
    LeaveCriticalSection(&g_cs);
    size_t blen = strlen(base);
    if (blen == 0 || _strnicmp(url, base, blen) != 0) return 0;
    char next = url[blen];
    return next == '\0' || next == '/' || next == '?' || next == '#';
}

static FREObject fn_show_in_app_webview(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    const char *event_code = (const char *)data;
    char *url = (argc >= 1 && argv && argv[0]) ? fre_get_utf8_dup(argv[0]) : NULL;
    if (url && url[0] != '\0') {
        if (is_same_server_url(url)) {
            if (!wf_news_reader_open(url)) {
                open_url_in_browser(event_code, url);
            }
        } else {
            open_url_in_browser(event_code, url);
        }
    } else {
        wf_log("KAKAO", "%s called with no URL", event_code ? event_code : "KGSUPPORT_SHOWINAPPWEBVIEW");
    }
    free(url);
    dispatch_result_and_event(ctx, 0, 0, event_code, "{\"isSuccess\":\"true\",\"resultCode\":200}");
    return NULL;
}

static FREObject fn_show_notice_view(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)argc; (void)argv;
    const char *event_code = (const char *)data;
    char url[640];
    build_server_url("/game/news", url, sizeof(url));
    if (!wf_news_reader_open(url)) {
        open_url_in_browser(event_code, url);
    }
    dispatch_result_and_event(ctx, 0, 0, event_code, "{\"isSuccess\":\"true\",\"resultCode\":200}");
    return NULL;
}

static FREObject fn_get_value(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data;
    if (argc < 1 || !argv || !argv[0]) {
        wf_log("KAKAO", "KGAPPOPTION_GETVALUE(<none>) -> \"\"");
        return fre_str("");
    }
    char *key = fre_get_utf8_dup(argv[0]);
    if (!key) return fre_str("");

    char base_key[128];
    strip_lang_suffix(key, base_key, sizeof(base_key));

    const char *val = "";
    char url_buf[640] = "";
    if (strcmp(key, "useCoupon") == 0) {
        val = "false";
    } else if (strcmp(key, "hideFacebook") == 0) {
        val = "true";
    } else if (strcmp(key, "urlFriendFollowServer") == 0) {
        build_server_url("", url_buf, sizeof(url_buf));
        val = url_buf;
    } else if (strcmp(base_key, "urlHomeNews") == 0 ||
               strcmp(base_key, "urlNotice") == 0 ||
               strcmp(base_key, "urlTitleMenuNews") == 0) {
        build_server_url("/game/news", url_buf, sizeof(url_buf));
        val = url_buf;
    }

    wf_log("KAKAO", "KGAPPOPTION_GETVALUE(%s) -> %s", key, val);
    free(key);
    return fre_str(val);
}

static FREObject fn_false_bool(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    return fre_bool(0);
}

static FREObject fn_get_country_upper(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    char buf[64];
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(buf, g_country_upper, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    LeaveCriticalSection(&g_cs);
    return fre_str(buf);
}

static FREObject fn_get_country_lower(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    char buf[64];
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(buf, g_country_lower, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    LeaveCriticalSection(&g_cs);
    return fre_str(buf);
}

static FREObject fn_get_lang(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    char buf[64];
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(buf, g_lang, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    LeaveCriticalSection(&g_cs);
    return fre_str(buf);
}

static FREObject fn_get_device_id(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    char buf[128];
    EnterCriticalSection(&g_cs);
    load_config_locked();
    strncpy(buf, g_device_id, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    LeaveCriticalSection(&g_cs);
    return fre_str(buf);
}

static FREObject fn_const_str(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)argc; (void)argv;
    return fre_str((const char *)data);
}

/* ---------- Registration Table (55 functions; KGLOG_WRITEACTIONLOG omitted) ---------- */

#define FN_ASYNC_OK(name) { (const uint8_t *)(name), (void *)(name), fn_async_ok }
#define FN_NOOP(name)     { (const uint8_t *)(name), (void *)(name), fn_noop_null }

static FREObject fn_get_dark_mode(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data; (void)argc; (void)argv;
    EnterCriticalSection(&g_cs);
    load_config_locked();
    int dm = g_dark_mode_enabled;
    LeaveCriticalSection(&g_cs);
    wf_log("DARK", "WF_GET_DARK_MODE -> %d", dm);
    FREObject out = NULL;
    FRENewObjectFromBool(dm ? 1 : 0, &out);
    return out;
}

static wchar_t g_storage_dir[512], g_app_dir[512]; /* set once at startup, on the AIR main thread */

/* AS3: (applicationStorageDirectory.nativePath, applicationDirectory.nativePath) */
static FREObject fn_set_folders(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data;
    wchar_t *dst[2] = { g_storage_dir, g_app_dir };
    for (uint32_t i = 0; i < 2 && i < argc; i++) {
        uint32_t len = 0;
        const uint8_t *s = NULL;
        if (FREGetObjectAsUTF8(argv[i], &len, &s) != FRE_OK || !s ||
            !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)s, -1, dst[i], 512)) dst[i][0] = 0;
    }
    return NULL;
}

/* app-storage:/, app:/ or drive path -> 1 it exists, 0 it does not, -1 unknown (the caller asks AIR) */
static FREObject fn_file_exists(FREContext ctx, void *data, uint32_t argc, FREObject argv[]) {
    (void)ctx; (void)data;
    int32_t res = -1;
    uint32_t len = 0;
    const uint8_t *raw = NULL;
    if (argc >= 1 && FREGetObjectAsUTF8(argv[0], &len, &raw) == FRE_OK && raw && len > 3) {
        const char *path = (const char *)raw;
        const wchar_t *root = L"";
        int known = 1;
        if (strncmp(path, "app-storage:/", 13) == 0) { root = g_storage_dir; path += 12; known = root[0] != 0; }
        else if (strncmp(path, "app:/", 5) == 0) { root = g_app_dir; path += 4; known = root[0] != 0; }
        else if (path[1] != ':') known = 0;
        wchar_t w[1536];
        size_t n = wcslen(root);
        /* '%' would be a URL escape; asset names never have one, so leave those to AIR */
        if (known && !strchr(path, '%')) {
            memcpy(w, root, n * sizeof(wchar_t));
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, w + n, (int)(1536 - n)) > 0) {
                for (wchar_t *p = w; *p; p++) if (*p == L'/') *p = L'\\';
                if (GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES) {
                    res = 1;
                } else {
                    DWORD e = GetLastError();
                    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) res = 0;
                }
            }
        }
    }
    FREObject out = NULL;
    FRENewObjectFromInt32(res, &out);
    return out;
}

static const FRENamedFunction g_functions[] = {
    { (const uint8_t *)"WF_FILE_EXISTS", NULL, fn_file_exists },
    { (const uint8_t *)"WF_SET_FOLDERS", NULL, fn_set_folders },
    { (const uint8_t *)"WF_GET_DARK_MODE", NULL, fn_get_dark_mode },
    { (const uint8_t *)"GETLASTRESULT", NULL, fn_get_last_result },

    FN_NOOP("KGSESSION_INITIALIZESDK"),
    { (const uint8_t *)"KGSESSION_LOADAPPINFOS", NULL, fn_load_app_infos },
    { (const uint8_t *)"KGSESSION_START", (void *)"KGSESSION_START", fn_login_async },
    FN_ASYNC_OK("KGSESSION_PAUSE"),
    FN_ASYNC_OK("KGSESSION_RESUME"),
    FN_ASYNC_OK("KGSESSION_LOGIN"),
    { (const uint8_t *)"KGSESSIONFORCUSTOMUI_LOGIN", (void *)"KGSESSIONFORCUSTOMUI_LOGIN", fn_login_async },
    FN_ASYNC_OK("KGSESSION_LOGOUT"),
    FN_ASYNC_OK("KGSESSIONFORCUSTOMUI_LOGOUT"),
    FN_ASYNC_OK("KGSESSION_UNREGISTER"),
    FN_ASYNC_OK("KGSESSIONFORCUSTOMUI_UNREGISTER"),
    FN_ASYNC_OK("KGSESSION_CONNECT"),
    FN_ASYNC_OK("KGSESSIONFORCUSTOMUI_CONNECT"),

    FN_ASYNC_OK("KGLOCALPLAYER_GETCURRENTPLAYER"),
    FN_ASYNC_OK("KGPLAYER_LOADFRIENDPLAYERS"),
    FN_ASYNC_OK("KGIDPPROFILE_REFRESHLOCALIDPPROFILE"),

    { (const uint8_t *)"KGAPPOPTION_ISINREVIEW", NULL, fn_false_bool },
    { (const uint8_t *)"KGAPPOPTION_GETGAMESERVERADDRESS", NULL, fn_get_server_url },
    { (const uint8_t *)"KGAPPOPTION_GETCDNADDRESS", NULL, fn_get_cdn_url },
    { (const uint8_t *)"KGAPPOPTION_GETVALUE", NULL, fn_get_value },
    FN_NOOP("KGAPPOPTION_SHOWUPDATERECOMMENDEDPOPOUP"),

    FN_ASYNC_OK("KGPROMOTION_SHOWSTARTINGPROMOTIONPOPUPS"),
    FN_ASYNC_OK("KGPROMOTION_SHOWENDINGPROMOTIONPOPUPS"),
    FN_ASYNC_OK("KGCOUPON_SHOWCOUPONPOPUP"),

    FN_ASYNC_OK("KGPUSH_ENABLEPUSH"),
    { (const uint8_t *)"KGPUSH_ISENABLEPUSH", NULL, fn_false_bool },

    FN_ASYNC_OK("KGSUPPORT_SHOWCWVIEW"),
    { (const uint8_t *)"KGSUPPORT_SHOWNOTICEVIEW", (void *)"KGSUPPORT_SHOWNOTICEVIEW", fn_show_notice_view },
    { (const uint8_t *)"KGSUPPORT_SHOWNOTICEVIEWFORONEDAY", (void *)"KGSUPPORT_SHOWNOTICEVIEWFORONEDAY", fn_show_notice_view },
    { (const uint8_t *)"KGSUPPORT_SHOWNOTICEONLYVIEW", (void *)"KGSUPPORT_SHOWNOTICEONLYVIEW", fn_show_notice_view },
    FN_ASYNC_OK("KGSUPPORT_SHOWEVENTWALL"),
    FN_ASYNC_OK("KGSUPPORT_SHOWEVENTPROGRESSWALL"),
    FN_ASYNC_OK("KGSUPPORT_SHOWDAUMCAFEVIEW"),
    FN_ASYNC_OK("KGSUPPORT_SHOWGACHAODDSVIEW"),
    { (const uint8_t *)"KGSUPPORT_SHOWINAPPWEBVIEW", (void *)"KGSUPPORT_SHOWINAPPWEBVIEW", fn_show_in_app_webview },

    FN_ASYNC_OK("KGLOG_WRITENETWORKLOG"),
    FN_ASYNC_OK("KGLOG_WRITEROUNDLOG"),
    FN_ASYNC_OK("KGLOG_WRITERESOURCELOG"),
    FN_ASYNC_OK("KGLOG_WRITEITEMLOG"),

    { (const uint8_t *)"KGSYSTEM_GETLANGUAGECODE", NULL, fn_get_lang },
    { (const uint8_t *)"KGSYSTEM_GETCOUNTRYCODE", NULL, fn_get_country_upper },
    { (const uint8_t *)"KGSYSTEM_GETDEVICEID", NULL, fn_get_device_id },
    { (const uint8_t *)"KGSYSTEM_GETDEVICEMODEL", (void *)"Desktop", fn_const_str },
    { (const uint8_t *)"KGSYSTEM_GETGEOCOUNTRYCODE", NULL, fn_get_country_lower },
    { (const uint8_t *)"KGSYSTEM_GETOSNAME", (void *)"Windows", fn_const_str },
    { (const uint8_t *)"KGSYSTEM_ISNETWORKCONNECTED", (void *)"true", fn_const_str },
    { (const uint8_t *)"KGSYSTEM_GETNETWORKTYPE", (void *)"WIFI", fn_const_str },

    { (const uint8_t *)"KGGOOGLEGAMES_ISLOGGEDIN", NULL, fn_false_bool },
    FN_ASYNC_OK("KGGOOGLEGAMES_LOGIN"),
    FN_ASYNC_OK("KGGOOGLEGAMES_LOGOUT"),
    FN_NOOP("KGGOOGLEGAMESACHIEVEMENTS_UNLOCK"),
    FN_NOOP("KGGOOGLEGAMESACHIEVEMENTS_SHOWACHIEVEMENTVIEW"),

    FN_NOOP("SESISOFT_OPENGOOGLEPLAY"),
    { (const uint8_t *)"SESISOFT_GETTELEPHONYCOUNTRY", NULL, fn_get_country_upper }
};

/* ---------- AIR Extension Entry Points ---------- */

static void kakao_context_initializer(
    void *extData,
    const uint8_t *ctxType,
    FREContext ctx,
    uint32_t *numFunctionsToSet,
    const FRENamedFunction **functionsToSet
) {
    (void)extData;
    EnterCriticalSection(&g_cs);
    g_ctx_gen++;
    g_active_ctx = ctx;
    load_config_locked();
    LeaveCriticalSection(&g_cs);

    *numFunctionsToSet = (uint32_t)(sizeof(g_functions) / sizeof(g_functions[0]));
    *functionsToSet = g_functions;
    wf_log("KAKAO", "Context initialized (type=%s, functions=%u)",
           ctxType ? (const char *)ctxType : "null", *numFunctionsToSet);
}

static void kakao_context_finalizer(FREContext ctx) {
    EnterCriticalSection(&g_cs);
    if (g_active_ctx == ctx) {
        g_active_ctx = NULL;
        g_ctx_gen++;
    }
    LeaveCriticalSection(&g_cs);
    wf_log("KAKAO", "Context finalized");
}

__declspec(dllexport) void KakaoExtInitializer(
    void **extDataToSet,
    FREContextInitializer *ctxInitializerToSet,
    FREContextFinalizer *ctxFinalizerToSet
) {
    if (!g_cs_ready) {
        InitializeCriticalSection(&g_cs);
        g_cs_ready = 1;
    }
    if (!GetEnvironmentVariableA("WF_DATA_NAME", NULL, 0)) {
        /* started without the launcher: hold window 1's names (see claim_window() in launcher.c) */
        CreateMutexW(NULL, FALSE, L"Local\\WorldFlipperWindow1");
        CreateMutexW(NULL, FALSE, L"Local\\WorldFlipperGame1");
    }
    *extDataToSet = NULL;
    *ctxInitializerToSet = kakao_context_initializer;
    *ctxFinalizerToSet = kakao_context_finalizer;
    wf_log("KAKAO", "Extension initialized");
}

__declspec(dllexport) void KakaoExtFinalizer(void *extData) {
    (void)extData;
    EnterCriticalSection(&g_cs);
    g_active_ctx = NULL;
    g_ctx_gen++;
    free(g_last_result);
    g_last_result = NULL;
    g_config_loaded = 0;
    LeaveCriticalSection(&g_cs);
    wf_log("KAKAO", "Extension finalized");
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    (void)hinstDLL;
    if (fdwReason == DLL_PROCESS_ATTACH) {
        if (!g_cs_ready) {
            InitializeCriticalSection(&g_cs);
            g_cs_ready = 1;
        }
    } else if (fdwReason == DLL_PROCESS_DETACH && lpvReserved == NULL) {
        free(g_last_result);
        g_last_result = NULL;
        if (g_cs_ready) {
            DeleteCriticalSection(&g_cs);
            g_cs_ready = 0;
        }
    }
    return TRUE;
}
