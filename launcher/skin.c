/*
 * The launcher's look: the game's own buttons, switches, tabs and icons, taken from the user's copy of the
 * game (bundle.zip, which comes out of the APK). No game art ships with the launcher; when it cannot be
 * read, the same controls are drawn with plain shapes.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dark_ui.h"
#include "theme.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define SKIN_FILE L"launcher_ui.dat"
#define SKIN_MAGIC 0x31495557u /* "WUI1"; change it when the sprite list changes */
#define MAX_ICONS 160
#define MAX_CACHE 96

static const wf_theme_t k_light = {
    .bg = RGB(0xEA, 0xEA, 0xEA), .card = RGB(0xFA, 0xFA, 0xFA), .button = RGB(0xFA, 0xFA, 0xFA), .field = RGB(0xFA, 0xFA, 0xFA),
    .border = RGB(0xDD, 0xDD, 0xDD), .text = RGB(0x44, 0x44, 0x44), .muted = RGB(0x75, 0x75, 0x75),
    .faint = RGB(0xAA, 0xAA, 0xAA), .decoration = RGB(0xF4, 0xF4, 0xF4), .accent = RGB(0xFF, 0x9F, 0x1C),
    .link = RGB(0x12, 0x8A, 0x7E), .green = RGB(0x12, 0x8A, 0x7E), .amber = RGB(0xB8, 0x62, 0x00),
    .danger = RGB(0xD4, 0x26, 0x3D), .preview = RGB(0xD5, 0xF3, 0xEF),
};
static const wf_theme_t k_dark = {
    .bg = RGB(0x29, 0x2C, 0x34), .card = RGB(0x1E, 0x1F, 0x24), .button = RGB(0x34, 0x37, 0x3F), .field = RGB(0x2D, 0x30, 0x38),
    .border = RGB(0x3A, 0x3D, 0x46), .text = RGB(0xEA, 0xEA, 0xEA), .muted = RGB(0xA6, 0xA8, 0xAE),
    .faint = RGB(0x6C, 0x6F, 0x78), .decoration = RGB(0x2F, 0x32, 0x3B), .accent = RGB(0xFF, 0x9F, 0x1C),
    .link = RGB(0x2E, 0xC4, 0xB6), .green = RGB(0x2E, 0xC4, 0xB6), .amber = RGB(0xFF, 0x9F, 0x1C),
    .danger = RGB(0xFF, 0x6B, 0x7D), .preview = RGB(0x1F, 0x4A, 0x48),
};
const wf_theme_t *wf_theme = &k_light;

static const char *const k_names[WF_SPR_COUNT] = {
    [WF_SPR_PANEL] = "bg-assets/colorfafafa_round24_shadow4",
    [WF_SPR_ORANGE] = "bg-assets/colorff9f1c_round24_glow6_shadow10",
    [WF_SPR_TEAL] = "bg-assets/color2ec4b6_round18_glow6_shadow20",
    [WF_SPR_GRAY] = "bg-assets/colorc9c9c9_round24_glow6_shadow10",
    [WF_SPR_INPUT] = "border_box-assets/border_box_fafafa_dddddd",
    [WF_SPR_SWITCH_ON] = "component-assets/switch_button_small_on",
    [WF_SPR_SWITCH_OFF] = "component-assets/switch_button_small_off",
    [WF_SPR_CHECK_ON] = "component-assets/check_box_on",
    [WF_SPR_CHECK_OFF] = "component-assets/check_box_off_blank",
    [WF_SPR_HEADER] = "header_footer-assets/header_bg",
    [WF_SPR_FOOTER] = "header_footer-assets/footer_bg",
    [WF_SPR_TAB_CENTER] = "header_footer-assets/footer_on_center",
    [WF_SPR_TAB_RIGHT] = "header_footer-assets/footer_on_right",
    [WF_SPR_RIBBON] = "label-assets/h40",
    [WF_SPR_TITLE_LEFT] = "label-assets/title_base_left",
    [WF_SPR_TITLE_BODY] = "label-assets/title_base_body",
    [WF_SPR_TITLE_RIGHT] = "label-assets/title_base_right",
    [WF_SPR_ARROW] = "component-assets/transparent_carousel_arrow_444444color",
    [WF_SPR_CLOSE] = "vector_icon-assets/side_button_close",
    [WF_SPR_HERO] = "pixelart-assets/event_top_bg",
    [WF_SPR_RING] = "decoration-assets/bottom_right_decoration",
};
/* One per launcher tab: Play, Display, Mods, Server */
static const char *const k_icons[] = { "footer_icon_top", "footer_icon_menu", "footer_icon_shop", "footer_icon_gacha" };
#define ICON_PREFIX "scene/general/animation/.gen/"

