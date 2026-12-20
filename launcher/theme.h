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

/* Calm, native-friendly World Flipper light palette */
#define WF_CLR_SIDEBAR      RGB(238, 242, 247)
#define WF_CLR_BG           RGB(245, 247, 250)
#define WF_CLR_CARD         RGB(255, 255, 255)
#define WF_CLR_FOOTER       RGB(255, 255, 255)
#define WF_CLR_BORDER       RGB(218, 224, 233)
#define WF_CLR_INPUT_BDR    RGB(197, 206, 219)
#define WF_CLR_TEXT         RGB(30, 41, 59)
#define WF_CLR_MUTED        RGB(100, 116, 139)
#define WF_CLR_FAINT        RGB(148, 163, 184)
#define WF_CLR_ACCENT       RGB(26, 110, 209)
#define WF_CLR_ACCENT_HOV   RGB(21, 93, 179)
#define WF_CLR_ACCENT_PRS   RGB(17, 74, 145)
#define WF_CLR_ACCENT_SOFT  RGB(224, 236, 251)
#define WF_CLR_ACCENT_TINT  RGB(240, 246, 254)
#define WF_CLR_NAV_HOV      RGB(228, 234, 242)
#define WF_CLR_BTN_HOV      RGB(241, 245, 249)
#define WF_CLR_BTN_PRS      RGB(226, 232, 240)
#define WF_CLR_KEY_BG       RGB(241, 245, 249)
#define WF_CLR_GREEN        RGB(21, 128, 61)
#define WF_CLR_AMBER        RGB(180, 83, 9)
#define WF_CLR_DANGER       RGB(185, 28, 28)

#define WF_BTN_SECONDARY    0
#define WF_BTN_PRIMARY      1
#define WF_BTN_LINK         2
#define WF_BTN_SOFT_ACCENT  3

static inline int wf_sc(int px, int dpi) {
    return MulDiv(px, dpi, 96);
}

static inline int wf_get_dpi(HWND hwnd) {
    HDC hdc = GetDC(hwnd);
    int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
    if (hdc) ReleaseDC(hwnd, hdc);
    return dpi > 0 ? dpi : 96;
}

static inline void wf_fill_round_rect(HDC hdc, const RECT *rc, int r, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ old_br = SelectObject(hdc, br);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    RoundRect(hdc, rc->left, rc->top, rc->right, rc->bottom, r, r);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);
}

