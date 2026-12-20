#include "news_reader.h"
#include "fre_helpers.h"
#include <winhttp.h>
#include <shellapi.h>
#include <ctype.h>
#include <wchar.h>

/* Matches wf-windows/launcher/theme.h light palette */
#define NR_CLR_BG           RGB(245, 247, 250)
#define NR_CLR_HEADER       RGB(238, 242, 247)
#define NR_CLR_CARD         RGB(255, 255, 255)
#define NR_CLR_BORDER       RGB(190, 200, 214)
#define NR_CLR_CARD_BDR     RGB(218, 224, 233)
#define NR_CLR_TEXT         RGB(30, 41, 59)
#define NR_CLR_MUTED        RGB(100, 116, 139)
#define NR_CLR_ACCENT       RGB(26, 110, 209)
#define NR_CLR_ACCENT_SOFT  RGB(224, 236, 251)
#define NR_CLR_HOVER        RGB(228, 234, 242)
#define NR_CLR_CLOSE_BG     RGB(254, 226, 226)
#define NR_CLR_CLOSE_BDR    RGB(248, 113, 113)
#define NR_CLR_CLOSE_TEXT   RGB(185, 28, 28)
#define NR_CLR_ERROR_BG     RGB(254, 242, 242)
#define NR_CLR_ERROR_BDR    RGB(252, 165, 165)
#define NR_CLR_ERROR_TEXT   RGB(153, 27, 27)
#define NR_CLR_STRIPE       RGB(248, 250, 252)

#define NR_WM_LOADED        (WM_APP + 102)
#define NR_TIMER_SYNC       0x4E52

#define NR_MAX_NAV_ITEMS    8
#define NR_MAX_HISTORY      32
#define NR_MAX_HTML_BYTES   (2 * 1024 * 1024)
#define NR_MAX_BLOCKS       4096
#define NR_MAX_CELLS        6

#define NR_CLASS_NAME       L"WFNewsReaderOverlay"

typedef enum {
    NR_BLK_CARD_START = 0,
    NR_BLK_CARD_END,
    NR_BLK_H2,
    NR_BLK_H3,
    NR_BLK_META,
    NR_BLK_TEXT,
    NR_BLK_BULLET,
    NR_BLK_LINK,
    NR_BLK_ROW,
    NR_BLK_ROW_HDR
} nr_block_kind_t;

typedef struct {
    nr_block_kind_t kind;
    wchar_t *text;
    char *href; /* resolved absolute URL for NR_BLK_LINK */
    wchar_t *cells[NR_MAX_CELLS];
    int cell_count;
    RECT rc;    /* document coords (populated during layout) */
    int card_idx;
} nr_block_t;

typedef struct {
    wchar_t label[64];
    char url[1024];
    RECT rc;
    int active;
} nr_nav_item_t;

typedef struct {
    RECT rc;        /* document coords for cards */
    int is_error;
} nr_card_rect_t;

typedef struct {
    wchar_t server_name[128];
    wchar_t page_title[128];
    nr_nav_item_t nav[NR_MAX_NAV_ITEMS];
    int nav_count;
    nr_nav_item_t pager[2]; /* 0 = Newer, 1 = Older */
    int has_newer;
    int has_older;
    wchar_t pager_label[64];
    nr_block_t *blocks;
    int block_count;
    int block_cap;
    nr_card_rect_t *cards;
    int card_count;
    int card_cap;
    char base_url[1024];
    char origin[256];
    int is_error;
} nr_doc_t;

typedef struct {
    uint64_t req_id;
    char url[1024];
    int ok;
    DWORD status_code;
    char *html;
    size_t html_len;
    wchar_t err_msg[256];
    HWND hwnd;
} nr_fetch_result_t;

typedef struct {
    int id; /* 0=back, 1=refresh, 2=browser, 3=close */
    wchar_t label[32];
    RECT rc;
    int enabled;
} nr_btn_t;

typedef struct {
    HWND hwnd;
    HWND parent;
    int last_pw;
    int last_ph;
    int dpi;
    HFONT f_server;
    HFONT f_title;
    HFONT f_h2;
    HFONT f_h3;
    HFONT f_body;
    HFONT f_body_bold;
    HFONT f_meta;
    HFONT f_ui;
    HFONT f_ui_bold;

    char current_url[1024];
    char history[NR_MAX_HISTORY][1024];
    int history_len;

    nr_doc_t *doc;
    int loading;
    uint64_t req_seq;

    int header_h;
    int content_top;
    int scroll_y;
    int content_h;
    int client_w;
    int client_h;

    nr_btn_t btns[4];
    int hover_btn;     /* index in btns, or -1 */
    int hover_nav;     /* index in doc->nav, or -1 */
    int hover_pager;   /* 0/1, or -1 */
    int hover_link;    /* index in doc->blocks, or -1 */
    RECT pager_rc[2];
    RECT pager_label_rc;
    int pager_bar_y;
    int has_pager_bar;
} nr_state_t;

static HWND g_nr_hwnd = NULL;
static int g_nr_class_registered = 0;

static int nr_sc(int px, int dpi) {
    return MulDiv(px, dpi, 96);
}

static int nr_get_dpi(HWND hwnd) {
    HDC hdc = GetDC(hwnd);
    int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
    if (hdc) ReleaseDC(hwnd, hdc);
    return dpi > 0 ? dpi : 96;
}

/* ---------- String & URL Helpers ---------- */

static wchar_t *nr_utf8_to_wide_n(const char *s, size_t n) {
    if (!s || n == 0) {
        return (wchar_t *)calloc(1, sizeof(wchar_t));
    }
    int wlen = MultiByteToWideChar(CP_UTF8, 0, s, (int)n, NULL, 0);
    if (wlen <= 0) {
        return (wchar_t *)calloc(1, sizeof(wchar_t));
    }
    wchar_t *w = (wchar_t *)malloc(((size_t)wlen + 1) * sizeof(wchar_t));
    if (!w) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, s, (int)n, w, wlen);
    w[wlen] = L'\0';
    return w;
}

static wchar_t *nr_wdup(const wchar_t *s) {
    if (!s) s = L"";
    size_t len = wcslen(s);
    wchar_t *c = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
    if (!c) return NULL;
    memcpy(c, s, (len + 1) * sizeof(wchar_t));
    return c;
}

static char *nr_sdup(const char *s) {
    if (!s) s = "";
    size_t len = strlen(s);
    char *c = (char *)malloc(len + 1);
    if (!c) return NULL;
    memcpy(c, s, len + 1);
    return c;
}

static int nr_is_http_url(const char *url) {
    if (!url || !url[0]) return 0;
    const char *rest = NULL;
    if (_strnicmp(url, "http://", 7) == 0) rest = url + 7;
    else if (_strnicmp(url, "https://", 8) == 0) rest = url + 8;
    else return 0;
    if (!*rest || *rest == '/' || *rest == '?' || *rest == '#') return 0;
    for (const unsigned char *p = (const unsigned char *)url; *p; p++) {
        if (*p <= 0x20 || *p == 0x7f) return 0;
    }
    return 1;
}

static void nr_extract_origin(const char *url, char *out, size_t cap) {
    out[0] = '\0';
    if (!nr_is_http_url(url)) return;
    const char *p = strstr(url, "://");
    if (!p) return;
    p += 3;
    while (*p && *p != '/' && *p != '?' && *p != '#') p++;
    size_t n = (size_t)(p - url);
    if (n >= cap) n = cap - 1;
    memcpy(out, url, n);
    out[n] = '\0';
}

static void nr_resolve_url(const char *base_url, const char *origin, const char *href, char *out, size_t cap) {
    out[0] = '\0';
    if (!href || !href[0]) return;
    while (*href == ' ' || *href == '\t' || *href == '\r' || *href == '\n') href++;
    if (_strnicmp(href, "http://", 7) == 0 || _strnicmp(href, "https://", 8) == 0) {
        strncpy(out, href, cap - 1);
        out[cap - 1] = '\0';
        return;
    }
    if (!origin || !origin[0]) return;
    if (href[0] == '/') {
        snprintf(out, cap, "%s%s", origin, href);
        return;
    }
    if (href[0] == '?') {
        char base_path[1024];
        strncpy(base_path, base_url, sizeof(base_path) - 1);
        base_path[sizeof(base_path) - 1] = '\0';
        char *q = strchr(base_path, '?');
        if (q) *q = '\0';
        snprintf(out, cap, "%s%s", base_path, href);
        return;
    }
    char base_dir[1024];
    strncpy(base_dir, base_url, sizeof(base_dir) - 1);
    base_dir[sizeof(base_dir) - 1] = '\0';
    char *q = strchr(base_dir, '?');
    if (q) *q = '\0';
    char *slash = strrchr(base_dir, '/');
    if (slash && slash > base_dir + 8) slash[1] = '\0';
    snprintf(out, cap, "%s%s", base_dir, href);
}

static int nr_same_origin(const char *origin, const char *url) {
    if (!origin || !origin[0] || !nr_is_http_url(url)) return 0;
    size_t olen = strlen(origin);
    if (_strnicmp(url, origin, olen) != 0) return 0;
    char next = url[olen];
    return next == '\0' || next == '/' || next == '?' || next == '#';
}

static int nr_url_matches_tab(const char *current_url, const char *tab_url) {
    if (!current_url[0] || !tab_url[0]) return 0;
    const char *cq = strchr(current_url, '?');
    const char *tq = strchr(tab_url, '?');
    size_t clen = cq ? (size_t)(cq - current_url) : strlen(current_url);
    size_t tlen = tq ? (size_t)(tq - tab_url) : strlen(tab_url);
    if (clen == tlen && _strnicmp(current_url, tab_url, clen) == 0) return 1;
    if (clen > tlen && current_url[tlen] == '/' && _strnicmp(current_url, tab_url, tlen) == 0) return 1;
    return 0;
}