/* `l t r b`: solid part inside the image, without shadow. Pixels are premultiplied BGRA. */
typedef struct { int w, h, fx, fy, l, t, r, b; uint32_t *px; } sprite_t;
typedef struct { int tab, frame; sprite_t s; } icon_t;
typedef struct { const sprite_t *s; int w, h, mirror, pixelart; COLORREF tint; HDC dc; HBITMAP bmp; HGDIOBJ old; } scaled_t;

static sprite_t g_spr[WF_SPR_COUNT];
static icon_t g_icon[MAX_ICONS];
static int g_icon_count;
static scaled_t g_cache[MAX_CACHE];
static int g_cache_count;
static int g_have_poppins;

static void register_toggle(HINSTANCE inst);

/* ------------------------------------------------------------------------- */
/* Extraction                                                                */
/* ------------------------------------------------------------------------- */

typedef struct { uint32_t magic, size, mtime_lo, mtime_hi; } stamp_t;
typedef struct { int32_t kind, frame, w, h, fx, fy; } record_t; /* kind: sprite id, or WF_SPR_COUNT + tab */

static int classify(const char *name, int *frame) {
    *frame = 0;
    for (int i = 0; i < WF_SPR_COUNT; i++) if (strcmp(name, k_names[i]) == 0) return i;
    if (strncmp(name, ICON_PREFIX, sizeof(ICON_PREFIX) - 1) != 0) return -1;
    name += sizeof(ICON_PREFIX) - 1;
    for (int i = 0; i < COUNT(k_icons); i++) {
        size_t n = strlen(k_icons[i]);
        if (strncmp(name, k_icons[i], n) == 0 && name[n] == '/' && name[n + 1] == 'f') {
            *frame = atoi(name + n + 2);
            return *frame >= WF_ICON_FIRST ? WF_SPR_COUNT + i : -1;
        }
    }
    return -1;
}

static int want_sprite(const char *name) {
    int frame;
    return classify(name, &frame) >= 0;
}

typedef struct { FILE *f; uint32_t seen; } writer_t;

static void write_sprite(const char *name, int w, int h, int fx, int fy, const unsigned char *rgba, int stride, void *userdata) {
    writer_t *o = (writer_t *)userdata;
    record_t r = { 0, 0, w, h, fx, fy };
    int frame;
    r.kind = classify(name, &frame);
    r.frame = frame;
    if (r.kind < WF_SPR_COUNT) o->seen |= 1u << r.kind;
    fwrite(&r, sizeof(r), 1, o->f);
    for (int y = 0; y < h; y++) fwrite(rgba + (size_t)y * (size_t)stride, 4, (size_t)w, o->f);
}

static int bundle_stamp(const wchar_t *exe_dir, stamp_t *st) {
    wchar_t p[MAX_PATH + 32];
    WIN32_FILE_ATTRIBUTE_DATA a;
    swprintf(p, MAX_PATH + 32, L"%ls\\bundle.zip", exe_dir);
    if (!GetFileAttributesExW(p, GetFileExInfoStandard, &a)) return 0;
    *st = (stamp_t){ SKIN_MAGIC, a.nFileSizeLow, a.ftLastWriteTime.dwLowDateTime, a.ftLastWriteTime.dwHighDateTime };
    return 1;
}