static inline void wf_fill_rect(HDC hdc, int x, int y, int w, int h, COLORREF fill) {
    RECT r = { x, y, x + w, y + h };
    HBRUSH br = CreateSolidBrush(fill);
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

static inline void wf_draw_card(HDC hdc, int x, int y, int w, int h, int dpi) {
    RECT rc = { x, y, x + w, y + h };
    int rad = wf_sc(8, dpi);
    wf_fill_round_rect(hdc, &rc, rad, WF_CLR_CARD, WF_CLR_BORDER);
}

static inline void wf_draw_input_box(HDC hdc, HWND child, HWND parent, int dpi, COLORREF border) {
    if (!child || !IsWindowVisible(child)) return;
    RECT rc;
    GetWindowRect(child, &rc);
    MapWindowPoints(HWND_DESKTOP, parent, (LPPOINT)&rc, 2);
    rc.left -= wf_sc(8, dpi);
    rc.right += wf_sc(8, dpi);
    rc.top -= wf_sc(4, dpi);
    rc.bottom += wf_sc(4, dpi);
    wf_fill_round_rect(hdc, &rc, wf_sc(5, dpi), WF_CLR_CARD, border);
}

static inline void wf_draw_frame(HDC hdc, HWND child, HWND parent, COLORREF border) {
    if (!child || !IsWindowVisible(child)) return;
    RECT rc;
    GetWindowRect(child, &rc);
    MapWindowPoints(HWND_DESKTOP, parent, (LPPOINT)&rc, 2);
    InflateRect(&rc, 1, 1);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    HGDIOBJ old_br = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(pen);
}

static LRESULT CALLBACK wf_hover_btn_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                          UINT_PTR uid, DWORD_PTR data) {
    (void)uid;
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
        case WM_NCDESTROY:
            RemovePropW(hwnd, L"wf_hov");
            RemovePropW(hwnd, L"wf_bst");
            RemoveWindowSubclass(hwnd, wf_hover_btn_proc, uid);
            break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static inline void wf_attach_hover(HWND hwnd, int btn_style) {
    SetPropW(hwnd, L"wf_bst", (HANDLE)(INT_PTR)btn_style);
    SetWindowSubclass(hwnd, wf_hover_btn_proc, 1, 0);
}

static inline void wf_draw_button(const DRAWITEMSTRUCT *dis, int dpi, COLORREF bg_behind) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int style = (int)(INT_PTR)GetPropW(dis->hwndItem, L"wf_bst");
    int hovered = (GetPropW(dis->hwndItem, L"wf_hov") != NULL);
    int pressed = (dis->itemState & ODS_SELECTED) != 0;
    int disabled = (dis->itemState & ODS_DISABLED) != 0;
    int focused = (dis->itemState & ODS_FOCUS) != 0;

    /* Clear corners behind rounded button */
    HBRUSH bgbr = CreateSolidBrush(bg_behind);
    FillRect(hdc, &rc, bgbr);
    DeleteObject(bgbr);

    COLORREF fill = WF_CLR_CARD;
    COLORREF bdr = WF_CLR_INPUT_BDR;
    COLORREF txt = WF_CLR_TEXT;
    int rad = wf_sc(6, dpi);

    if (style == WF_BTN_PRIMARY) {
        if (disabled) {
            fill = WF_CLR_BORDER;
            bdr = WF_CLR_BORDER;
            txt = WF_CLR_FAINT;
        } else if (pressed) {
            fill = WF_CLR_ACCENT_PRS;
            bdr = WF_CLR_ACCENT_PRS;
            txt = RGB(255, 255, 255);
        } else if (hovered) {
            fill = WF_CLR_ACCENT_HOV;
            bdr = WF_CLR_ACCENT_HOV;
            txt = RGB(255, 255, 255);
        } else {
            fill = WF_CLR_ACCENT;
            bdr = WF_CLR_ACCENT;
            txt = RGB(255, 255, 255);
        }
    } else if (style == WF_BTN_SOFT_ACCENT) {
        if (disabled) {
            fill = WF_CLR_CARD;
            bdr = WF_CLR_BORDER;
            txt = WF_CLR_FAINT;
        } else if (pressed) {
            fill = RGB(205, 224, 249);
            bdr = WF_CLR_ACCENT;
            txt = WF_CLR_ACCENT_PRS;
        } else if (hovered) {
            fill = WF_CLR_ACCENT_SOFT;
            bdr = WF_CLR_ACCENT;
            txt = WF_CLR_ACCENT_HOV;
        } else {
            fill = WF_CLR_ACCENT_TINT;
            bdr = RGB(147, 189, 240);
            txt = WF_CLR_ACCENT;
        }
    } else if (style == WF_BTN_LINK) {
        fill = pressed ? WF_CLR_ACCENT_SOFT : (hovered ? WF_CLR_ACCENT_TINT : bg_behind);
        bdr = fill;
        txt = disabled ? WF_CLR_FAINT : (hovered || pressed ? WF_CLR_ACCENT_HOV : WF_CLR_ACCENT);
    } else {
        if (disabled) {
            fill = WF_CLR_BG;
            bdr = WF_CLR_BORDER;
            txt = WF_CLR_FAINT;
        } else if (pressed) {
            fill = WF_CLR_BTN_PRS;
            bdr = RGB(176, 188, 204);
        } else if (hovered) {
            fill = WF_CLR_BTN_HOV;
            bdr = RGB(176, 188, 204);
        }
    }

    wf_fill_round_rect(hdc, &rc, rad, fill, bdr);

    if (focused && !disabled && style != WF_BTN_LINK) {
        RECT fr = rc;
        InflateRect(&fr, -2, -2);
        HPEN fpen = CreatePen(PS_SOLID, 1, style == WF_BTN_PRIMARY ? RGB(255, 255, 255) : WF_CLR_ACCENT);
        HGDIOBJ op = SelectObject(hdc, fpen);
        HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        RoundRect(hdc, fr.left, fr.top, fr.right, fr.bottom, rad - 1, rad - 1);
        SelectObject(hdc, op);
        SelectObject(hdc, ob);
        DeleteObject(fpen);
    }

    wchar_t label[128] = {0};
    GetWindowTextW(dis->hwndItem, label, 127);
    HFONT f = (HFONT)SendMessageW(dis->hwndItem, WM_GETFONT, 0, 0);
    HGDIOBJ of = f ? SelectObject(hdc, f) : NULL;
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, txt);
    DrawTextW(hdc, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (of) SelectObject(hdc, of);
}

#endif