static void nr_open_external_browser(const char *url) {
    if (!nr_is_http_url(url)) return;
    wchar_t *wurl = nr_utf8_to_wide_n(url, strlen(url));
    if (!wurl) return;
    HINSTANCE res = ShellExecuteW(NULL, L"open", wurl, NULL, NULL, SW_SHOWNORMAL);
    free(wurl);
    wf_log("NEWS", "Open external browser (%lld) -> %s", (long long)(INT_PTR)res, url);
}

/* ---------- Growable UTF-8 Builder ---------- */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int last_space;
} nr_str_t;

static void nr_str_init(nr_str_t *s) {
    s->cap = 128;
    s->len = 0;
    s->last_space = 1;
    s->data = (char *)malloc(s->cap);
    if (s->data) s->data[0] = '\0';
}

static void nr_str_free(nr_str_t *s) {
    free(s->data);
    s->data = NULL;
    s->len = 0;
    s->cap = 0;
}

static void nr_str_reserve(nr_str_t *s, size_t extra) {
    if (!s->data) return;
    size_t need = s->len + extra + 1;
    if (need <= s->cap) return;
    size_t ncap = s->cap ? s->cap : 128;
    while (ncap < need) ncap *= 2;
    char *p = (char *)realloc(s->data, ncap);
    if (!p) return;
    s->data = p;
    s->cap = ncap;
}

static void nr_str_putc(nr_str_t *s, char c) {
    nr_str_reserve(s, 1);
    if (!s->data || s->len + 1 >= s->cap) return;
    s->data[s->len++] = c;
    s->data[s->len] = '\0';
    s->last_space = (c == ' ' || c == '\n' || c == '\t');
}

static void nr_str_put_codepoint(nr_str_t *s, unsigned int cp) {
    if (cp == 0 || cp > 0x10FFFF) return;
    if (cp == 0x00A0) cp = ' ';
    if (cp < 0x80) {
        nr_str_putc(s, (char)cp);
    } else if (cp < 0x800) {
        nr_str_putc(s, (char)(0xC0 | (cp >> 6)));
        nr_str_putc(s, (char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        nr_str_putc(s, (char)(0xE0 | (cp >> 12)));
        nr_str_putc(s, (char)(0x80 | ((cp >> 6) & 0x3F)));
        nr_str_putc(s, (char)(0x80 | (cp & 0x3F)));
    } else {
        nr_str_putc(s, (char)(0xF0 | (cp >> 18)));
        nr_str_putc(s, (char)(0x80 | ((cp >> 12) & 0x3F)));
        nr_str_putc(s, (char)(0x80 | ((cp >> 6) & 0x3F)));
        nr_str_putc(s, (char)(0x80 | (cp & 0x3F)));
    }
}

static void nr_str_put_entity(nr_str_t *s, const char *ent, size_t len) {
    if (len == 3 && strncmp(ent, "amp", 3) == 0)   { nr_str_putc(s, '&'); return; }
    if (len == 2 && strncmp(ent, "lt", 2) == 0)    { nr_str_putc(s, '<'); return; }
    if (len == 2 && strncmp(ent, "gt", 2) == 0)    { nr_str_putc(s, '>'); return; }
    if (len == 4 && strncmp(ent, "quot", 4) == 0)  { nr_str_putc(s, '"'); return; }
    if (len == 4 && strncmp(ent, "apos", 4) == 0)  { nr_str_putc(s, '\''); return; }
    if (len == 4 && strncmp(ent, "nbsp", 4) == 0)  { nr_str_putc(s, ' '); return; }
    if (len == 5 && strncmp(ent, "ndash", 5) == 0) { nr_str_put_codepoint(s, 0x2013); return; }
    if (len == 5 && strncmp(ent, "mdash", 5) == 0) { nr_str_put_codepoint(s, 0x2014); return; }
    if (len == 6 && strncmp(ent, "hellip", 6) == 0){ nr_str_put_codepoint(s, 0x2026); return; }
    if (len >= 2 && ent[0] == '#') {
        unsigned int cp = 0;
        if (ent[1] == 'x' || ent[1] == 'X') {
            for (size_t i = 2; i < len; i++) {
                char c = ent[i];
                if (c >= '0' && c <= '9') cp = cp * 16 + (unsigned int)(c - '0');
                else if (c >= 'a' && c <= 'f') cp = cp * 16 + (unsigned int)(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') cp = cp * 16 + (unsigned int)(c - 'A' + 10);
                else { cp = 0; break; }
            }
        } else {
            for (size_t i = 1; i < len; i++) {
                char c = ent[i];
                if (c >= '0' && c <= '9') cp = cp * 10 + (unsigned int)(c - '0');
                else { cp = 0; break; }
            }
        }
        if (cp > 0) { nr_str_put_codepoint(s, cp); return; }
    }
    nr_str_putc(s, '&');
    for (size_t i = 0; i < len; i++) nr_str_putc(s, ent[i]);
    nr_str_putc(s, ';');
}

static void nr_str_put_text(nr_str_t *s, const char *p, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char c = p[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!s->last_space && s->len > 0) nr_str_putc(s, ' ');
        } else if (c == '&') {
            size_t j = i + 1;
            while (j < n && j - i <= 12 && p[j] != ';' && p[j] != '&' && p[j] != ' ') j++;
            if (j < n && p[j] == ';') {
                nr_str_put_entity(s, p + i + 1, j - i - 1);
                i = j;
            } else {
                nr_str_putc(s, '&');
            }
        } else {
            nr_str_putc(s, c);
        }
    }
}

static void nr_str_trim(nr_str_t *s) {
    if (!s->data) return;
    while (s->len > 0 && (s->data[s->len - 1] == ' ' || s->data[s->len - 1] == '\t' ||
                          s->data[s->len - 1] == '\r' || s->data[s->len - 1] == '\n')) {
        s->data[--s->len] = '\0';
    }
    size_t start = 0;
    while (start < s->len && (s->data[start] == ' ' || s->data[start] == '\t' ||
                              s->data[start] == '\r' || s->data[start] == '\n')) {
        start++;
    }
    if (start > 0) {
        memmove(s->data, s->data + start, s->len - start + 1);
        s->len -= start;
    }
}

static void nr_decode_attr_entities(const char *src, size_t n, char *out, size_t cap) {
    nr_str_t s;
    nr_str_init(&s);
    for (size_t i = 0; i < n; i++) {
        if (src[i] == '&') {
            size_t j = i + 1;
            while (j < n && j - i <= 12 && src[j] != ';' && src[j] != '&') j++;
            if (j < n && src[j] == ';') {
                nr_str_put_entity(&s, src + i + 1, j - i - 1);
                i = j;
                continue;
            }
        }
        nr_str_putc(&s, src[i]);
    }
    nr_str_trim(&s);
    if (s.data && cap > 0) {
        strncpy(out, s.data, cap - 1);
        out[cap - 1] = '\0';
    } else if (cap > 0) {
        out[0] = '\0';
    }
    nr_str_free(&s);
}

/* ---------- HTML Document Storage ---------- */

static nr_doc_t *nr_doc_new(const char *url) {
    nr_doc_t *d = (nr_doc_t *)calloc(1, sizeof(nr_doc_t));
    if (!d) return NULL;
    if (url) {
        strncpy(d->base_url, url, sizeof(d->base_url) - 1);
        nr_extract_origin(url, d->origin, sizeof(d->origin));
    }
    return d;
}

static void nr_doc_free(nr_doc_t *d) {
    if (!d) return;
    for (int i = 0; i < d->block_count; i++) {
        free(d->blocks[i].text);
        free(d->blocks[i].href);
        for (int c = 0; c < NR_MAX_CELLS; c++) free(d->blocks[i].cells[c]);
    }
    free(d->blocks);
    free(d->cards);
    free(d);
}

static nr_block_t *nr_doc_add_block(nr_doc_t *d, nr_block_kind_t kind) {
    if (d->block_count >= NR_MAX_BLOCKS) return NULL;
    if (d->block_count == d->block_cap) {
        int ncap = d->block_cap ? d->block_cap * 2 : 64;
        if (ncap > NR_MAX_BLOCKS) ncap = NR_MAX_BLOCKS;
        nr_block_t *nb = (nr_block_t *)realloc(d->blocks, (size_t)ncap * sizeof(nr_block_t));
        if (!nb) return NULL;
        d->blocks = nb;
        d->block_cap = ncap;
    }
    nr_block_t *b = &d->blocks[d->block_count++];
    memset(b, 0, sizeof(*b));
    b->kind = kind;
    b->card_idx = d->card_count - 1;
    return b;
}

static int nr_doc_add_card(nr_doc_t *d, int is_error) {
    if (d->card_count == d->card_cap) {
        int ncap = d->card_cap ? d->card_cap * 2 : 16;
        nr_card_rect_t *nc = (nr_card_rect_t *)realloc(d->cards, (size_t)ncap * sizeof(nr_card_rect_t));
        if (!nc) return -1;
        d->cards = nc;
        d->card_cap = ncap;
    }
    int idx = d->card_count++;
    memset(&d->cards[idx], 0, sizeof(d->cards[idx]));
    d->cards[idx].is_error = is_error;
    return idx;
}

static void nr_flush_block_text(nr_doc_t *d, nr_block_kind_t kind, nr_str_t *buf, const char *href) {
    nr_str_trim(buf);
    if (!buf->data || buf->len == 0) {
        buf->len = 0;
        if (buf->data) buf->data[0] = '\0';
        buf->last_space = 1;
        return;
    }
    nr_block_t *b = nr_doc_add_block(d, kind);
    if (b) {
        b->text = nr_utf8_to_wide_n(buf->data, buf->len);
        if (href && href[0]) b->href = nr_sdup(href);
    }
    buf->len = 0;
    buf->data[0] = '\0';
    buf->last_space = 1;
}

/* ---------- Lightweight HTML Parser ---------- */

static int nr_get_attr(const char *tag_start, const char *tag_end, const char *name, char *out, size_t cap) {
    out[0] = '\0';
    size_t nlen = strlen(name);
    const char *p = tag_start;
    while (p < tag_end && *p && !isspace((unsigned char)*p) && *p != '>' && *p != '/') p++;
    while (p < tag_end) {
        while (p < tag_end && isspace((unsigned char)*p)) p++;
        if (p >= tag_end || *p == '>' || *p == '/') break;
        const char *kstart = p;
        while (p < tag_end && *p != '=' && !isspace((unsigned char)*p) && *p != '>' && *p != '/') p++;
        size_t klen = (size_t)(p - kstart);
        while (p < tag_end && isspace((unsigned char)*p)) p++;
        const char *vstart = NULL;
        size_t vlen = 0;
        if (p < tag_end && *p == '=') {
            p++;
            while (p < tag_end && isspace((unsigned char)*p)) p++;
            if (p < tag_end && (*p == '"' || *p == '\'')) {
                char q = *p++;
                vstart = p;
                while (p < tag_end && *p != q) p++;
                vlen = (size_t)(p - vstart);
                if (p < tag_end && *p == q) p++;
            } else {
                vstart = p;
                while (p < tag_end && !isspace((unsigned char)*p) && *p != '>') p++;
                vlen = (size_t)(p - vstart);
            }
        }
        if (klen == nlen && _strnicmp(kstart, name, nlen) == 0 && vstart) {
            nr_decode_attr_entities(vstart, vlen, out, cap);
            return 1;
        }
    }
    return 0;
}

static int nr_has_class(const char *cls_attr, const char *needle) {
    if (!cls_attr || !needle) return 0;
    size_t nlen = strlen(needle);
    const char *p = cls_attr;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        const char *s = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if ((size_t)(p - s) == nlen && _strnicmp(s, needle, nlen) == 0) return 1;
    }
    return 0;
}