int wf_skin_prepare(const wchar_t *exe_dir) {
    wchar_t path[MAX_PATH + 32], tmp[MAX_PATH + 40];
    stamp_t want, have;
    if (!bundle_stamp(exe_dir, &want)) return 0;
    swprintf(path, MAX_PATH + 32, L"%ls\\" SKIN_FILE, exe_dir);
    FILE *f = _wfopen(path, L"rb");
    if (f) {
        int same = fread(&have, sizeof(have), 1, f) == 1 && memcmp(&have, &want, sizeof(want)) == 0;
        fclose(f);
        if (same) return 1;
    }
    swprintf(tmp, MAX_PATH + 40, L"%ls.tmp", path);
    writer_t o = { _wfopen(tmp, L"wb"), 0 };
    if (!o.f) return 0;
    fwrite(&want, sizeof(want), 1, o.f);
    dark_ui_init(exe_dir);
    dark_ui_read_sprites(want_sprite, write_sprite, &o);
    int ok = o.seen == (1u << WF_SPR_COUNT) - 1 && !ferror(o.f);
    ok = fclose(o.f) == 0 && ok;
    ok = ok && MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(tmp);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Loading                                                                   */
/* ------------------------------------------------------------------------- */

/* Reads w * h RGBA pixels, premultiplies them and finds the solid part. */
static int read_sprite(FILE *f, const record_t *r, sprite_t *s) {
    uint32_t faint = r->kind == WF_SPR_TEAL ? 80 : 0; /* its wide glow would be cut off by the control */
    size_t n = (size_t)r->w * (size_t)r->h;
    uint32_t *px = (uint32_t *)malloc(n * 4);
    if (!px || fread(px, 4, n, f) != n) { free(px); return 0; }
    *s = (sprite_t){ r->w, r->h, r->fx, r->fy, r->w, r->h, 0, 0, px };
    for (int y = 0; y < r->h; y++) {
        for (int x = 0; x < r->w; x++) {
            uint32_t *p = &px[y * r->w + x], a = *p >> 24;
            if (a < faint) a = 0;
            uint32_t R = (*p & 255) * a / 255, G = (*p >> 8 & 255) * a / 255, B = (*p >> 16 & 255) * a / 255;
            *p = a << 24 | R << 16 | G << 8 | B;
            if (a < 200) continue;
            s->l = min(s->l, x); s->r = max(s->r, x + 1);
            s->t = min(s->t, y); s->b = max(s->b, y + 1);
        }
    }
    if (s->r <= s->l) { s->l = s->t = 0; s->r = r->w; s->b = r->h; }
    return 1;
}

static void load_fonts(HINSTANCE inst) {
    for (int id = 10; id <= 11; id++) {
        HRSRC res = FindResourceW(inst, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
        HGLOBAL mem = res ? LoadResource(inst, res) : NULL;
        DWORD n = 0;
        if (mem && AddFontMemResourceEx(LockResource(mem), SizeofResource(inst, res), NULL, &n) && n) g_have_poppins++;
    }
}

void wf_skin_load(HINSTANCE inst, const wchar_t *exe_dir) {
    wchar_t path[MAX_PATH + 32];
    stamp_t st;
    record_t r;
    register_toggle(inst);
    load_fonts(inst);
    if (!wf_skin_prepare(exe_dir)) return;
    swprintf(path, MAX_PATH + 32, L"%ls\\" SKIN_FILE, exe_dir);
    FILE *f = _wfopen(path, L"rb");
    if (!f) return;
    if (fread(&st, sizeof(st), 1, f) == 1) {
        while (fread(&r, sizeof(r), 1, f) == 1) {
            if (r.kind < 0 || r.kind >= WF_SPR_COUNT + COUNT(k_icons) || r.w <= 0 || r.h <= 0 || r.w > 4096 || r.h > 4096) break;
            sprite_t s;
            if (!read_sprite(f, &r, &s)) break;
            if (r.kind < WF_SPR_COUNT && !g_spr[r.kind].px) g_spr[r.kind] = s;
            else if (r.kind >= WF_SPR_COUNT && g_icon_count < MAX_ICONS) g_icon[g_icon_count++] = (icon_t){ r.kind - WF_SPR_COUNT, r.frame, s };
            else free(s.px);
        }
    }
    fclose(f);
}

static void drop_scaled(scaled_t *c) {
    SelectObject(c->dc, c->old);
    DeleteObject(c->bmp);
    DeleteDC(c->dc);
}

static void clear_cache(void) {
    while (g_cache_count) drop_scaled(&g_cache[--g_cache_count]);
}

void wf_skin_free(void) {
    clear_cache();
    for (int i = 0; i < WF_SPR_COUNT; i++) { free(g_spr[i].px); g_spr[i].px = NULL; }
    while (g_icon_count) free(g_icon[--g_icon_count].s.px);
}

void wf_set_dark(int dark) {
    wf_theme = dark ? &k_dark : &k_light;
    clear_cache();
}

void wf_dark_titlebar(HWND hwnd) {
    typedef HRESULT(WINAPI * set_attr_t)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    set_attr_t fn = dwm ? (set_attr_t)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute") : NULL;
    BOOL on = wf_theme == &k_dark;
    if (fn) fn(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &on, sizeof(on));
    if (dwm) FreeLibrary(dwm);
}

HFONT wf_font(int px, int bold, int dpi) {
    const wchar_t *face = g_have_poppins < 2 ? L"Segoe UI" : bold ? L"Poppins SemiBold" : L"Poppins";
    return CreateFontW(-wf_sc(px, dpi), 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
}

/* ------------------------------------------------------------------------- */
/* Drawing sprites                                                           */
/* ------------------------------------------------------------------------- */

static uint32_t apply_tint(uint32_t p, COLORREF tint) {
    if (tint == WF_TINT_NONE) return p;
    uint32_t a = p >> 24, R = p >> 16 & 255, G = p >> 8 & 255, B = p & 255;
    uint32_t tr = GetRValue(tint), tg = GetGValue(tint), tb = GetBValue(tint);
    if (tint & 0x01000000u) {
        R = tr * a / 255; G = tg * a / 255; B = tb * a / 255;
    } else { /* the game's white surfaces are #FAFAFA: make exactly those the tint colour */
        R = min(R * tr / 0xFA, a); G = min(G * tg / 0xFA, a); B = min(B * tb / 0xFA, a);
    }
    return a << 24 | R << 16 | G << 8 | B;
}

/* The sprite resized to w x h: averaged, or with hard pixel edges for pixel art. */
static HDC scaled(const sprite_t *s, int w, int h, COLORREF tint, int mirror, int pixelart) {
    if (!s->px || w <= 0 || h <= 0 || w > 8192 || h > 8192) return NULL;
    for (int i = 0; i < g_cache_count; i++) {
        scaled_t *c = &g_cache[i];
        if (c->s == s && c->w == w && c->h == h && c->tint == tint && c->mirror == mirror && c->pixelart == pixelart) return c->dc;
    }
    BITMAPINFO bi = { .bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 } };
    uint32_t *out = NULL;
    HBITMAP bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&out, NULL, 0);
    HDC dc = bmp ? CreateCompatibleDC(NULL) : NULL;
    if (!dc) { if (bmp) DeleteObject(bmp); return NULL; }
    double sx = (double)s->w / w, sy = (double)s->h / h;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t p;
            if (pixelart) {
                p = s->px[(int)((y + .5) * sy) * s->w + (int)((x + .5) * sx)];
            } else {
                double sum[4] = {0}, x0 = x * sx, x1 = x0 + sx, y0 = y * sy, y1 = y0 + sy;
                for (int v = (int)y0; v < s->h && v < y1; v++) {
                    double wy = min(y1, v + 1.0) - max(y0, (double)v);
                    for (int u = (int)x0; u < s->w && u < x1; u++) {
                        double k = wy * (min(x1, u + 1.0) - max(x0, (double)u));
                        uint32_t q = s->px[v * s->w + u];
                        for (int c = 0; c < 4; c++) sum[c] += k * (q >> (8 * c) & 255);
                    }
                }
                p = 0;
                for (int c = 0; c < 4; c++) p |= (uint32_t)min(sum[c] / (sx * sy) + .5, 255.0) << (8 * c);
            }
            out[y * w + (mirror ? w - 1 - x : x)] = apply_tint(p, tint);
        }
    }
    if (g_cache_count == MAX_CACHE) { /* drop the oldest */
        drop_scaled(&g_cache[0]);
        memmove(g_cache, g_cache + 1, sizeof(g_cache[0]) * (MAX_CACHE - 1));
        g_cache_count--;
    }
    g_cache[g_cache_count++] = (scaled_t){ s, w, h, mirror, pixelart, tint, dc, bmp, SelectObject(dc, bmp) };
    return dc;
}

