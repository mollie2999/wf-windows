#ifndef WF_LAUNCHER_THEME_H
#define WF_LAUNCHER_THEME_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commctrl.h>

/* The game's menu palette, light and dark. */
typedef struct {
    COLORREF bg, card, button, field, border, text, muted, faint, decoration, accent, link, green, amber, danger, preview;
} wf_theme_t;

extern const wf_theme_t *wf_theme;

#define WF_CLR_BG           (wf_theme->bg)
#define WF_CLR_CARD         (wf_theme->card)
#define WF_CLR_BUTTON       (wf_theme->button)
#define WF_CLR_FIELD        (wf_theme->field)
#define WF_CLR_BORDER       (wf_theme->border)
#define WF_CLR_TEXT         (wf_theme->text)
#define WF_CLR_MUTED        (wf_theme->muted)
#define WF_CLR_FAINT        (wf_theme->faint)
#define WF_CLR_DECORATION   (wf_theme->decoration)
#define WF_CLR_ACCENT       (wf_theme->accent)
#define WF_CLR_LINK         (wf_theme->link)
#define WF_CLR_GREEN        (wf_theme->green)
#define WF_CLR_AMBER        (wf_theme->amber)
#define WF_CLR_DANGER       (wf_theme->danger)
#define WF_CLR_PREVIEW      (wf_theme->preview)
#define WF_CLR_STRIP        RGB(0x22, 0x22, 0x22) /* title strips and ribbons, in both themes */
#define WF_CLR_ON_ACCENT    RGB(255, 255, 255)

#define WF_BTN_SECONDARY    0
#define WF_BTN_PRIMARY      1
#define WF_BTN_LINK         2
#define WF_BTN_SOFT_ACCENT  3
#define WF_BTN_ARROW_LEFT   4
#define WF_BTN_ARROW_RIGHT  5

/* Toggle control: BM_GETCHECK / BM_SETCHECK, sends BN_CLICKED after flipping itself. */
#define WF_TOGGLE_CLASS     L"WFToggle"
#define WF_TOGGLE_SEGMENT   0x0001 /* style: button that stays pressed, instead of an ON/OFF switch */

/* Sprites from the game's UI sheet */
enum {
    WF_SPR_PANEL, WF_SPR_ORANGE, WF_SPR_TEAL, WF_SPR_GRAY, WF_SPR_INPUT, WF_SPR_SWITCH_ON, WF_SPR_SWITCH_OFF,
    WF_SPR_CHECK_ON, WF_SPR_CHECK_OFF, WF_SPR_HEADER, WF_SPR_FOOTER, WF_SPR_TAB_CENTER, WF_SPR_TAB_RIGHT,
    WF_SPR_RIBBON, WF_SPR_TITLE_LEFT, WF_SPR_TITLE_BODY, WF_SPR_TITLE_RIGHT, WF_SPR_ARROW, WF_SPR_CLOSE,
    WF_SPR_HERO, WF_SPR_RING, WF_SPR_COUNT
};

#define WF_TINT_NONE        0xFFFFFFFFu
#define WF_TINT_INK(c)      (0x01000000u | (c))  /* replace the colour, keep the shape */

/* Extracts the sprites from bundle.zip into launcher_ui.dat. Returns 1 when that file is up to date. */
int  wf_skin_prepare(const wchar_t *exe_dir);
/* Loads fonts and launcher_ui.dat (preparing it if needed). Without it everything is drawn with plain shapes. */
void wf_skin_load(HINSTANCE inst, const wchar_t *exe_dir);
void wf_skin_free(void);
void wf_set_dark(int dark);
void wf_dark_titlebar(HWND hwnd);
HFONT wf_font(int px, int bold, int dpi);

/* Stretches a sprite so its solid part covers rc; shadows fall outside. 0 = sprite missing. */
int  wf_sprite_box(HDC hdc, int spr, const RECT *rc, COLORREF tint, int dpi);
/* Draws a whole sprite with the given height; returns its width, 0 = sprite missing. */
int  wf_sprite_fit(HDC hdc, int spr, int x, int y, int h, COLORREF tint, int mirror);

/* The footer icons hop when selected, like in the game. Frames are numbered in 1/60 s. */
#define WF_ICON_FIRST       20
#define WF_ICON_LAST        166
int  wf_footer_icon(HDC hdc, int tab, int frame, int cx, int bottom, int dpi);

void wf_draw_card(HDC hdc, int x, int y, int w, int h, int dpi);
void wf_draw_title(HDC hdc, HFONT font, const wchar_t *text, int x, int y, int w, int dpi);
void wf_draw_section(HDC hdc, HFONT font, const wchar_t *text, int x, int y, int dpi);
void wf_draw_ring(HDC hdc, int right, int bottom, int dpi);
void wf_draw_input_box(HDC hdc, HWND child, HWND parent, int dpi);
void wf_attach_hover(HWND hwnd, int btn_style);
void wf_draw_button(const DRAWITEMSTRUCT *dis, int dpi, COLORREF bg_behind);
void wf_text(HDC hdc, HFONT font, COLORREF clr, const wchar_t *text, int x, int y, int w, int h, UINT flags);
HIMAGELIST wf_check_images(int size, COLORREF behind);

/* Off-screen painting */
typedef struct { HDC target, dc; HBITMAP bmp; HGDIOBJ old; RECT rc; } wf_buffer_t;
HDC  wf_buffer_begin(wf_buffer_t *b, HDC target, const RECT *rc);
void wf_buffer_end(wf_buffer_t *b);

/* The bar at the top of every page; implemented by launcher.c. */
void launcher_paint_header(HDC hdc, int w);

static inline int wf_sc(int px, int dpi) {
    return MulDiv(px, dpi, 96);
}

static inline HBRUSH wf_dc_brush(HDC hdc, COLORREF clr) {
    SetDCBrushColor(hdc, clr);
    return (HBRUSH)GetStockObject(DC_BRUSH);
}

static inline void wf_fill_rect(HDC hdc, int x, int y, int w, int h, COLORREF fill) {
    RECT r = { x, y, x + w, y + h };
    FillRect(hdc, &r, wf_dc_brush(hdc, fill));
}

static inline void wf_fill_round_rect(HDC hdc, const RECT *rc, int r, COLORREF fill, COLORREF border) {
    HGDIOBJ old_br = SelectObject(hdc, wf_dc_brush(hdc, fill));
    HGDIOBJ old_pen = SelectObject(hdc, GetStockObject(DC_PEN));
    SetDCPenColor(hdc, border);
    RoundRect(hdc, rc->left, rc->top, rc->right, rc->bottom, r, r);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
}

#endif