static void nr_copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t len = strlen(src);
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static nr_doc_t *nr_parse_html(const char *url, const char *html, size_t html_len) {
    nr_doc_t *d = nr_doc_new(url);
    if (!d) return NULL;
    if (!html || html_len == 0) return d;

    const char *p = html;
    const char *end = html + html_len;

    int in_skip = 0;
    int in_title = 0;
    int in_header = 0;
    int in_server_name = 0;
    int in_page_title = 0;
    int in_nav = 0;          /* 1 = game info nav, 2 = pager nav */
    int in_main = 0;
    int in_card = 0;
    int card_depth = 0;
    int in_h2 = 0, in_h3 = 0, in_p = 0, in_p_meta = 0, in_li = 0;
    int in_a = 0;
    int in_nav_a = 0;
    int in_pager_span = 0;
    int in_tr = 0, in_cell = 0, tr_is_hdr = 0;
    nr_block_t *cur_row = NULL;
    char cur_href[1024] = "";
    char nav_href[1024] = "";
    int skip_nav_a = 0;
    int saw_card = 0;

    nr_str_t buf, cell_buf, tmp_buf, a_buf;
    nr_str_init(&buf);
    nr_str_init(&cell_buf);
    nr_str_init(&tmp_buf);
    nr_str_init(&a_buf);

    while (p < end) {
        if (*p != '<') {
            const char *txt = p;
            while (p < end && *p != '<') p++;
            size_t tlen = (size_t)(p - txt);
            if (in_skip) continue;
            if (in_title && !d->page_title[0]) {
                nr_str_put_text(&tmp_buf, txt, tlen);
            } else if (in_server_name || in_page_title || in_nav_a || in_pager_span) {
                nr_str_put_text(&tmp_buf, txt, tlen);
            } else if (in_cell && cur_row) {
                nr_str_put_text(&cell_buf, txt, tlen);
            } else if (in_main && (in_h2 || in_h3 || in_p || in_li)) {
                if (in_a) nr_str_put_text(&a_buf, txt, tlen);
                else nr_str_put_text(&buf, txt, tlen);
            } else if (in_main && in_a && !in_nav) {
                nr_str_put_text(&a_buf, txt, tlen);
            }
            continue;
        }

        if (end - p >= 4 && memcmp(p, "<!--", 4) == 0) {
            p += 4;
            while (end - p >= 3 && memcmp(p, "-->", 3) != 0) p++;
            if (end - p >= 3) p += 3;
            continue;
        }

        const char *tag_start = p + 1;
        const char *gt = tag_start;
        int quote = 0;
        while (gt < end) {
            if (quote) {
                if (*gt == quote) quote = 0;
            } else {
                if (*gt == '"' || *gt == '\'') quote = *gt;
                else if (*gt == '>') break;
            }
            gt++;
        }
        if (gt >= end) break;
        p = gt + 1;

        if (tag_start >= gt) continue;
        int is_close = 0;
        if (*tag_start == '/') {
            is_close = 1;
            tag_start++;
        } else if (*tag_start == '!') {
            continue;
        }

        const char *nend = tag_start;
        while (nend < gt && !isspace((unsigned char)*nend) && *nend != '/') nend++;
        char tag[32];
        size_t nlen = (size_t)(nend - tag_start);
        if (nlen == 0 || nlen >= sizeof(tag)) continue;
        for (size_t i = 0; i < nlen; i++) tag[i] = (char)tolower((unsigned char)tag_start[i]);
        tag[nlen] = '\0';

        if (strcmp(tag, "style") == 0 || strcmp(tag, "script") == 0 || strcmp(tag, "svg") == 0) {
            in_skip = is_close ? 0 : 1;
            continue;
        }
        if (in_skip) continue;

        char cls[256] = "";
        char attr[1024] = "";

        if (!is_close) {
            nr_get_attr(tag_start, gt, "class", cls, sizeof(cls));

            if (strcmp(tag, "title") == 0) {
                in_title = 1;
                tmp_buf.len = 0; if (tmp_buf.data) tmp_buf.data[0] = '\0'; tmp_buf.last_space = 1;
            } else if (strcmp(tag, "header") == 0) {
                in_header = 1;
            } else if (in_header && strcmp(tag, "p") == 0 && nr_has_class(cls, "page-server")) {
                in_server_name = 1;
                tmp_buf.len = 0; if (tmp_buf.data) tmp_buf.data[0] = '\0'; tmp_buf.last_space = 1;
            } else if (in_header && strcmp(tag, "h1") == 0) {
                in_page_title = 1;
                tmp_buf.len = 0; if (tmp_buf.data) tmp_buf.data[0] = '\0'; tmp_buf.last_space = 1;
            } else if (strcmp(tag, "nav") == 0) {
                nr_get_attr(tag_start, gt, "aria-label", attr, sizeof(attr));
                if (_stricmp(attr, "News pages") == 0) in_nav = 2;
                else in_nav = 1;
            } else if (in_nav && strcmp(tag, "a") == 0) {
                skip_nav_a = nr_has_class(cls, "theme-switch") ? 1 : 0;
                if (!skip_nav_a) {
                    in_nav_a = 1;
                    nav_href[0] = '\0';
                    if (nr_get_attr(tag_start, gt, "href", attr, sizeof(attr))) {
                        nr_resolve_url(d->base_url, d->origin, attr, nav_href, sizeof(nav_href));
                    }
                    tmp_buf.len = 0; if (tmp_buf.data) tmp_buf.data[0] = '\0'; tmp_buf.last_space = 1;
                }
            } else if (in_nav == 2 && strcmp(tag, "span") == 0) {
                in_pager_span = 1;
                tmp_buf.len = 0; if (tmp_buf.data) tmp_buf.data[0] = '\0'; tmp_buf.last_space = 1;
            } else if (strcmp(tag, "main") == 0) {
                in_main = 1;
            } else if (in_main && !in_nav &&
                       (strcmp(tag, "section") == 0 || strcmp(tag, "article") == 0)) {
                if (nr_has_class(cls, "card") || !in_card) {
                    if (in_card) {
                        card_depth++;
                    } else {
                        in_card = 1;
                        card_depth = 1;
                        saw_card = 1;
                        nr_doc_add_card(d, 0);
                        nr_doc_add_block(d, NR_BLK_CARD_START);
                    }
                } else {
                    card_depth++;
                }
            } else if (in_main && !in_nav) {
                if (!in_card && (strcmp(tag, "h2") == 0 || strcmp(tag, "h3") == 0 || strcmp(tag, "p") == 0 ||
                                 strcmp(tag, "ul") == 0 || strcmp(tag, "table") == 0)) {
                    if (!saw_card) {
                        in_card = 1;
                        card_depth = 1;
                        saw_card = 1;
                        nr_doc_add_card(d, 0);
                        nr_doc_add_block(d, NR_BLK_CARD_START);
                    }
                }
                if (strcmp(tag, "h2") == 0) {
                    in_h2 = 1;
                    buf.len = 0; if (buf.data) buf.data[0] = '\0'; buf.last_space = 1;
                } else if (strcmp(tag, "h3") == 0) {
                    in_h3 = 1;
                    buf.len = 0; if (buf.data) buf.data[0] = '\0'; buf.last_space = 1;
                } else if (strcmp(tag, "p") == 0) {
                    in_p = 1;
                    in_p_meta = nr_has_class(cls, "text-sm") ? 1 : 0;
                    buf.len = 0; if (buf.data) buf.data[0] = '\0'; buf.last_space = 1;
                } else if (strcmp(tag, "time") == 0) {
                    in_p_meta = 1;
                } else if (strcmp(tag, "li") == 0) {
                    in_li = 1;
                    buf.len = 0; if (buf.data) buf.data[0] = '\0'; buf.last_space = 1;
                } else if (strcmp(tag, "br") == 0) {
                    if (in_p || in_li) {
                        nr_str_trim(&buf);
                        nr_str_putc(&buf, '\n');
                        buf.last_space = 1;
                    }
                } else if (strcmp(tag, "a") == 0) {
                    if (nr_get_attr(tag_start, gt, "href", attr, sizeof(attr))) {
                        nr_resolve_url(d->base_url, d->origin, attr, cur_href, sizeof(cur_href));
                        if (cur_href[0]) {
                            in_a = 1;
                            a_buf.len = 0; if (a_buf.data) a_buf.data[0] = '\0'; a_buf.last_space = 1;
                        }
                    }
                } else if (strcmp(tag, "tr") == 0) {
                    in_tr = 1;
                    tr_is_hdr = 0;
                    cur_row = nr_doc_add_block(d, NR_BLK_ROW);
                } else if (in_tr && (strcmp(tag, "th") == 0 || strcmp(tag, "td") == 0)) {
                    in_cell = 1;
                    cell_buf.len = 0; if (cell_buf.data) cell_buf.data[0] = '\0'; cell_buf.last_space = 1;
                } else if (strcmp(tag, "thead") == 0) {
                    tr_is_hdr = 1;
                }
            }
        } else {
            if (strcmp(tag, "title") == 0 && in_title) {
                in_title = 0;
                nr_str_trim(&tmp_buf);
                if (!d->page_title[0] && tmp_buf.data && tmp_buf.len > 0) {
                    wchar_t *w = nr_utf8_to_wide_n(tmp_buf.data, tmp_buf.len);
                    if (w) {
                        wcsncpy(d->page_title, w, 127);
                        d->page_title[127] = L'\0';
                        free(w);
                    }
                }
            } else if (strcmp(tag, "header") == 0) {
                in_header = 0;
            } else if (strcmp(tag, "p") == 0 && in_server_name) {
                in_server_name = 0;
                nr_str_trim(&tmp_buf);
                if (tmp_buf.data && tmp_buf.len > 0) {
                    wchar_t *w = nr_utf8_to_wide_n(tmp_buf.data, tmp_buf.len);
                    if (w) {
                        wcsncpy(d->server_name, w, 127);
                        d->server_name[127] = L'\0';
                        free(w);
                    }
                }
            } else if (strcmp(tag, "h1") == 0 && in_page_title) {
                in_page_title = 0;
                nr_str_trim(&tmp_buf);
                if (tmp_buf.data && tmp_buf.len > 0) {
                    wchar_t *w = nr_utf8_to_wide_n(tmp_buf.data, tmp_buf.len);
                    if (w) {
                        wcsncpy(d->page_title, w, 127);
                        d->page_title[127] = L'\0';
                        free(w);
                    }
                }
            } else if (strcmp(tag, "a") == 0 && in_nav_a) {
                in_nav_a = 0;
                nr_str_trim(&tmp_buf);
                if (tmp_buf.data && tmp_buf.len > 0 && nav_href[0]) {
                    wchar_t *w = nr_utf8_to_wide_n(tmp_buf.data, tmp_buf.len);
                    if (w) {
                        if (in_nav == 1 && d->nav_count < NR_MAX_NAV_ITEMS) {
                            nr_nav_item_t *it = &d->nav[d->nav_count++];
                            wcsncpy(it->label, w, 63);
                            it->label[63] = L'\0';
                            nr_copy_str(it->url, sizeof(it->url), nav_href);
                            it->active = nr_url_matches_tab(d->base_url, it->url);
                        } else if (in_nav == 2) {
                            if (_wcsicmp(w, L"Newer") == 0) {
                                wcsncpy(d->pager[0].label, L"< Newer", 63);
                                nr_copy_str(d->pager[0].url, sizeof(d->pager[0].url), nav_href);
                                d->has_newer = 1;
                            } else if (_wcsicmp(w, L"Older") == 0) {
                                wcsncpy(d->pager[1].label, L"Older >", 63);
                                nr_copy_str(d->pager[1].url, sizeof(d->pager[1].url), nav_href);
                                d->has_older = 1;
                            }
                        }
                        free(w);
                    }
                }
            } else if (strcmp(tag, "a") == 0 && skip_nav_a) {
                skip_nav_a = 0;
            } else if (strcmp(tag, "span") == 0 && in_pager_span) {
                in_pager_span = 0;
                nr_str_trim(&tmp_buf);
                if (tmp_buf.data && tmp_buf.len > 0) {
                    wchar_t *w = nr_utf8_to_wide_n(tmp_buf.data, tmp_buf.len);
                    if (w) {
                        wcsncpy(d->pager_label, w, 63);
                        d->pager_label[63] = L'\0';
                        free(w);
                    }
                }
            } else if (strcmp(tag, "nav") == 0) {
                in_nav = 0;
            } else if (strcmp(tag, "main") == 0) {
                if (in_card) {
                    nr_doc_add_block(d, NR_BLK_CARD_END);
                    in_card = 0;
                    card_depth = 0;
                }
                in_main = 0;
            } else if (in_main && !in_nav &&
                       (strcmp(tag, "section") == 0 || strcmp(tag, "article") == 0)) {
                if (in_card) {
                    card_depth--;
                    if (card_depth <= 0) {
                        nr_doc_add_block(d, NR_BLK_CARD_END);
                        in_card = 0;
                        card_depth = 0;
                    }
                }
            } else if (in_main && !in_nav) {
                if (strcmp(tag, "a") == 0 && in_a) {
                    in_a = 0;
                    nr_str_trim(&a_buf);
                    if (a_buf.data && a_buf.len > 0) {
                        if (in_p || in_li) {
                            nr_str_trim(&buf);
                            if (buf.len > 0 && buf.data[buf.len - 1] == ':') {
                                nr_flush_block_text(d, in_li ? NR_BLK_BULLET : NR_BLK_TEXT, &buf, NULL);
                                nr_flush_block_text(d, NR_BLK_LINK, &a_buf, cur_href);
                            } else if (buf.len == 0) {
                                nr_flush_block_text(d, NR_BLK_LINK, &a_buf, cur_href);
                            } else {
                                nr_str_putc(&buf, ' ');
                                nr_str_put_text(&buf, a_buf.data, a_buf.len);
                                nr_flush_block_text(d, NR_BLK_LINK, &buf, cur_href);
                            }
                        } else {
                            nr_flush_block_text(d, NR_BLK_LINK, &a_buf, cur_href);
                        }
                    }
                    cur_href[0] = '\0';
                } else if (strcmp(tag, "h2") == 0 && in_h2) {
                    in_h2 = 0;
                    nr_flush_block_text(d, NR_BLK_H2, &buf, NULL);
                } else if (strcmp(tag, "h3") == 0 && in_h3) {
                    in_h3 = 0;
                    nr_flush_block_text(d, NR_BLK_H3, &buf, NULL);
                } else if (strcmp(tag, "p") == 0 && in_p) {
                    nr_block_kind_t k = in_p_meta ? NR_BLK_META : NR_BLK_TEXT;
                    in_p = 0;
                    in_p_meta = 0;
                    nr_flush_block_text(d, k, &buf, NULL);
                } else if (strcmp(tag, "li") == 0 && in_li) {
                    in_li = 0;
                    nr_flush_block_text(d, NR_BLK_BULLET, &buf, NULL);
                } else if ((strcmp(tag, "th") == 0 || strcmp(tag, "td") == 0) && in_cell) {
                    in_cell = 0;
                    nr_str_trim(&cell_buf);
                    if (cur_row && cur_row->cell_count < NR_MAX_CELLS) {
                        cur_row->cells[cur_row->cell_count++] =
                            nr_utf8_to_wide_n(cell_buf.data ? cell_buf.data : "", cell_buf.len);
                    }
                } else if (strcmp(tag, "tr") == 0 && in_tr) {
                    in_tr = 0;
                    if (cur_row && tr_is_hdr) cur_row->kind = NR_BLK_ROW_HDR;
                    cur_row = NULL;
                } else if (strcmp(tag, "thead") == 0) {
                    tr_is_hdr = 0;
                }
            }
        }
    }

    if (in_card) {
        nr_doc_add_block(d, NR_BLK_CARD_END);
    }

    nr_str_free(&buf);
    nr_str_free(&cell_buf);
    nr_str_free(&tmp_buf);
    nr_str_free(&a_buf);

    if (!d->page_title[0]) wcsncpy(d->page_title, L"News", 127);
    return d;
}