static void blend(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy, int sw, int sh) {
    static const BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    if (w > 0 && h > 0) AlphaBlend(dst, x, y, w, h, src, sx, sy, sw, sh, bf);
}

int wf_sprite_box(HDC hdc, int spr, const RECT *rc, COLORREF tint, int dpi) {
    const sprite_t *s = &g_spr[spr];
    int rw = rc->right - rc->left, rh = rc->bottom - rc->top;
    if (!s->px || rw <= 0 || rh <= 0) return 0;
    /* The sheet is drawn for a 1080 px wide screen, the launcher is 480 units wide. */
    double k = dpi / 96.0 * .5;
    if (spr == WF_SPR_RIBBON) k = (double)rh / (s->b - s->t);
    k = min(k, min((double)rw / (s->r - s->l), (double)rh / (s->b - s->t)));
    int w = max((int)(s->w * k + .5), 3), h = max((int)(s->h * k + .5), 3);
    HDC src = scaled(s, w, h, tint, 0, 0);
    if (!src) return 0;
    int x0 = rc->left - (int)(s->l * k + .5), x1 = rc->right + (int)((s->w - s->r) * k + .5);
    int y0 = rc->top - (int)(s->t * k + .5), y1 = rc->bottom + (int)((s->h - s->b) * k + .5);
    /* Corners are the four halves around the middle row and column, which are stretched. */
    int L = min(w / 2, (x1 - x0) / 2), T = min(h / 2, (y1 - y0) / 2);
    int R = min(w - w / 2 - 1, x1 - x0 - L), B = min(h - h / 2 - 1, y1 - y0 - T);
    int dx[3] = { x0, x0 + L, x1 - R }, dw[3] = { L, x1 - x0 - L - R, R }, ux[3] = { 0, w / 2, w - R }, uw[3] = { L, 1, R };
    int dy[3] = { y0, y0 + T, y1 - B }, dh[3] = { T, y1 - y0 - T - B, B }, uy[3] = { 0, h / 2, h - B }, uh[3] = { T, 1, B };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) blend(hdc, dx[i], dy[j], dw[i], dh[j], src, ux[i], uy[j], uw[i], uh[j]);
    }
    return 1;
}