static nr_doc_t *nr_make_message_doc(const char *url, const wchar_t *title, const wchar_t *body, int is_error) {
    nr_doc_t *d = nr_doc_new(url);
    if (!d) return NULL;
    d->is_error = is_error;
    wcsncpy(d->page_title, title, 127);
    nr_doc_add_card(d, is_error);
    nr_doc_add_block(d, NR_BLK_CARD_START);
    nr_block_t *h = nr_doc_add_block(d, NR_BLK_H2);
    if (h) h->text = nr_wdup(title);
    nr_block_t *b = nr_doc_add_block(d, NR_BLK_TEXT);
    if (b) b->text = nr_wdup(body);
    nr_doc_add_block(d, NR_BLK_CARD_END);
    return d;
}

/* ---------- WinHTTP Fetch ---------- */

static DWORD WINAPI nr_fetch_thread(LPVOID param) {
    nr_fetch_result_t *r = (nr_fetch_result_t *)param;
    wchar_t *wurl = nr_utf8_to_wide_n(r->url, strlen(r->url));
    if (!wurl) {
        wcsncpy(r->err_msg, L"Out of memory.", 255);
        goto done;
    }

    URL_COMPONENTS uc;
    wchar_t host[256] = { 0 };
    wchar_t path[1024] = { 0 };
    wchar_t extra[512] = { 0 };
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 1024;
    uc.lpszExtraInfo = extra;
    uc.dwExtraInfoLength = 512;

    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) {
        wcsncpy(r->err_msg, L"Invalid server URL.", 255);
        goto done;
    }

    wchar_t target[1600];
    _snwprintf(target, 1600, L"%s%s", path[0] ? path : L"/", extra);
    target[1599] = L'\0';

    HINTERNET hSession = WinHttpOpen(L"WFWindows-NewsReader/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        wcsncpy(r->err_msg, L"Failed to initialize HTTP client.", 255);
        goto done;
    }
    WinHttpSetTimeouts(hSession, 8000, 8000, 10000, 15000);

    HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        wcsncpy(r->err_msg, L"Could not connect to the server.", 255);
        goto done;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", target, NULL,
                                            WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        wcsncpy(r->err_msg, L"Could not create HTTP request.", 255);
        goto done;
    }

    BOOL ok = WinHttpSendRequest(hRequest,
                                 L"Accept: text/html\r\n",
                                 (DWORD)-1,
                                 WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(hRequest, NULL);
    if (!ok) {
        DWORD err = GetLastError();
        _snwprintf(r->err_msg, 255, L"Failed to reach the server (error %lu).", err);
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        goto done;
    }

    DWORD status = 0;
    DWORD ssize = sizeof(status);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &ssize, WINHTTP_NO_HEADER_INDEX);
    r->status_code = status;

    size_t cap = 32768;
    size_t len = 0;
    char *buf = (char *)malloc(cap);
    if (buf) {
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(hRequest, &avail) || avail == 0) break;
            if (len + avail >= NR_MAX_HTML_BYTES) break;
            if (len + avail + 1 > cap) {
                while (cap < len + avail + 1) cap *= 2;
                char *nb = (char *)realloc(buf, cap);
                if (!nb) break;
                buf = nb;
            }
            DWORD read = 0;
            if (!WinHttpReadData(hRequest, buf + len, avail, &read) || read == 0) break;
            len += read;
        }
        buf[len] = '\0';
        r->html = buf;
        r->html_len = len;
        r->ok = (status >= 200 && status < 300 && len > 0);
    }

    if (!r->ok && !r->err_msg[0]) {
        if (status == 404) {
            wcsncpy(r->err_msg, L"This server does not provide a news/info page at this address (HTTP 404).", 255);
        } else {
            _snwprintf(r->err_msg, 255, L"Server returned HTTP %lu.", status);
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

done:
    free(wurl);
    if (!IsWindow(r->hwnd) || !PostMessageW(r->hwnd, NR_WM_LOADED, 0, (LPARAM)r)) {
        free(r->html);
        free(r);
    }
    return 0;
}

/* ---------- Layout & Rendering ---------- */

static void nr_make_fonts(nr_state_t *st) {
    int d = st->dpi;
    st->f_server    = CreateFontW(-nr_sc(11, d), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    st->f_title     = CreateFontW(-nr_sc(20, d), 0, 0, 0, FW_BOLD,     0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    st->f_h2        = CreateFontW(-nr_sc(16, d), 0, 0, 0, FW_BOLD,     0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    st->f_h3        = CreateFontW(-nr_sc(13, d), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    st->f_body      = CreateFontW(-nr_sc(13, d), 0, 0, 0, FW_NORMAL,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    st->f_body_bold = CreateFontW(-nr_sc(13, d), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    st->f_meta      = CreateFontW(-nr_sc(11, d), 0, 0, 0, FW_NORMAL,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    st->f_ui        = CreateFontW(-nr_sc(12, d), 0, 0, 0, FW_NORMAL,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    st->f_ui_bold   = CreateFontW(-nr_sc(12, d), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
}

static void nr_free_fonts(nr_state_t *st) {
    HFONT *fonts[] = {
        &st->f_server, &st->f_title, &st->f_h2, &st->f_h3,
        &st->f_body, &st->f_body_bold, &st->f_meta, &st->f_ui, &st->f_ui_bold
    };
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); i++) {
        if (*fonts[i]) { DeleteObject(*fonts[i]); *fonts[i] = NULL; }
    }
}

static void nr_fill_round_rect(HDC hdc, const RECT *rc, int rad, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ obr = SelectObject(hdc, br);
    HGDIOBJ open = SelectObject(hdc, pen);
    RoundRect(hdc, rc->left, rc->top, rc->right, rc->bottom, rad, rad);
    SelectObject(hdc, obr);
    SelectObject(hdc, open);
    DeleteObject(br);
    DeleteObject(pen);
}

static void nr_update_scrollbar(nr_state_t *st) {
    int view_h = st->client_h - st->content_top;
    if (view_h < 1) view_h = 1;
    int max_scroll = st->content_h - view_h;
    if (max_scroll < 0) max_scroll = 0;
    if (st->scroll_y > max_scroll) st->scroll_y = max_scroll;
    if (st->scroll_y < 0) st->scroll_y = 0;

    SCROLLINFO si;
    memset(&si, 0, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0;
    si.nMax = st->content_h > 0 ? st->content_h : 0;
    si.nPage = (UINT)view_h;
    si.nPos = st->scroll_y;
    SetScrollInfo(st->hwnd, SB_VERT, &si, TRUE);
}

static void nr_measure_layout(nr_state_t *st) {
    HDC hdc = GetDC(st->hwnd);
    if (!hdc) return;
    int d = st->dpi;
    int w = st->client_w;
    int pad_x = nr_sc(18, d);
    int card_pad_x = nr_sc(16, d);
    int card_pad_y = nr_sc(14, d);
    int card_gap = nr_sc(12, d);

    /* Toolbar buttons (top right): < Back | Refresh | Browser | X */
    HGDIOBJ old_font = SelectObject(hdc, st->f_ui_bold);
    const wchar_t *blabels[4] = { L"< Back", L"Refresh", L"Browser", L"\x00D7" };
    int bx = w - nr_sc(14, d);
    int by = nr_sc(14, d);
    int bh = nr_sc(28, d);
    for (int i = 3; i >= 0; i--) {
        int bw;
        if (i == 3) {
            bw = nr_sc(30, d);
        } else {
            SIZE sz = { 0, 0 };
            GetTextExtentPoint32W(hdc, blabels[i], (int)wcslen(blabels[i]), &sz);
            bw = sz.cx + nr_sc(18, d);
        }
        bx -= bw;
        st->btns[i].id = i;
        wcsncpy(st->btns[i].label, blabels[i], 31);
        st->btns[i].rc.left = bx;
        st->btns[i].rc.top = by;
        st->btns[i].rc.right = bx + bw;
        st->btns[i].rc.bottom = by + bh;
        st->btns[i].enabled = (i == 0) ? (st->history_len > 1) : 1;
        bx -= nr_sc(6, d);
    }

    int has_nav = (st->doc && st->doc->nav_count > 0);
    st->header_h = has_nav ? nr_sc(94, d) : nr_sc(60, d);
    st->content_top = st->header_h;

    if (has_nav) {
        int tx = pad_x;
        int ty = nr_sc(56, d);
        int th = nr_sc(28, d);
        for (int i = 0; i < st->doc->nav_count; i++) {
            nr_nav_item_t *it = &st->doc->nav[i];
            SIZE sz = { 0, 0 };
            GetTextExtentPoint32W(hdc, it->label, (int)wcslen(it->label), &sz);
            int tw = sz.cx + nr_sc(16, d);
            it->rc.left = tx;
            it->rc.top = ty;
            it->rc.right = tx + tw;
            it->rc.bottom = ty + th;
            tx += tw + nr_sc(5, d);
        }
    }

    int y = nr_sc(14, d);
    int card_x = pad_x;
    int card_w = w - pad_x * 2;
    if (card_w < nr_sc(180, d)) card_w = nr_sc(180, d);
    int inner_x = card_x + card_pad_x;
    int inner_w = card_w - card_pad_x * 2;
    if (inner_w < nr_sc(100, d)) inner_w = nr_sc(100, d);

    st->has_pager_bar = 0;

    if (st->doc) {
        for (int i = 0; i < st->doc->block_count; i++) {
            nr_block_t *b = &st->doc->blocks[i];
            if (b->kind == NR_BLK_CARD_START) {
                if (b->card_idx >= 0 && b->card_idx < st->doc->card_count) {
                    st->doc->cards[b->card_idx].rc.left = card_x;
                    st->doc->cards[b->card_idx].rc.right = card_x + card_w;
                    st->doc->cards[b->card_idx].rc.top = y;
                }
                y += card_pad_y;
                continue;
            }
            if (b->kind == NR_BLK_CARD_END) {
                y += card_pad_y - nr_sc(4, d);
                if (b->card_idx >= 0 && b->card_idx < st->doc->card_count) {
                    st->doc->cards[b->card_idx].rc.bottom = y;
                }
                y += card_gap;
                continue;
            }

            if (b->kind == NR_BLK_ROW || b->kind == NR_BLK_ROW_HDR) {
                SelectObject(hdc, b->kind == NR_BLK_ROW_HDR ? st->f_body_bold : st->f_body);
                int max_h = nr_sc(22, d);
                int cols = b->cell_count > 0 ? b->cell_count : 1;
                int c0_w = (cols >= 4) ? (inner_w * 46 / 100) : (inner_w / cols);
                int other_w = (cols > 1) ? ((inner_w - c0_w) / (cols - 1)) : inner_w;
                for (int c = 0; c < b->cell_count; c++) {
                    if (!b->cells[c] || !b->cells[c][0]) continue;
                    int cw = (c == 0) ? c0_w : other_w;
                    RECT mrc = { 0, 0, cw - nr_sc(8, d), 0 };
                    DrawTextW(hdc, b->cells[c], -1, &mrc, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
                    if (mrc.bottom + nr_sc(8, d) > max_h) max_h = mrc.bottom + nr_sc(8, d);
                }
                b->rc.left = inner_x;
                b->rc.right = inner_x + inner_w;
                b->rc.top = y;
                b->rc.bottom = y + max_h;
                y += max_h;
                continue;
            }

            const wchar_t *txt = b->text ? b->text : L"";
            int x_off = inner_x;
            int w_use = inner_w;
            int gap_after = nr_sc(8, d);
            switch (b->kind) {
                case NR_BLK_H2:
                    SelectObject(hdc, st->f_h2);
                    gap_after = nr_sc(6, d);
                    break;
                case NR_BLK_H3:
                    SelectObject(hdc, st->f_h3);
                    y += nr_sc(6, d);
                    gap_after = nr_sc(4, d);
                    break;
                case NR_BLK_META:
                    SelectObject(hdc, st->f_meta);
                    gap_after = nr_sc(10, d);
                    break;
                case NR_BLK_BULLET:
                    SelectObject(hdc, st->f_body);
                    x_off += nr_sc(16, d);
                    w_use -= nr_sc(16, d);
                    gap_after = nr_sc(3, d);
                    break;
                case NR_BLK_LINK:
                    SelectObject(hdc, st->f_body_bold);
                    gap_after = nr_sc(6, d);
                    break;
                default:
                    SelectObject(hdc, st->f_body);
                    break;
            }
            RECT mrc = { 0, 0, w_use, 0 };
            DrawTextW(hdc, txt, -1, &mrc, DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
            b->rc.left = x_off;
            b->rc.right = x_off + (b->kind == NR_BLK_LINK ? min(w_use, mrc.right + nr_sc(4, d)) : w_use);
            b->rc.top = y;
            b->rc.bottom = y + mrc.bottom;
            y += mrc.bottom + gap_after;
        }

        if (st->doc->has_newer || st->doc->has_older || st->doc->pager_label[0]) {
            st->has_pager_bar = 1;
            st->pager_bar_y = y;
            int bh_p = nr_sc(32, d);
            if (st->doc->has_newer) {
                st->pager_rc[0].left = card_x;
                st->pager_rc[0].top = y;
                st->pager_rc[0].right = card_x + nr_sc(96, d);
                st->pager_rc[0].bottom = y + bh_p;
            } else {
                memset(&st->pager_rc[0], 0, sizeof(RECT));
            }
            if (st->doc->has_older) {
                st->pager_rc[1].right = card_x + card_w;
                st->pager_rc[1].left = card_x + card_w - nr_sc(96, d);
                st->pager_rc[1].top = y;
                st->pager_rc[1].bottom = y + bh_p;
            } else {
                memset(&st->pager_rc[1], 0, sizeof(RECT));
            }
            st->pager_label_rc.left = card_x + nr_sc(104, d);
            st->pager_label_rc.right = card_x + card_w - nr_sc(104, d);
            st->pager_label_rc.top = y;
            st->pager_label_rc.bottom = y + bh_p;
            y += bh_p + nr_sc(20, d);
        } else {
            y += nr_sc(8, d);
        }
    }

    st->content_h = y;
    SelectObject(hdc, old_font);
    ReleaseDC(st->hwnd, hdc);
    nr_update_scrollbar(st);
}

static void nr_paint(nr_state_t *st, HDC win_hdc) {
    int w = st->client_w;
    int h = st->client_h;
    if (w <= 0 || h <= 0) return;

    HDC hdc = CreateCompatibleDC(win_hdc);
    HBITMAP bmp = CreateCompatibleBitmap(win_hdc, w, h);
    HGDIOBJ obmp = SelectObject(hdc, bmp);

    int d = st->dpi;
    RECT full = { 0, 0, w, h };
    HBRUSH bg_br = CreateSolidBrush(NR_CLR_BG);
    FillRect(hdc, &full, bg_br);
    DeleteObject(bg_br);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ ofont = SelectObject(hdc, st->f_body);

    /* Scrollable content region */
    int saved_dc = SaveDC(hdc);
    IntersectClipRect(hdc, 0, st->content_top, w, h);
    int off_y = st->content_top - st->scroll_y;

    if (st->doc) {
        for (int i = 0; i < st->doc->card_count; i++) {
            RECT rc = st->doc->cards[i].rc;
            OffsetRect(&rc, 0, off_y);
            if (rc.bottom < st->content_top || rc.top > h) continue;
            nr_fill_round_rect(hdc, &rc, nr_sc(10, d),
                               st->doc->cards[i].is_error ? NR_CLR_ERROR_BG : NR_CLR_CARD,
                               st->doc->cards[i].is_error ? NR_CLR_ERROR_BDR : NR_CLR_CARD_BDR);
        }

        for (int i = 0; i < st->doc->block_count; i++) {
            nr_block_t *b = &st->doc->blocks[i];
            if (b->kind == NR_BLK_CARD_START || b->kind == NR_BLK_CARD_END) continue;
            RECT rc = b->rc;
            OffsetRect(&rc, 0, off_y);
            if (rc.bottom < st->content_top || rc.top > h) continue;

            if (b->kind == NR_BLK_ROW || b->kind == NR_BLK_ROW_HDR) {
                if (b->kind == NR_BLK_ROW_HDR || (i % 2 == 0)) {
                    HBRUSH sbr = CreateSolidBrush(b->kind == NR_BLK_ROW_HDR ? NR_CLR_HEADER : NR_CLR_STRIPE);
                    FillRect(hdc, &rc, sbr);
                    DeleteObject(sbr);
                }
                HPEN lpen = CreatePen(PS_SOLID, 1, NR_CLR_CARD_BDR);
                HGDIOBJ open = SelectObject(hdc, lpen);
                MoveToEx(hdc, rc.left, rc.bottom - 1, NULL);
                LineTo(hdc, rc.right, rc.bottom - 1);
                SelectObject(hdc, open);
                DeleteObject(lpen);

                SelectObject(hdc, b->kind == NR_BLK_ROW_HDR ? st->f_body_bold : st->f_body);
                SetTextColor(hdc, NR_CLR_TEXT);
                int cols = b->cell_count > 0 ? b->cell_count : 1;
                int row_w = rc.right - rc.left;
                int c0_w = (cols >= 4) ? (row_w * 46 / 100) : (row_w / cols);
                int other_w = (cols > 1) ? ((row_w - c0_w) / (cols - 1)) : row_w;
                int cx = rc.left;
                for (int c = 0; c < b->cell_count; c++) {
                    int cw = (c == 0) ? c0_w : other_w;
                    RECT crc = { cx + nr_sc(4, d), rc.top + nr_sc(4, d), cx + cw - nr_sc(4, d), rc.bottom };
                    if (b->cells[c]) {
                        DrawTextW(hdc, b->cells[c], -1, &crc, DT_WORDBREAK | DT_NOPREFIX);
                    }
                    cx += cw;
                }
                continue;
            }

            if (b->kind == NR_BLK_BULLET) {
                SelectObject(hdc, st->f_body);
                SetTextColor(hdc, NR_CLR_ACCENT);
                RECT dot = { rc.left - nr_sc(12, d), rc.top, rc.left, rc.bottom };
                DrawTextW(hdc, L"\x2022", -1, &dot, DT_SINGLELINE | DT_NOPREFIX);
                SetTextColor(hdc, NR_CLR_TEXT);
            } else if (b->kind == NR_BLK_H2) {
                SelectObject(hdc, st->f_h2);
                SetTextColor(hdc, st->doc->is_error ? NR_CLR_ERROR_TEXT : NR_CLR_TEXT);
            } else if (b->kind == NR_BLK_H3) {
                SelectObject(hdc, st->f_h3);
                SetTextColor(hdc, NR_CLR_TEXT);
            } else if (b->kind == NR_BLK_META) {
                SelectObject(hdc, st->f_meta);
                SetTextColor(hdc, NR_CLR_MUTED);
            } else if (b->kind == NR_BLK_LINK) {
                SelectObject(hdc, st->f_body_bold);
                SetTextColor(hdc, i == st->hover_link ? RGB(17, 74, 145) : NR_CLR_ACCENT);
            } else {
                SelectObject(hdc, st->f_body);
                SetTextColor(hdc, st->doc->is_error ? NR_CLR_ERROR_TEXT : NR_CLR_TEXT);
            }

            if (b->text) {
                DrawTextW(hdc, b->text, -1, &rc, DT_WORDBREAK | DT_NOPREFIX);
            }
            if (b->kind == NR_BLK_LINK && i == st->hover_link) {
                HPEN upen = CreatePen(PS_SOLID, 1, RGB(17, 74, 145));
                HGDIOBJ open = SelectObject(hdc, upen);
                MoveToEx(hdc, rc.left, rc.bottom - 1, NULL);
                LineTo(hdc, rc.right, rc.bottom - 1);
                SelectObject(hdc, open);
                DeleteObject(upen);
            }
        }

        if (st->has_pager_bar) {
            SelectObject(hdc, st->f_ui_bold);
            for (int p = 0; p < 2; p++) {
                if ((p == 0 && !st->doc->has_newer) || (p == 1 && !st->doc->has_older)) continue;
                RECT prc = st->pager_rc[p];
                OffsetRect(&prc, 0, off_y);
                nr_fill_round_rect(hdc, &prc, nr_sc(6, d),
                                   st->hover_pager == p ? NR_CLR_ACCENT_SOFT : NR_CLR_CARD,
                                   st->hover_pager == p ? NR_CLR_ACCENT : NR_CLR_CARD_BDR);
                SetTextColor(hdc, st->hover_pager == p ? NR_CLR_ACCENT : NR_CLR_TEXT);
                DrawTextW(hdc, st->doc->pager[p].label, -1, &prc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            if (st->doc->pager_label[0]) {
                RECT lrc = st->pager_label_rc;
                OffsetRect(&lrc, 0, off_y);
                SelectObject(hdc, st->f_meta);
                SetTextColor(hdc, NR_CLR_MUTED);
                DrawTextW(hdc, st->doc->pager_label, -1, &lrc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        }
    }

    RestoreDC(hdc, saved_dc);

    /* Fixed header bar */
    RECT hdr = { 0, 0, w, st->header_h };
    HBRUSH hbr = CreateSolidBrush(NR_CLR_HEADER);
    FillRect(hdc, &hdr, hbr);
    DeleteObject(hbr);

    HPEN bpen = CreatePen(PS_SOLID, 1, NR_CLR_BORDER);
    HGDIOBJ open = SelectObject(hdc, bpen);
    MoveToEx(hdc, 0, st->header_h - 1, NULL);
    LineTo(hdc, w, st->header_h - 1);
    SelectObject(hdc, open);
    DeleteObject(bpen);

    int pad_x = nr_sc(18, d);
    const wchar_t *srv = (st->doc && st->doc->server_name[0]) ? st->doc->server_name : L"World Flipper";
    const wchar_t *ttl = (st->doc && st->doc->page_title[0]) ? st->doc->page_title : (st->loading ? L"Loading..." : L"News");

    SelectObject(hdc, st->f_server);
    SetTextColor(hdc, NR_CLR_MUTED);
    RECT srv_rc = { pad_x, nr_sc(9, d), st->btns[0].rc.left - nr_sc(10, d), nr_sc(24, d) };
    DrawTextW(hdc, srv, -1, &srv_rc, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(hdc, st->f_title);
    SetTextColor(hdc, NR_CLR_TEXT);
    RECT ttl_rc = { pad_x, nr_sc(23, d), st->btns[0].rc.left - nr_sc(10, d), nr_sc(50, d) };
    DrawTextW(hdc, ttl, -1, &ttl_rc, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    /* Header buttons (< Back, Refresh, Browser, X) */
    for (int i = 0; i < 4; i++) {
        COLORREF fill = NR_CLR_CARD;
        COLORREF bdr = NR_CLR_CARD_BDR;
        COLORREF tc = st->btns[i].enabled ? NR_CLR_TEXT : NR_CLR_MUTED;
        if (i == 3) {
            SelectObject(hdc, st->f_h2);
            if (i == st->hover_btn) {
                fill = NR_CLR_CLOSE_BG;
                bdr = NR_CLR_CLOSE_BDR;
                tc = NR_CLR_CLOSE_TEXT;
            }
        } else {
            SelectObject(hdc, st->f_ui_bold);
            if (st->btns[i].enabled && i == st->hover_btn) {
                fill = NR_CLR_ACCENT_SOFT;
                bdr = NR_CLR_ACCENT;
                tc = NR_CLR_ACCENT;
            }
        }
        nr_fill_round_rect(hdc, &st->btns[i].rc, nr_sc(6, d), fill, bdr);
        SetTextColor(hdc, tc);
        DrawTextW(hdc, st->btns[i].label, -1, &st->btns[i].rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    /* Navigation tabs */
    if (st->doc && st->doc->nav_count > 0) {
        SelectObject(hdc, st->f_ui_bold);
        for (int i = 0; i < st->doc->nav_count; i++) {
            nr_nav_item_t *it = &st->doc->nav[i];
            if (it->active) {
                nr_fill_round_rect(hdc, &it->rc, nr_sc(6, d), NR_CLR_ACCENT, NR_CLR_ACCENT);
                SetTextColor(hdc, RGB(255, 255, 255));
            } else if (i == st->hover_nav) {
                nr_fill_round_rect(hdc, &it->rc, nr_sc(6, d), NR_CLR_HOVER, NR_CLR_CARD_BDR);
                SetTextColor(hdc, NR_CLR_TEXT);
            } else {
                SetTextColor(hdc, NR_CLR_MUTED);
            }
            DrawTextW(hdc, it->label, -1, &it->rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    /* Crisp outer frame border so the overlay stands out cleanly over the game */
    HPEN fpen = CreatePen(PS_SOLID, 2, NR_CLR_BORDER);
    HGDIOBJ ofpen = SelectObject(hdc, fpen);
    HGDIOBJ ofbr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, 0, 0, w, h);
    SelectObject(hdc, ofbr);
    SelectObject(hdc, ofpen);
    DeleteObject(fpen);

    SelectObject(hdc, ofont);
    BitBlt(win_hdc, 0, 0, w, h, hdc, 0, 0, SRCCOPY);
    SelectObject(hdc, obmp);
    DeleteObject(bmp);
    DeleteDC(hdc);
}

/* ---------- Overlay Geometry & Sibling Clipping ---------- */

static void nr_position_overlay(nr_state_t *st, int force) {
    if (!st || !st->parent || !IsWindow(st->parent)) return;
    RECT prc;
    if (!GetClientRect(st->parent, &prc)) return;
    int pw = prc.right - prc.left;
    int ph = prc.bottom - prc.top;
    if (pw < 100 || ph < 100) return;
    if (!force && pw == st->last_pw && ph == st->last_ph) return;
    st->last_pw = pw;
    st->last_ph = ph;

    int d = st->dpi;
    int margin_x = nr_sc(28, d);
    int margin_y = nr_sc(28, d);
    int ww = min(nr_sc(760, d), pw - margin_x * 2);
    int wh = min(nr_sc(660, d), ph - margin_y * 2);
    if (ww < nr_sc(320, d)) ww = min(pw - 8, nr_sc(320, d));
    if (wh < nr_sc(280, d)) wh = min(ph - 8, nr_sc(280, d));
    int wx = (pw - ww) / 2;
    int wy = (ph - wh) / 2;
    if (wx < 0) wx = 0;
    if (wy < 0) wy = 0;

    SetWindowPos(st->hwnd, HWND_TOP, wx, wy, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static BOOL CALLBACK nr_clip_sibling_cb(HWND child, LPARAM lp) {
    HWND self = (HWND)lp;
    if (child == self) return TRUE;
    LONG_PTR s = GetWindowLongPtrW(child, GWL_STYLE);
    if (!(s & WS_CLIPSIBLINGS)) {
        SetWindowLongPtrW(child, GWL_STYLE, s | WS_CLIPSIBLINGS);
    }
    return TRUE;
}

static void nr_prepare_parent_clipping(HWND parent, HWND overlay) {
    if (!parent || !IsWindow(parent)) return;
    LONG_PTR ps = GetWindowLongPtrW(parent, GWL_STYLE);
    if (!(ps & WS_CLIPCHILDREN)) {
        SetWindowLongPtrW(parent, GWL_STYLE, ps | WS_CLIPCHILDREN);
    }
    EnumChildWindows(parent, nr_clip_sibling_cb, (LPARAM)overlay);
}

/* ---------- Navigation & Window Procedure ---------- */

static void nr_start_navigation(nr_state_t *st, const char *url, int push_history) {
    if (!url || !nr_is_http_url(url)) return;
    if (push_history) {
        if (st->history_len == 0 || _stricmp(st->history[st->history_len - 1], url) != 0) {
            if (st->history_len < NR_MAX_HISTORY) {
                nr_copy_str(st->history[st->history_len++], sizeof(st->history[0]), url);
            } else {
                memmove(st->history[0], st->history[1], (NR_MAX_HISTORY - 1) * sizeof(st->history[0]));
                nr_copy_str(st->history[NR_MAX_HISTORY - 1], sizeof(st->history[0]), url);
            }
        }
    }
    nr_copy_str(st->current_url, sizeof(st->current_url), url);
    st->loading = 1;
    st->scroll_y = 0;
    st->hover_link = -1;
    st->hover_pager = -1;

    nr_nav_item_t saved_nav[NR_MAX_NAV_ITEMS];
    int saved_nav_count = 0;
    wchar_t saved_server[128] = L"";
    if (st->doc && st->doc->nav_count > 0 && nr_same_origin(st->doc->origin, url)) {
        saved_nav_count = st->doc->nav_count;
        memcpy(saved_nav, st->doc->nav, (size_t)saved_nav_count * sizeof(nr_nav_item_t));
        for (int i = 0; i < saved_nav_count; i++) {
            saved_nav[i].active = nr_url_matches_tab(url, saved_nav[i].url);
        }
        wcsncpy(saved_server, st->doc->server_name, 127);
    }

    nr_doc_free(st->doc);
    st->doc = nr_make_message_doc(url, L"Loading...", L"Fetching page from the server...", 0);
    if (st->doc && saved_nav_count > 0) {
        st->doc->nav_count = saved_nav_count;
        memcpy(st->doc->nav, saved_nav, (size_t)saved_nav_count * sizeof(nr_nav_item_t));
        wcsncpy(st->doc->server_name, saved_server, 127);
    }
    nr_measure_layout(st);
    InvalidateRect(st->hwnd, NULL, FALSE);

    nr_fetch_result_t *req = (nr_fetch_result_t *)calloc(1, sizeof(nr_fetch_result_t));
    if (!req) return;
    req->req_id = ++st->req_seq;
    req->hwnd = st->hwnd;
    nr_copy_str(req->url, sizeof(req->url), url);

    HANDLE th = CreateThread(NULL, 0, nr_fetch_thread, req, 0, NULL);
    if (th) CloseHandle(th);
    else free(req);
}

static void nr_hit_test(nr_state_t *st, int mx, int my, int *out_btn, int *out_nav, int *out_pager, int *out_link) {
    *out_btn = -1; *out_nav = -1; *out_pager = -1; *out_link = -1;
    POINT pt = { mx, my };
    for (int i = 0; i < 4; i++) {
        if (st->btns[i].enabled && PtInRect(&st->btns[i].rc, pt)) {
            *out_btn = i;
            return;
        }
    }
    if (st->doc) {
        for (int i = 0; i < st->doc->nav_count; i++) {
            if (PtInRect(&st->doc->nav[i].rc, pt)) {
                *out_nav = i;
                return;
            }
        }
    }
    if (my < st->content_top || !st->doc) return;
    POINT dpt = { mx, my - st->content_top + st->scroll_y };
    if (st->has_pager_bar) {
        for (int p = 0; p < 2; p++) {
            if (((p == 0 && st->doc->has_newer) || (p == 1 && st->doc->has_older)) &&
                PtInRect(&st->pager_rc[p], dpt)) {
                *out_pager = p;
                return;
            }
        }
    }
    for (int i = 0; i < st->doc->block_count; i++) {
        if (st->doc->blocks[i].kind == NR_BLK_LINK && st->doc->blocks[i].href &&
            PtInRect(&st->doc->blocks[i].rc, dpt)) {
            *out_link = i;
            return;
        }
    }
}

static LRESULT CALLBACK nr_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    nr_state_t *st = (nr_state_t *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_NCCREATE: {
            CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
            st = (nr_state_t *)cs->lpCreateParams;
            st->hwnd = hwnd;
            st->hover_btn = -1;
            st->hover_nav = -1;
            st->hover_pager = -1;
            st->hover_link = -1;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            return TRUE;
        }
        case WM_CREATE: {
            st->dpi = nr_get_dpi(hwnd);
            nr_make_fonts(st);
            RECT rc;
            GetClientRect(hwnd, &rc);
            st->client_w = rc.right - rc.left;
            st->client_h = rc.bottom - rc.top;
            nr_measure_layout(st);
            SetTimer(hwnd, NR_TIMER_SYNC, 250, NULL);
            return 0;
        }
        case WM_TIMER: {
            if (wp == NR_TIMER_SYNC && st) {
                if (!st->parent || !IsWindow(st->parent)) {
                    DestroyWindow(hwnd);
                    return 0;
                }
                nr_position_overlay(st, 0);
                /* Keep overlay above Stage3D sibling if game re-ordered children */
                SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_SIZE: {
            if (!st) break;
            st->client_w = LOWORD(lp);
            st->client_h = HIWORD(lp);
            nr_measure_layout(st);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (st) nr_paint(st, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!st) break;
            int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
            int hb, hn, hp, hl;
            nr_hit_test(st, mx, my, &hb, &hn, &hp, &hl);
            if (hb != st->hover_btn || hn != st->hover_nav || hp != st->hover_pager || hl != st->hover_link) {
                st->hover_btn = hb;
                st->hover_nav = hn;
                st->hover_pager = hp;
                st->hover_link = hl;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }
        case WM_SETCURSOR: {
            if (st && LOWORD(lp) == HTCLIENT) {
                if (st->hover_btn >= 0 || st->hover_nav >= 0 || st->hover_pager >= 0 || st->hover_link >= 0) {
                    SetCursor(LoadCursor(NULL, IDC_HAND));
                    return TRUE;
                }
            }
            break;
        }
        case WM_MOUSEACTIVATE:
            /* Keep keyboard/window activation on the parent game window */
            return MA_NOACTIVATE;
        case WM_LBUTTONDOWN: {
            if (!st) break;
            int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
            int hb, hn, hp, hl;
            nr_hit_test(st, mx, my, &hb, &hn, &hp, &hl);
            if (hb == 3) {
                DestroyWindow(hwnd);
                return 0;
            } else if (hb == 0 && st->history_len > 1) {
                st->history_len--;
                nr_start_navigation(st, st->history[st->history_len - 1], 0);
            } else if (hb == 1 && st->current_url[0]) {
                nr_start_navigation(st, st->current_url, 0);
            } else if (hb == 2 && st->current_url[0]) {
                nr_open_external_browser(st->current_url);
            } else if (hn >= 0 && st->doc) {
                nr_start_navigation(st, st->doc->nav[hn].url, 1);
            } else if (hp >= 0 && st->doc) {
                nr_start_navigation(st, st->doc->pager[hp].url, 1);
            } else if (hl >= 0 && st->doc && st->doc->blocks[hl].href) {
                const char *href = st->doc->blocks[hl].href;
                if (nr_same_origin(st->doc->origin, href)) {
                    nr_start_navigation(st, href, 1);
                } else {
                    nr_open_external_browser(href);
                }
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (!st) break;
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int step = nr_sc(64, st->dpi);
            st->scroll_y -= (delta * step) / WHEEL_DELTA;
            nr_update_scrollbar(st);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case WM_VSCROLL: {
            if (!st) break;
            SCROLLINFO si;
            memset(&si, 0, sizeof(si));
            si.cbSize = sizeof(si);
            si.fMask = SIF_ALL;
            GetScrollInfo(hwnd, SB_VERT, &si);
            int pos = st->scroll_y;
            switch (LOWORD(wp)) {
                case SB_LINEUP:      pos -= nr_sc(36, st->dpi); break;
                case SB_LINEDOWN:    pos += nr_sc(36, st->dpi); break;
                case SB_PAGEUP:      pos -= (int)si.nPage - nr_sc(40, st->dpi); break;
                case SB_PAGEDOWN:    pos += (int)si.nPage - nr_sc(40, st->dpi); break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: pos = si.nTrackPos; break;
                default: break;
            }
            st->scroll_y = pos;
            nr_update_scrollbar(st);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            } else if (wp == VK_BACK && st && st->history_len > 1) {
                st->history_len--;
                nr_start_navigation(st, st->history[st->history_len - 1], 0);
                return 0;
            } else if (wp == VK_F5 && st && st->current_url[0]) {
                nr_start_navigation(st, st->current_url, 0);
                return 0;
            }
            break;
        case NR_WM_LOADED: {
            nr_fetch_result_t *r = (nr_fetch_result_t *)lp;
            if (st && r && r->req_id == st->req_seq) {
                st->loading = 0;
                nr_doc_free(st->doc);
                if (r->ok && r->html) {
                    st->doc = nr_parse_html(r->url, r->html, r->html_len);
                } else {
                    st->doc = nr_make_message_doc(r->url, L"Could not load page",
                                                    r->err_msg[0] ? r->err_msg : L"Unexpected error.", 1);
                }
                nr_measure_layout(st);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            if (r) {
                free(r->html);
                free(r);
            }
            return 0;
        }
        case WM_DESTROY: {
            KillTimer(hwnd, NR_TIMER_SYNC);
            if (g_nr_hwnd == hwnd) g_nr_hwnd = NULL;
            if (st) {
                nr_doc_free(st->doc);
                st->doc = NULL;
                nr_free_fonts(st);
                free(st);
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            }
            /* Note: intentionally NO PostQuitMessage(0) — we share the game's UI thread */
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

typedef struct {
    HWND hwnd;
    DWORD pid;
} nr_find_wnd_t;

static BOOL CALLBACK nr_find_owner_cb(HWND hwnd, LPARAM lp) {
    nr_find_wnd_t *fw = (nr_find_wnd_t *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == fw->pid && IsWindowVisible(hwnd) && GetWindow(hwnd, GW_OWNER) == NULL) {
        RECT rc;
        if (GetWindowRect(hwnd, &rc) && (rc.right - rc.left) > 200 && (rc.bottom - rc.top) > 200) {
            fw->hwnd = hwnd;
            return FALSE;
        }
    }
    return TRUE;
}

static HWND nr_find_game_window(void) {
    HWND active = GetActiveWindow();
    if (active && IsWindowVisible(active)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(active, &pid);
        if (pid == GetCurrentProcessId()) return active;
    }
    nr_find_wnd_t fw = { NULL, GetCurrentProcessId() };
    EnumWindows(nr_find_owner_cb, (LPARAM)&fw);
    return fw.hwnd;
}

int wf_news_reader_open(const char *url) {
    if (!nr_is_http_url(url)) return 0;

    if (g_nr_hwnd && IsWindow(g_nr_hwnd)) {
        nr_state_t *existing = (nr_state_t *)GetWindowLongPtrW(g_nr_hwnd, GWLP_USERDATA);
        if (existing) {
            nr_start_navigation(existing, url, 1);
            nr_position_overlay(existing, 1);
            ShowWindow(g_nr_hwnd, SW_SHOWNA);
            return 1;
        }
    }

    HWND parent = nr_find_game_window();
    if (!parent) {
        wf_log("NEWS", "Could not find parent game window for overlay");
        return 0;
    }

    if (!g_nr_class_registered) {
        WNDCLASSEXW wc;
        memset(&wc, 0, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = nr_wnd_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = NR_CLASS_NAME;
        wc.hbrBackground = NULL;
        RegisterClassExW(&wc);
        g_nr_class_registered = 1;
    }

    nr_state_t *st = (nr_state_t *)calloc(1, sizeof(nr_state_t));
    if (!st) return 0;
    st->parent = parent;

    HWND hwnd = CreateWindowExW(
        0,
        NR_CLASS_NAME,
        L"News",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_VSCROLL,
        0, 0, 400, 400,
        parent, NULL, GetModuleHandleW(NULL), st);
    if (!hwnd) {
        free(st);
        wf_log("NEWS", "CreateWindowExW WS_CHILD failed (err=%lu)", GetLastError());
        return 0;
    }

    g_nr_hwnd = hwnd;
    nr_prepare_parent_clipping(parent, hwnd);
    nr_position_overlay(st, 1);
    nr_start_navigation(st, url, 1);
    wf_log("NEWS", "Opened in-window WS_CHILD overlay -> %s (parent=%p)", url, (void *)parent);
    return 1;
}