int wf_sprite_fit(HDC hdc, int spr, int x, int y, int h, COLORREF tint, int mirror) {
    const sprite_t *s = &g_spr[spr];
    if (!s->px) return 0;
    int pixelart = spr == WF_SPR_HERO, w = MulDiv(s->w, h, s->h);
    HDC src = scaled(s, w, h, tint, mirror, pixelart);
    if (!src) return 0;
    blend(hdc, x, y, w, h, src, 0, 0, w, h);
    return w;
}

int wf_footer_icon(HDC hdc, int tab, int frame, int cx, int bottom, int dpi) {
    const icon_t *best = NULL;
    for (int i = 0; i < g_icon_count; i++) {
        const icon_t *c = &g_icon[i];
        if (c->tab == tab && c->frame <= frame && (!best || c->frame > best->frame)) best = c;
    }
    if (!best) return 0;
    int k = max((dpi + 24) / 48, 1), w = best->s.w * k, h = best->s.h * k;
    HDC src = scaled(&best->s, w, h, WF_TINT_NONE, 0, 1);
    /* Frames are 64 x 64 with the icon standing on row 48. */
    if (src) blend(hdc, cx + (best->s.fx - 32) * k, bottom + (best->s.fy - 48) * k, w, h, src, 0, 0, w, h);
    return src != NULL;
}

/* ------------------------------------------------------------------------- */
/* Menu parts                                                                */
/* ------------------------------------------------------------------------- */

void wf_text(HDC hdc, HFONT font, COLORREF clr, const wchar_t *text, int x, int y, int w, int h, UINT flags) {
    RECT r = { x, y, x + w, y + h };
    HGDIOBJ of = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, clr);
    DrawTextW(hdc, text, -1, &r, flags | DT_NOPREFIX | (flags & DT_WORDBREAK ? 0 : DT_VCENTER | DT_SINGLELINE));
    SelectObject(hdc, of);
}

void wf_draw_card(HDC hdc, int x, int y, int w, int h, int dpi) {
    RECT rc = { x, y, x + w, y + h };
    if (!wf_sprite_box(hdc, WF_SPR_PANEL, &rc, WF_CLR_CARD, dpi)) wf_fill_round_rect(hdc, &rc, wf_sc(24, dpi), WF_CLR_CARD, WF_CLR_BORDER);
}

void wf_draw_title(HDC hdc, HFONT font, const wchar_t *text, int x, int y, int w, int dpi) {
    int h = wf_sc(43, dpi), lw = wf_sprite_fit(hdc, WF_SPR_TITLE_LEFT, x, y, h, WF_TINT_NONE, 0);
    if (lw) {
        const sprite_t *body = &g_spr[WF_SPR_TITLE_BODY], *right = &g_spr[WF_SPR_TITLE_RIGHT];
        int bw = MulDiv(body->w, h, body->h), end = x + w - MulDiv(right->w, h, right->h);
        HDC src = scaled(body, bw, h, WF_TINT_NONE, 0, 0);
        for (int bx = x + lw; src && bx < end; bx += bw) {
            int n = min(bw, end - bx);
            blend(hdc, bx, y, n, h, src, 0, 0, n, h);
        }
        wf_sprite_fit(hdc, WF_SPR_TITLE_RIGHT, end, y, h, WF_TINT_NONE, 0);
    } else {
        wf_fill_rect(hdc, x, y, w, wf_sc(40, dpi), WF_CLR_STRIP);
        wf_fill_rect(hdc, x, y, wf_sc(14, dpi), wf_sc(40, dpi), WF_CLR_ACCENT);
    }
    wf_text(hdc, font, WF_CLR_ON_ACCENT, text, x + wf_sc(36, dpi), y, w - wf_sc(72, dpi), wf_sc(41, dpi), DT_LEFT);
}

void wf_draw_section(HDC hdc, HFONT font, const wchar_t *text, int x, int y, int dpi) {
    SIZE sz = {0};
    HGDIOBJ of = SelectObject(hdc, font);
    GetTextExtentPoint32W(hdc, text, (int)wcslen(text), &sz);
    SelectObject(hdc, of);
    int h = wf_sc(22, dpi);
    RECT rc = { x, y, x + sz.cx + wf_sc(34, dpi), y + h };
    if (!wf_sprite_box(hdc, WF_SPR_RIBBON, &rc, WF_TINT_NONE, dpi)) {
        wf_fill_rect(hdc, x, y, rc.right - x, h, WF_CLR_STRIP);
        wf_fill_rect(hdc, x, y, wf_sc(6, dpi), h, WF_CLR_ACCENT);
    }
    wf_text(hdc, font, WF_CLR_ON_ACCENT, text, x + wf_sc(14, dpi), y, sz.cx + 4, h, DT_LEFT);
}

void wf_draw_ring(HDC hdc, int right, int bottom, int dpi) {
    int h = wf_sc(158, dpi), w = g_spr[WF_SPR_RING].h ? MulDiv(g_spr[WF_SPR_RING].w, h, g_spr[WF_SPR_RING].h) : 0;
    if (w) wf_sprite_fit(hdc, WF_SPR_RING, right - w, bottom - h, h, WF_TINT_INK(WF_CLR_DECORATION), 0);
}

void wf_draw_input_box(HDC hdc, HWND child, HWND parent, int dpi) {
    RECT rc;
    if (!child) return;
    GetWindowRect(child, &rc);
    MapWindowPoints(HWND_DESKTOP, parent, (LPPOINT)&rc, 2);
    InflateRect(&rc, wf_sc(8, dpi), wf_sc(5, dpi));
    if (!wf_sprite_box(hdc, WF_SPR_INPUT, &rc, WF_CLR_FIELD, dpi)) wf_fill_round_rect(hdc, &rc, wf_sc(6, dpi), WF_CLR_FIELD, WF_CLR_BORDER);
}

HIMAGELIST wf_check_images(int size, COLORREF behind) {
    HIMAGELIST il = ImageList_Create(size, size, ILC_COLOR32, 2, 0);
    HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
    for (int on = 0; il && on < 2; on++) {
        HBITMAP bmp = CreateCompatibleBitmap(screen, size, size);
        HGDIOBJ old = SelectObject(dc, bmp);
        int m = size / 6, box = size - m * 2;
        RECT rc = { m, m, size - m, size - m };
        wf_fill_rect(dc, 0, 0, size, size, behind);
        COLORREF tint = !on && wf_theme == &k_dark ? RGB(0x50, 0x54, 0x5E) : WF_TINT_NONE;
        if (!wf_sprite_fit(dc, on ? WF_SPR_CHECK_ON : WF_SPR_CHECK_OFF, m, m, box, tint, 0)) {
            wf_fill_round_rect(dc, &rc, m, on ? WF_CLR_GREEN : WF_CLR_CARD, on ? WF_CLR_GREEN : WF_CLR_FAINT);
        }
        SelectObject(dc, old);
        ImageList_Add(il, bmp, NULL);
        DeleteObject(bmp);
    }
    DeleteDC(dc);
    ReleaseDC(NULL, screen);
    return il;
}

HDC wf_buffer_begin(wf_buffer_t *b, HDC target, const RECT *rc) {
    b->target = target;
    b->rc = *rc;
    b->dc = CreateCompatibleDC(target);
    b->bmp = CreateCompatibleBitmap(target, max(rc->right - rc->left, 1), max(rc->bottom - rc->top, 1));
    b->old = SelectObject(b->dc, b->bmp);
    SetViewportOrgEx(b->dc, -rc->left, -rc->top, NULL);
    return b->dc;
}

void wf_buffer_end(wf_buffer_t *b) {
    const RECT *r = &b->rc;
    BitBlt(b->target, r->left, r->top, r->right - r->left, r->bottom - r->top, b->dc, r->left, r->top, SRCCOPY);
    SelectObject(b->dc, b->old);
    DeleteObject(b->bmp);
    DeleteDC(b->dc);
}

/* ------------------------------------------------------------------------- */
/* Buttons                                                                   */
/* ------------------------------------------------------------------------- */

static LRESULT CALLBACK hover_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR uid, DWORD_PTR data) {
    (void)data;
    switch (msg) {
        case WM_MOUSEMOVE:
            if (!GetPropW(hwnd, L"wf_hov")) {
                SetPropW(hwnd, L"wf_hov", (HANDLE)1);
                TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_MOUSELEAVE:
            RemovePropW(hwnd, L"wf_hov");
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_NCDESTROY:
            RemovePropW(hwnd, L"wf_hov");
            RemovePropW(hwnd, L"wf_bst");
            RemoveWindowSubclass(hwnd, hover_proc, uid);
            break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void wf_attach_hover(HWND hwnd, int btn_style) {
    SetPropW(hwnd, L"wf_bst", (HANDLE)(INT_PTR)btn_style);
    SetWindowSubclass(hwnd, hover_proc, 1, 0);
}

typedef struct { int style, hovered, pressed, disabled, focused; } btn_state_t;

/* White, orange, teal or grey game button; leaves room for its shadow inside rc. */
static void draw_button_face(HDC hdc, RECT rc, const btn_state_t *st, HFONT font, const wchar_t *label, COLORREF behind, int dpi) {
    wf_fill_rect(hdc, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, behind);
    if (st->style == WF_BTN_ARROW_LEFT || st->style == WF_BTN_ARROW_RIGHT) {
        int left = st->style == WF_BTN_ARROW_LEFT, h = wf_sc(st->pressed ? 18 : 20, dpi), w = MulDiv(h, 34, 39);
        int x = (rc.left + rc.right - w) / 2, y = (rc.top + rc.bottom - h) / 2;
        COLORREF c = st->hovered || st->focused ? WF_CLR_ACCENT : WF_CLR_TEXT;
        if (!wf_sprite_fit(hdc, WF_SPR_ARROW, x, y, h, WF_TINT_INK(c), left)) {
            wf_text(hdc, font, c, left ? L"<" : L">", rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, DT_CENTER);
        }
        return;
    }
    if (st->style == WF_BTN_LINK) {
        COLORREF c = st->disabled ? WF_CLR_FAINT : st->hovered || st->pressed || st->focused ? WF_CLR_AMBER : WF_CLR_LINK;
        wf_text(hdc, font, c, label, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, DT_CENTER);
        return;
    }
    int spr = WF_SPR_PANEL;
    COLORREF tint = WF_CLR_BUTTON, txt = WF_CLR_TEXT, fill = WF_CLR_BUTTON, bdr = WF_CLR_BORDER;
    if (st->disabled) {
        txt = WF_CLR_FAINT;
        if (wf_theme != &k_dark) { spr = WF_SPR_GRAY; tint = WF_TINT_NONE; txt = RGB(0xF4, 0xF4, 0xF4); }
        fill = WF_CLR_BORDER;
    } else if (st->style == WF_BTN_PRIMARY || st->style == WF_BTN_SOFT_ACCENT) {
        spr = st->style == WF_BTN_PRIMARY ? WF_SPR_ORANGE : WF_SPR_TEAL;
        tint = WF_TINT_NONE;
        txt = WF_CLR_ON_ACCENT;
        fill = bdr = st->style == WF_BTN_PRIMARY ? WF_CLR_ACCENT : RGB(0x2E, 0xC4, 0xB6);
    }
    /* Pressed buttons darken and sink, hovered ones shift slightly. */
    if (st->pressed || st->hovered) {
        COLORREF base = tint == WF_TINT_NONE ? RGB(0xFA, 0xFA, 0xFA) : tint;
        int f = st->pressed ? 86 : 94;
        tint = RGB(GetRValue(base) * f / 100, GetGValue(base) * f / 100, GetBValue(base) * f / 100);
        fill = RGB(GetRValue(fill) * f / 100, GetGValue(fill) * f / 100, GetBValue(fill) * f / 100);
    }
    RECT face = { rc.left + wf_sc(3, dpi), rc.top + wf_sc(2, dpi), rc.right - wf_sc(3, dpi), rc.bottom - wf_sc(4, dpi) };
    if (st->pressed) OffsetRect(&face, 0, wf_sc(1, dpi));
    if (!wf_sprite_box(hdc, spr, &face, tint, dpi)) wf_fill_round_rect(hdc, &face, wf_sc(18, dpi), fill, bdr);
    if (st->focused && !st->disabled) {
        RECT fr = face;
        InflateRect(&fr, -wf_sc(3, dpi), -wf_sc(3, dpi));
        HGDIOBJ op = SelectObject(hdc, GetStockObject(DC_PEN)), ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        SetDCPenColor(hdc, spr == WF_SPR_PANEL ? WF_CLR_ACCENT : WF_CLR_ON_ACCENT);
        RoundRect(hdc, fr.left, fr.top, fr.right, fr.bottom, wf_sc(16, dpi), wf_sc(16, dpi));
        SelectObject(hdc, op);
        SelectObject(hdc, ob);
    }
    wf_text(hdc, font, txt, label, face.left, face.top, face.right - face.left, face.bottom - face.top, DT_CENTER);
}

void wf_draw_button(const DRAWITEMSTRUCT *dis, int dpi, COLORREF bg_behind) {
    wf_buffer_t b;
    wchar_t label[128] = {0};
    btn_state_t st = {
        (int)(INT_PTR)GetPropW(dis->hwndItem, L"wf_bst"), GetPropW(dis->hwndItem, L"wf_hov") != NULL,
        (dis->itemState & ODS_SELECTED) != 0, (dis->itemState & ODS_DISABLED) != 0,
        (dis->itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS,
    };
    GetWindowTextW(dis->hwndItem, label, 127);
    HDC dc = wf_buffer_begin(&b, dis->hDC, &dis->rcItem);
    draw_button_face(dc, dis->rcItem, &st, (HFONT)SendMessageW(dis->hwndItem, WM_GETFONT, 0, 0), label, bg_behind, dpi);
    wf_buffer_end(&b);
}

/* ------------------------------------------------------------------------- */
/* ON/OFF switch and segment button                                          */
/* ------------------------------------------------------------------------- */

typedef struct { int checked, hovered, pressed; HFONT font; } toggle_t;

static void paint_toggle(HWND hwnd, const toggle_t *t) {
    PAINTSTRUCT ps;
    wf_buffer_t b;
    RECT rc;
    HDC target = BeginPaint(hwnd, &ps);
    int cues = !(SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS), focused = cues && GetFocus() == hwnd;
    GetClientRect(hwnd, &rc);
    int seg = GetWindowLongW(hwnd, GWL_STYLE) & WF_TOGGLE_SEGMENT, h = rc.bottom;
    int dpi = (int)(INT_PTR)GetPropW(GetParent(hwnd), L"wf_dpi");
    if (dpi <= 0) dpi = 96;
    HDC dc = wf_buffer_begin(&b, target, &rc);
    if (seg) {
        wchar_t label[64] = {0};
        btn_state_t st = { t->checked ? WF_BTN_PRIMARY : WF_BTN_SECONDARY, t->hovered, t->pressed, !IsWindowEnabled(hwnd), focused };
        GetWindowTextW(hwnd, label, 63);
        draw_button_face(dc, rc, &st, t->font, label, WF_CLR_CARD, dpi);
    } else {
        int m = wf_sc(2, dpi);
        wf_fill_rect(dc, 0, 0, rc.right, h, WF_CLR_CARD);
        if (!wf_sprite_fit(dc, t->checked ? WF_SPR_SWITCH_ON : WF_SPR_SWITCH_OFF, m, m, h - m * 2, WF_TINT_NONE, 0)) {
            RECT body = { m, m, rc.right - m, h - m };
            int d = h - m * 4, kx = t->checked ? rc.right - m * 2 - d : m * 2;
            wf_fill_round_rect(dc, &body, h, t->checked ? WF_CLR_ACCENT : WF_CLR_MUTED, t->checked ? WF_CLR_ACCENT : WF_CLR_MUTED);
            RECT knob = { kx, m * 2, kx + d, m * 2 + d };
            wf_fill_round_rect(dc, &knob, d, WF_CLR_ON_ACCENT, WF_CLR_ON_ACCENT);
        }
        if (focused) {
            HGDIOBJ op = SelectObject(dc, GetStockObject(DC_PEN)), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            SetDCPenColor(dc, WF_CLR_TEXT);
            RoundRect(dc, 0, 0, rc.right, h, h, h);
            SelectObject(dc, op);
            SelectObject(dc, ob);
        }
    }
    wf_buffer_end(&b);
    EndPaint(hwnd, &ps);
}

static void click_toggle(HWND hwnd, toggle_t *t) {
    t->checked = (GetWindowLongW(hwnd, GWL_STYLE) & WF_TOGGLE_SEGMENT) ? 1 : !t->checked;
    InvalidateRect(hwnd, NULL, FALSE);
    SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), BN_CLICKED), (LPARAM)hwnd);
}

static LRESULT CALLBACK toggle_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    toggle_t *t = (toggle_t *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        t = (toggle_t *)calloc(1, sizeof(toggle_t));
        if (!t) return FALSE;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)t);
    }
    if (!t) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
        case WM_NCDESTROY:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            free(t);
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            paint_toggle(hwnd, t);
            return 0;
        case WM_SETFONT:
            t->font = (HFONT)wp;
            return 0;
        case WM_GETFONT:
            return (LRESULT)t->font;
        case WM_GETDLGCODE:
            return DLGC_BUTTON;
        case BM_GETCHECK:
            return t->checked ? BST_CHECKED : BST_UNCHECKED;
        case BM_SETCHECK:
            t->checked = wp == BST_CHECKED;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case BM_CLICK:
            click_toggle(hwnd, t);
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
        case WM_ENABLE:
        case WM_UPDATEUISTATE:
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        case WM_MOUSEMOVE:
            if (!t->hovered) {
                TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                t->hovered = 1;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case WM_MOUSELEAVE:
            t->hovered = 0;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            SetFocus(hwnd);
            SetCapture(hwnd);
            t->pressed = 1;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_CAPTURECHANGED:
            t->pressed = 0;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_LBUTTONUP: {
            RECT rc;
            POINT p = { (short)LOWORD(lp), (short)HIWORD(lp) };
            int was = t->pressed;
            GetClientRect(hwnd, &rc);
            ReleaseCapture();
            if (was && PtInRect(&rc, p)) click_toggle(hwnd, t);
            return 0;
        }
        case WM_KEYUP:
            if (wp == VK_SPACE) click_toggle(hwnd, t);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void register_toggle(HINSTANCE inst) {
    WNDCLASSEXW wc = { sizeof(wc), 0, toggle_proc, 0, 0, inst, NULL, LoadCursorW(NULL, IDC_ARROW), NULL, NULL, WF_TOGGLE_CLASS, NULL };
    RegisterClassExW(&wc);
}
