/*
 * Generates mods\DarkModeUI.zip: dark versions of the game's own UI art and layouts, recoloured pixel
 * by pixel from the files installed on this PC. No game art ships with the launcher.
 *
 * Native twin of scripts/build_dark_mode_mod.py; keep the rules and colours in sync.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <shlobj.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "miniz.h"
#include "dark_ui.h"
#include "mods.h"

#define BUILDER_VERSION "2" /* bump when rules or colours change, so existing zips are rebuilt */
#define STAMP_NAME "darkmode.txt" /* not under production/, so the mod installer ignores it */
#define PATH_CAP (MAX_PATH + 256)

static wchar_t g_dir[MAX_PATH];

/* ------------------------------------------------------------------------- */
/* Rules (generated from build_dark_mode_mod.py)                             */
/* ------------------------------------------------------------------------- */

enum {
    TF_KEEP, TF_INVERT, TF_INK, TF_TEXT, TF_TEXT_DISABLED, TF_RANK_BADGE, TF_FLAT, TF_NIGHT,
    TF_CARD_SHADED, TF_FLIP_LIGHTNESS, TF_SPEECH_BUBBLE, TF_STORY_CELL, TF_FRAME
};

typedef struct {
    const char *re; /* first rule matching the sprite name wins */
    int fn;
    uint32_t arg;
} rule_t;

static const rule_t k_rules_general[] = {
    { "scene/general/animation/", TF_KEEP, 0 },
    { "white_check$", TF_FLAT, 0x0B0C0F },
    { "bitmap_text-assets/(title_label_|unread|next_24_444444|latest_comic|ability_soul_ability|party_paramater_support_skill|voice_volume_b|time_small)", TF_INK, 0 },
    { "list_cell-assets/quest_select_story_label_444444|component-assets/transparent_carousel_arrow(_small)?_?444444", TF_INK, 0 },
    { "accordion_arrow_b|general_icon_arrow_up", TF_INK, 0 },
    { "bitmap_text-assets/(chapter_number|experience_gauge_level_max|status_|new(?!s)|banner_label|number_\\d+_size\\d+_f|cleared_border)", TF_KEEP, 0 },
    { "bitmap_text-assets/\\w*_gray", TF_TEXT_DISABLED, 0 },
    { "bitmap_text-assets/", TF_TEXT, 0 },
    { "decoration-assets/(bottom_|dialog_|top_right|character_top_button|flipper_border)|wheel[12]$|dialog_deco2", TF_FLAT, 0x34373F },
    { "balloon-assets/\\w*alpha80", TF_SPEECH_BUBBLE, 0 },
    { "balloon-assets/|town_balloon_a|town_choro_a|gacha_balloon", TF_INVERT, 0 },
    { "bg-assets/(colorffffff$|colorffffff_round\\d+$|color(0|1|2|3|4|5|6|8|e[a]?[38]|fc|ff9))", TF_KEEP, 0 },
    { "bg-assets/\\w*inner_?shadow", TF_CARD_SHADED, 0 },
    { "bg-assets/", TF_INVERT, 0 },
    { "border_box-assets/border_box_(fafafa|eaeaea|ffffff|transparent_(dddddd|333333)|4_)", TF_INVERT, 0 },
    { "circle-assets/color(fafafa|c9c9c9|000000_radius71)|circle_radius_fafafa", TF_INVERT, 0 },
    { "component-assets/(check_box_off_blank|party_group_tab|progress_stepper_background_inactive|switch_button_(locked|bg_locked)|slider_track_off)", TF_INVERT, 0 },
    { "fade-assets/(colorfafafa_left|shadow_white)", TF_FLAT, 0x121316 },
    { "thumbnail-assets/hollow|outside_bg_float_fafafa|general_base_inner_box|general_bg_sub|bg0101", TF_CARD_SHADED, 0 },
    { "fake_alpha_mask_fafafa|frame-assets/|gauge-assets/home_name_bg", TF_INVERT, 0 },
    { "gauge-assets/home_rank_bg", TF_RANK_BADGE, 0 },
    { "general_(base|bg_|btn_(base|side)|window_base|fill_(fafafa|cccccc|dddddd|bbbbbb|eaeaea)|dotline_base)", TF_INVERT, 0 },
    { "fill_cccccc_round2|dash_line|tab_base|list_icon_tile_bg|rhombus_tile_bg", TF_INVERT, 0 },
    { "header_footer-assets/(battery_frame|header_bg|footer_bg|footer_(center|left|right)_dis?abled|footer_\\w+_diabled)", TF_INVERT, 0 },
    { "label-assets/(list_cell_label_(left_)?colorfafafa|slope_colordddddd|party_attribute_label|party_name_label_bg|title_with_button_line)", TF_INVERT, 0 },
    { "level_up-assets/(lvup_card_over|lvup_popup)", TF_INVERT, 0 },
    { "list_cell-assets/quest_select_story_bg_", TF_STORY_CELL, 0 },
    { "quest_bg_panel|loading_bg_panel|tile-assets/", TF_INVERT, 0 },
    { "special_button-assets/(character_top_button_base|contents_guide_toast|home_feature_banner_bg|home_stage_node_(balloon|cover)|main_quest_guide_icon_background_home|shop_special_pack_gacha_rate|slope_button$|top_side_button_background)", TF_INVERT, 0 },
    { "thumbnail-assets/(item_white|item_short_white|party_empty_plus)", TF_KEEP, 0 },
    { "thumbnail-assets/(character_list|party)_\\w*frame(?!\\w*overlay)", TF_FRAME, 0 },
    { "vector_icon_color-assets/(ex_boost_empty|main_character_not_set|sub_progress_check_off)", TF_INVERT, 0 },
    { "thumbnail-assets/(\\w*frame\\w*|hollow\\w*|item_number_background|item_empty|item_short_empty|party_\\w*(tone|background|empty)\\w*|\\w*element_background\\w*|news_tile_bg|character_list_pattern)", TF_INVERT, 0 },
    { "vector_icon_color-assets/(arrow_|plus|minus|copy_|emotion|\\w*_inactive|\\w*disabled?)", TF_INK, 0 },
    { "pixelart-assets/background_town_hall", TF_NIGHT, 0 },
    { NULL, 0, 0 }
};
static const rule_t k_rules_chapter_select[] = {
    { "(top|bottom)_line|light_gradation|_not_selected", TF_INVERT, 0 },
    { NULL, 0, 0 }
};
static const rule_t k_rules_character[] = {
    { "background", TF_NIGHT, 0 },
    { "-assets/(status_frame|type_label_bg|leader_attack_bg)", TF_INVERT, 0 },
    { NULL, 0, 0 }
};
static const rule_t k_rules_login_bonus[] = {
    { "week_balloon_frame|period_bg|next_thumbnail_box", TF_INVERT, 0 },
    { NULL, 0, 0 }
};
static const rule_t k_rules_player_profile[] = {
    { "player_profile-assets/background|player_profile_share-assets/frame", TF_FLIP_LIGHTNESS, 0 },
    { "profile_background|\\w+_count_label", TF_INVERT, 0 },
    { NULL, 0, 0 }
};
static const rule_t k_rules_stage_select[] = {
    { "main_quest_guide_icon_background", TF_INVERT, 0 },
    { "radial_fade", TF_FLAT, 0x121316 },
    { NULL, 0, 0 }
};
static const rule_t k_rules_town[] = {
    { "\\.gen/town_balloon/|character_(background_decoration|border)", TF_INVERT, 0 },
    { NULL, 0, 0 }
};
static const rule_t k_rules_encyclopedia[] = {
    { "keyword_list_all_header_background", TF_NIGHT, 0 },
    { NULL, 0, 0 }
};

static const struct { const char *path; const rule_t *rules; } k_sheets[] = {
    { "scene/general/sprite_sheet", k_rules_general },
    { "scene/general/sprite_sheet_lang", k_rules_general },
    { "scene/general/sprite_sheet_minimal", k_rules_general },
    { "scene/chapter_select/sprite_sheet", k_rules_chapter_select },
    { "scene/character/sprite_sheet", k_rules_character },
    { "scene/login_bonus/sprite_sheet", k_rules_login_bonus },
    { "scene/player_profile/sprite_sheet", k_rules_player_profile },
    { "scene/stage_select/sprite_sheet", k_rules_stage_select },
    { "scene/town/sprite_sheet", k_rules_town },
    { "scene/encyclopedia/sprite_sheet", k_rules_encyclopedia },
};

/* Layouts holding tinted white surfaces. File names are hashes of fixed asset paths, so they do not
 * change between game versions; build_dark_mode_mod.py finds them by scanning everything. */
static const char *const k_layouts[] = {
    "android_upload/09/5d8c08c99b50aecd46d204aef9dac23d3aee01",
    "android_upload/16/b07eefc9c02a555f7a6869298ef16f917e861a",
    "android_upload/35/5740e4db5b92b2740212bd8270ecc02f570697",
    "android_upload/3d/fae3992191a8313f0d9b3d8e3dcd1e536aa3d3",
    "android_upload/5a/1498b4acfebeace07c81c500ed1076873595ed",
    "android_upload/78/6155e395cc0eb8fcee209b8084c7e0ef7fd398",
    "android_upload/a9/726eb0cda7a61856e770f3e981154535367b71",
    "android_upload/c0/247a286d2db28173598216b7ce115f23b92b1f",
    "android_upload/c4/71945a2930676e7b6bc2e6e73497689f416c5d",
    "android_upload/d7/dfcb92ff3a7fa6fe8a7daec8d2512e0d7f62f6",
    "android_upload/de/2daffde7b142bb440fb3a1b229e2fa28e25c4b",
    "android_upload/e9/1b447a8f3c6a2b74996b8b1e36885b6a306464",
    "android_upload/f8/524da653670b72b8a8052bab68fb8c36ee9c92",
    "android_upload/fa/6fe6bf547a9a677538f99567dcd153488e3673",
    "bundle/05/a58961b0811dcab57ee3df510c000518eb9be2",
    "bundle/26/8f6b0a71f0c4f229bdbf356d550e677badce64",
    "bundle/62/45ca9bb2e69b3ff50c06f838be87a9be84c8ec",
    "bundle/74/b201e4837c9a649ffc318fc514b60f0063ccc9",
    "upload/0a/2e4ce1e3650669daeb64596b8b6de33c0e45f6",
    "upload/0f/5e20f998dea30f930d52f9ace3735fee02894d",
    "upload/15/8733508058000506cebbdf15a3f6070842e65c",
    "upload/18/92c4ca72c66a04c89d359b4339e388d3e4bc6a",
    "upload/19/529b57e9dd02746eb0b2bca77e79b8309484a2",
    "upload/1b/3f2fb3f12612cdf96c3940d86e61b271ba0d05",
    "upload/23/ccfb5e6625ab781eb774302491a4cdbd8905d9",
    "upload/25/738f69dd09f3e7861a061fae7f2410ada34bbb",
    "upload/3b/8367844d0eede60bd7024592129a4d4c9d8a58",
    "upload/3d/28506d1cf0937abf92f3de5374acf3e42361fc",
    "upload/49/611df7096bbb86e4c991bb0567212d042f6426",
    "upload/4d/198e75cd785aff9f6e9cad7f3aec588ba16b97",
    "upload/50/ce3a7fccf22d46c9120087dab0420bef359aae",
    "upload/52/f9ea06d785d3b0dc63e1a37872ad9f7ea50b54",
    "upload/55/15eea19fc57227ebce34bfbe9c327f3e2fee54",
    "upload/5a/7966aa3f8d08a0ee2379ee97449472eb7c5f84",
    "upload/5b/2ea0463d9eb57a44ea4490d58debb4ec18d9d4",
    "upload/5d/5072c9ac196639002e6d7d56c99df1aae348df",
    "upload/5d/cfdf97d03995faf140753948469501f946e6af",
    "upload/5f/8605b79f64e2e9bb5cc04009f560f3ea3f3383",
    "upload/69/bd2d75bfbb4bcb55f9fac5de496c206445c10d",
    "upload/6c/3bdafd1cca985213fba1bf3a1bb5e41d3f16ec",
    "upload/6c/7ab448ef6d26f056df284c687c814b1982c4d9",
    "upload/79/6fc60d63018c84955182e70d6c368f69354fb2",
    "upload/91/3a069be0c985fb7e89bd0d4a1077b6657908c5",
    "upload/a1/f8fc987e920f8ccaf69fdc535cc871ab58baea",
    "upload/a4/007d1ef5b21674f840935ef8eb3f4c8113bbd0",
    "upload/ab/7e33900714d4f2a7c65d0e5bd011303be94f9b",
    "upload/c6/dc90811a08c3ebc228df4077c97338b3979ef1",
    "upload/cd/26ae2d0abbd3f5cebe7f426aa951031885b717",
    "upload/d3/558e71873792173c1884d524cd036019956a57",
    "upload/e2/675413c4cc45b980807c718d81f81eec2d88d7",
    "upload/ee/e6031ff47ee13b370b188b75c93e14fae5b134",
    "upload/f6/9d1f0c9690f6fdc5baa84dd8f69d498f22e73c",
    "upload/f9/b6ec7e34be7cbb09b02b4ac7161cde7807dac0",
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const char *const k_buckets[] = {
    "bundle", "medium_bundle", "medium_upload", "upload", "android_medium_upload", "android_upload"
};
static const char k_tintable[] =
    "bg-assets/colorffffff(_round\\d+)?$|general_fill_ffffff|label-assets/|general_dot_gradation|water_mark|general_btnmask_base|"
    "circle-assets/colorffffff";

/* ------------------------------------------------------------------------- */
/* Minimal regex: literals . \w \d [..] (a|b) (..)? (?!..) $ and * + ? on single characters */
/* ------------------------------------------------------------------------- */

typedef struct re_cont {
    const char *p, *pe;
    const struct re_cont *next;
} re_cont_t;

static const char *re_atom_end(const char *p, const char *pe) {
    if (*p == '\\') return p + 2;
    if (*p == '[') { while (p < pe && *p != ']') p++; return p + 1; }
    if (*p == '(') {
        int depth = 0;
        while (p < pe) {
            if (*p == '(') depth++;
            else if (*p == ')' && --depth == 0) return p + 1;
            p = (*p == '(' || *p == ')') ? p + 1 : re_atom_end(p, pe);
        }
        return pe;
    }
    return p + 1;
}

static int re_char(const char *p, const char *end, char c) {
    if (!c) return 0;
    int digit = c >= '0' && c <= '9';
    if (*p == '\\') {
        if (p[1] == 'd') return digit;
        if (p[1] == 'w') return digit || c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        return c == p[1];
    }
    if (*p == '[') return memchr(p + 1, c, (size_t)(end - p) - 2) != NULL;
    return *p == '.' || *p == c;
}

static int re_alts(const char *p, const char *pe, const char *s, const re_cont_t *k);

static int re_seq(const char *p, const char *pe, const char *s, const re_cont_t *k) {
    if (p >= pe) return k ? re_seq(k->p, k->pe, s, k->next) : 1;
    if (*p == '$') return !*s && re_seq(p + 1, pe, s, k);
    const char *q = re_atom_end(p, pe);
    char quant = q < pe ? *q : 0;
    if (*p == '(') {
        if (p[1] == '?') return !re_alts(p + 3, q - 1, s, NULL) && re_seq(q, pe, s, k); /* (?!..) */
        re_cont_t c = { quant == '?' ? q + 1 : q, pe, k };
        return re_alts(p + 1, q - 1, s, &c) || (quant == '?' && re_seq(q + 1, pe, s, k));
    }
    if (quant != '*' && quant != '+' && quant != '?') return re_char(p, q, *s) && re_seq(q, pe, s + 1, k);
    size_t n = 0, min = quant == '+', max = quant == '?' ? 1 : (size_t)-1;
    while (n < max && re_char(p, q, s[n])) n++;
    for (;; n--) {
        if (n < min) return 0;
        if (re_seq(q + 1, pe, s + n, k)) return 1;
        if (n == 0) return 0;
    }
}

static int re_alts(const char *p, const char *pe, const char *s, const re_cont_t *k) {
    const char *q = p;
    for (;;) {
        while (q < pe && *q != '|') q = re_atom_end(q, pe);
        if (re_seq(p, q, s, k)) return 1;
        if (q >= pe) return 0;
        p = ++q;
    }
}

static int re_search(const char *re, const char *s) {
    const char *end = re + strlen(re);
    do {
        if (re_alts(re, end, s, NULL)) return 1;
    } while (*s++);
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Colour transforms                                                         */
/* ------------------------------------------------------------------------- */

typedef struct { float r, g, b, a; } px_t;

/* input luminance -> dark theme colour */
static const double k_ramp_l[10] = { 0, 0x44, 0x66, 0x80, 0xAA, 0xC9, 0xDD, 0xEA, 0xFA, 255 };
static const uint32_t k_ramp_c[10] = {
    0xF6F7F9, 0xECEDF0, 0xC3C6CD, 0x9A9EA8, 0x5F636D, 0x464A53, 0x363942, 0x2A2C33, 0x202227, 0x202227
};
#define CARD 0x202227

static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double chan(uint32_t c, int i) { return (double)(c >> (16 - 8 * i) & 255); }
static double lum(const px_t *p) { return p->r * .299 + p->g * .587 + p->b * .114; }

static void ramp(double l, double out[3]) {
    int i = 0;
    while (i < 8 && l > k_ramp_l[i + 1]) i++;
    double t = clamp((l - k_ramp_l[i]) / (k_ramp_l[i + 1] - k_ramp_l[i]), 0, 1);
    for (int c = 0; c < 3; c++) out[c] = chan(k_ramp_c[i], c) * (1 - t) + chan(k_ramp_c[i + 1], c) * t;
}

static double neutral_weight(const px_t *p, double lo, double hi) {
    double mx = fmax(p->r, fmax(p->g, p->b)), mn = fmin(p->r, fmin(p->g, p->b));
    return clamp((hi - (mx - mn)) / (hi - lo), 0, 1);
}

static void blend(px_t *p, const double c[3], double w) {
    p->r = (float)(c[0] * w + p->r * (1 - w));
    p->g = (float)(c[1] * w + p->g * (1 - w));
    p->b = (float)(c[2] * w + p->b * (1 - w));
}

/* White surface -> dark card, dark ink -> light. Translucent dark pixels are shadows: kept. */
static void px_invert(px_t *p) {
    double l = lum(p), c[3], solid = clamp((p->a - 235) / 18, 0, 1);
    ramp(l, c);
    for (int i = 0; i < 3; i++) c[i] = c[i] * solid + l / 255 * chan(CARD, i) * (1 - solid);
    blend(p, c, neutral_weight(p, 22, 60));
}

static int cmp_float(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

/* Median luminance of the opaque (and optionally neutral) pixels; -1 when there are none. */
static double median_lum(const px_t *px, size_t n, int neutral_only) {
    float *v = (float *)malloc((n ? n : 1) * sizeof(float));
    size_t m = 0;
    if (!v) return -1;
    for (size_t i = 0; i < n; i++) {
        if (px[i].a > 200 && (!neutral_only || neutral_weight(&px[i], 22, 60) > .5)) v[m++] = (float)lum(&px[i]);
    }
    qsort(v, m, sizeof(float), cmp_float);
    double r = m ? (v[(m - 1) / 2] + v[m / 2]) / 2.0 : -1;
    free(v);
    return r;
}

static void transform(px_t *px, size_t n, int fn, uint32_t arg) {
    double base[3] = { 0, 0, 0 }, ref = 0;
    if (fn == TF_TEXT) {
        /* Baked labels: flip dark ink with a white outline, leave plain white lettering alone */
        size_t solid = 0, dark = 0;
        for (size_t i = 0; i < n; i++) {
            if (px[i].a <= 200) continue;
            solid++;
            if (lum(&px[i]) < 0x60 && neutral_weight(&px[i], 22, 60) > .5) dark++;
        }
        if ((double)dark <= .06 * (double)(solid ? solid : 1)) return;
        fn = TF_INVERT;
    } else if (fn == TF_CARD_SHADED) {
        /* Cards with baked shadows: tint the card colour, so shadows stay darker than the card */
        ref = median_lum(px, n, 0);
        if (ref <= 0) return;
        ramp(ref, base);
    }
    for (size_t i = 0; i < n; i++) {
        px_t *p = &px[i];
        double l = lum(p), c[3];
        switch (fn) {
        case TF_INVERT:
            px_invert(p);
            break;
        case TF_INK: /* dark glyphs on transparency -> light */
            ramp(l, c);
            blend(p, c, neutral_weight(p, 22, 60));
            break;
        case TF_TEXT_DISABLED: { /* grey ink with a white outline -> dimmed ink with a dark outline */
            double t = clamp((l - 0xBB) / (0xF0 - 0xBB), 0, 1);
            for (int k = 0; k < 3; k++) c[k] = chan(0x6E727C, k) * (1 - t) + chan(CARD, k) * t;
            blend(p, c, 1);
            break;
        }
        case TF_RANK_BADGE: { /* like invert, but the 0x333333 gauge track stays a dark track */
            double ring = p->a > 200 ? clamp((0x40 - l) / 6, 0, 1) : 0;
            px_invert(p);
            for (int k = 0; k < 3; k++) c[k] = chan(0x3D414B, k);
            blend(p, c, ring);
            break;
        }
        case TF_FLAT:
            for (int k = 0; k < 3; k++) c[k] = chan(arg, k);
            blend(p, c, 1);
            break;
        case TF_NIGHT: { /* every pixel keeps its place and hue, only its brightness moves */
            static const double cool[3] = { .93, .97, 1.12 };
            double v[3] = { p->r, p->g, p->b };
            double sat = (fmax(v[0], fmax(v[1], v[2])) - fmin(v[0], fmin(v[1], v[2]))) / 255;
            if (l < 1) l = 1;
            double lit = (12 + 62 * pow(l / 255, 4)) * (1 + 1.1 * sat), w = clamp((l - 0x50) / 0x50, 0, 1);
            for (int k = 0; k < 3; k++) c[k] = v[k] / l * lit * cool[k] * w + v[k] * .75 * (1 - w);
            blend(p, c, 1);
            break;
        }
        case TF_CARD_SHADED: {
            double t = clamp(l / ref, 0, 1.1);
            for (int k = 0; k < 3; k++) c[k] = base[k] * t * t;
            blend(p, c, 1);
            break;
        }
        case TF_FLIP_LIGHTNESS: { /* pale artwork -> deep version of the same hues */
            double v[3] = { p->r, p->g, p->b };
            double off = 255 - fmax(v[0], fmax(v[1], v[2])) - fmin(v[0], fmin(v[1], v[2]));
            for (int k = 0; k < 3; k++) c[k] = chan(0x181A1F, k) + (v[k] + off) * .7;
            blend(p, c, 1);
            break;
        }
        case TF_SPEECH_BUBBLE: /* built from 80% opaque pieces whose overlaps show as seams on dark */
            px_invert(p);
            p->a = (float)fmin(p->a / .8, 255);
            break;
        case TF_STORY_CELL: { /* only the white middle goes dark */
            px_t q = *p;
            double w = neutral_weight(p, 8, 24);
            px_invert(&q);
            c[0] = q.r; c[1] = q.g; c[2] = q.b;
            blend(p, c, w);
            break;
        }
        case TF_FRAME: { /* white frames go dark; the dark hairline around the portrait stays dark */
            px_t q = *p;
            px_invert(&q);
            c[0] = q.r; c[1] = q.g; c[2] = q.b;
            blend(p, c, clamp((l - 0x70) / 0x30, 0, 1));
            break;
        }
        default:
            break;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Buffers and raw deflate                                                   */
/* ------------------------------------------------------------------------- */

typedef struct { uint8_t *p; size_t len, cap; int oom; } dbuf_t;

static void db_put(dbuf_t *b, const void *src, size_t n) {
    if (b->oom) return;
    if (b->len + n > b->cap) {
        size_t nc = (b->len + n) * 2 + 256;
        uint8_t *np = (uint8_t *)realloc(b->p, nc);
        if (!np) { b->oom = 1; return; }
        b->p = np;
        b->cap = nc;
    }
    if (n) memcpy(b->p + b->len, src, n);
    b->len += n;
}
static void db_u8(dbuf_t *b, unsigned v) { uint8_t c = (uint8_t)v; db_put(b, &c, 1); }

/* ------------------------------------------------------------------------- */
/* AMF3                                                                      */
/* ------------------------------------------------------------------------- */

typedef struct block { struct block *next; size_t used; uint8_t data[65536 - 32]; } block_t;
typedef struct { block_t *head; } arena_t;

static void *ar_alloc(arena_t *a, size_t n) {
    n = (n + 15) & ~(size_t)15;
    if (n > sizeof(a->head->data)) return NULL;
    if (!a->head || a->head->used + n > sizeof(a->head->data)) {
        block_t *b = (block_t *)malloc(sizeof(block_t));
        if (!b) return NULL;
        b->next = a->head;
        b->used = 0;
        a->head = b;
    }
    void *p = a->head->data + a->head->used;
    a->head->used += n;
    memset(p, 0, n);
    return p;
}

static void ar_free(arena_t *a) {
    while (a->head) { block_t *n = a->head->next; free(a->head); a->head = n; }
}

typedef struct { const char *p; uint32_t len; } str_t;
typedef struct member member_t;
typedef struct { /* t is the AMF3 type marker; arrays and objects list their children in `first` */
    int t;
    int32_t i;
    double d;
    str_t s;
    member_t *first;
} val_t;
struct member { str_t key; val_t *v; member_t *next; };

typedef struct { uint32_t n, dynamic; str_t *names; } traits_t;
typedef struct {
    const uint8_t *b;
    size_t len, p, max; /* max = capacity of the reference tables */
    int err, depth;
    arena_t *ar;
    str_t *strs; size_t nstrs;
    val_t **objs; size_t nobjs;
    traits_t *tr; size_t ntr;
} amf_t;

static unsigned amf_u8(amf_t *r) {
    if (r->err || r->p >= r->len) { r->err = 1; return 0; }
    return r->b[r->p++];
}

static uint32_t amf_u29(amf_t *r) {
    uint32_t v = 0;
    for (int i = 0; i < 3; i++) {
        unsigned c = amf_u8(r);
        v = v << 7 | (c & 127);
        if (c < 128) return v;
    }
    return v << 8 | amf_u8(r);
}

static str_t amf_str(amf_t *r) {
    str_t s = { "", 0 };
    uint32_t h = amf_u29(r);
    if (r->err) return s;
    if (!(h & 1)) {
        if ((h >> 1) >= r->nstrs) { r->err = 1; return s; }
        return r->strs[h >> 1];
    }
    if (h == 1) return s;
    if ((h >> 1) > r->len - r->p || r->nstrs >= r->max) { r->err = 1; return s; }
    s.p = (const char *)r->b + r->p;
    s.len = h >> 1;
    r->p += s.len;
    r->strs[r->nstrs++] = s;
    return s;
}

static val_t *amf_read(amf_t *r);

static member_t *amf_member(amf_t *r, val_t *o, member_t **tail, str_t key) {
    member_t *m = (member_t *)ar_alloc(r->ar, sizeof(*m));
    if (!m) { r->err = 1; return NULL; }
    m->key = key;
    m->v = amf_read(r);
    if (*tail) (*tail)->next = m;
    else o->first = m;
    *tail = m;
    return m;
}

static val_t *amf_read(amf_t *r) {
    val_t *v = (val_t *)ar_alloc(r->ar, sizeof(*v));
    if (!v || r->depth > 200) { r->err = 1; return v; }
    v->t = (int)amf_u8(r);
    if (r->err || v->t < 4) return v;
    if (v->t == 4) {
        uint32_t u = amf_u29(r);
        v->i = (u >> 28) ? (int32_t)u - (1 << 29) : (int32_t)u;
    } else if (v->t == 5) {
        uint8_t le[8];
        for (int i = 7; i >= 0; i--) le[i] = (uint8_t)amf_u8(r);
        memcpy(&v->d, le, 8);
    } else if (v->t == 6) {
        v->s = amf_str(r);
    } else if (v->t == 9 || v->t == 10) {
        member_t *tail = NULL;
        uint32_t h = amf_u29(r);
        if (r->err) return v;
        if (!(h & 1)) {
            if ((h >> 1) >= r->nobjs) { r->err = 1; return v; }
            return r->objs[h >> 1];
        }
        traits_t t = {0};
        if (v->t == 10) {
            if (!(h & 2)) {
                if ((h >> 2) >= r->ntr) { r->err = 1; return v; }
                t = r->tr[h >> 2];
            } else {
                if ((h & 4) || amf_str(r).len) { r->err = 1; return v; } /* externalizable / typed */
                t.dynamic = h & 8;
                t.n = h >> 4;
                if (t.n > 1024 || r->ntr >= r->max || !(t.names = (str_t *)ar_alloc(r->ar, (t.n + 1) * sizeof(str_t)))) {
                    r->err = 1;
                    return v;
                }
                for (uint32_t i = 0; i < t.n; i++) t.names[i] = amf_str(r);
                r->tr[r->ntr++] = t;
            }
        }
        if (r->nobjs >= r->max) { r->err = 1; return v; }
        r->objs[r->nobjs++] = v;
        r->depth++;
        str_t none = { "", 0 };
        if (v->t == 9) {
            if (amf_str(r).len) r->err = 1; /* associative array */
            for (uint32_t i = 0; i < (h >> 1) && !r->err; i++) amf_member(r, v, &tail, none);
        } else {
            for (uint32_t i = 0; i < t.n && !r->err; i++) amf_member(r, v, &tail, t.names[i]);
            while (t.dynamic && !r->err) {
                str_t k = amf_str(r);
                if (!k.len || r->err) break;
                amf_member(r, v, &tail, k);
            }
        }
        r->depth--;
    } else {
        r->err = 1;
    }
    return v;
}

/* Parses one AMF3 value; it lives in `ar` and points into `b`. */
/* Every table entry takes at least 2 bytes of input, which bounds the tables. */
static val_t *amf_parse(const uint8_t *b, size_t len, arena_t *ar) {
    amf_t r = { b, len, 0, len / 2 + 1, 0, 0, ar, NULL, 0, NULL, 0, NULL, 0 };
    r.strs = (str_t *)malloc(r.max * sizeof(str_t));
    r.objs = (val_t **)malloc(r.max * sizeof(val_t *));
    r.tr = (traits_t *)malloc(r.max * sizeof(traits_t));
    val_t *v = (r.strs && r.objs && r.tr) ? amf_read(&r) : NULL;
    free(r.strs);
    free(r.objs);
    free(r.tr);
    return r.err ? NULL : v;
}

static val_t *get(const val_t *o, const char *key) {
    if (!o || o->t != 10) return NULL;
    size_t n = strlen(key);
    for (member_t *m = o->first; m; m = m->next) {
        if (m->key.len == n && memcmp(m->key.p, key, n) == 0) return m->v;
    }
    return NULL;
}

static int num(const val_t *v, int *out) {
    if (!v || (v->t != 4 && v->t != 5)) return 0;
    *out = v->t == 4 ? v->i : (int)v->d;
    return 1;
}

#define STR_SLOTS 131072
typedef struct { dbuf_t out; str_t *slots; uint32_t *idx; uint32_t count; int first; } enc_t;

static void enc_u29(enc_t *e, uint32_t n) {
    n &= 0x1FFFFFFF;
    if (n >= 0x200000) {
        db_u8(&e->out, n >> 22 | 128); db_u8(&e->out, (n >> 15 & 127) | 128);
        db_u8(&e->out, (n >> 8 & 127) | 128); db_u8(&e->out, n & 255);
        return;
    }
    if (n >= 0x4000) db_u8(&e->out, n >> 14 | 128);
    if (n >= 0x80) db_u8(&e->out, (n >> 7 & 127) | 128);
    db_u8(&e->out, n & 127);
}

static void enc_str(enc_t *e, str_t s) {
    if (s.len) {
        uint32_t h = 2166136261u;
        for (uint32_t i = 0; i < s.len; i++) h = (h ^ (uint8_t)s.p[i]) * 16777619u;
        for (h %= STR_SLOTS; e->slots[h].len; h = (h + 1) % STR_SLOTS) {
            if (e->slots[h].len == s.len && memcmp(e->slots[h].p, s.p, s.len) == 0) {
                enc_u29(e, e->idx[h] << 1);
                return;
            }
        }
        if (e->count >= STR_SLOTS / 2) { e->out.oom = 1; return; }
        e->slots[h] = s;
        e->idx[h] = e->count++;
    }
    enc_u29(e, s.len << 1 | 1);
    db_put(&e->out, s.p, s.len);
}

static void enc_val(enc_t *e, const val_t *v) {
    static const str_t none = { "", 0 };
    db_u8(&e->out, v->t ? (unsigned)v->t : 1); /* undefined -> null */
    if (v->t == 4) {
        enc_u29(e, (uint32_t)v->i);
    } else if (v->t == 5) {
        uint8_t le[8];
        memcpy(le, &v->d, 8);
        for (int i = 7; i >= 0; i--) db_u8(&e->out, le[i]);
    } else if (v->t == 6) {
        enc_str(e, v->s);
    } else if (v->t == 9) {
        uint32_t n = 0;
        for (member_t *m = v->first; m; m = m->next) n++;
        enc_u29(e, n << 1 | 1);
        enc_str(e, none);
        for (member_t *m = v->first; m; m = m->next) enc_val(e, m->v);
    } else if (v->t == 10) {
        enc_u29(e, e->first ? 0x0B : 1); /* one anonymous dynamic trait, then references to it */
        if (e->first) enc_str(e, none);
        e->first = 0;
        for (member_t *m = v->first; m; m = m->next) { enc_str(e, m->key); enc_val(e, m->v); }
        enc_str(e, none);
    }
}

static uint8_t *amf_encode(const val_t *v, size_t *len) {
    enc_t e = { {0}, NULL, NULL, 0, 1 };
    e.slots = (str_t *)calloc(STR_SLOTS, sizeof(str_t));
    e.idx = (uint32_t *)malloc(STR_SLOTS * sizeof(uint32_t));
    if (e.slots && e.idx) enc_val(&e, v);
    else e.out.oom = 1;
    free(e.slots);
    free(e.idx);
    if (e.out.oom) { free(e.out.p); return NULL; }
    *len = e.out.len;
    return e.out.p;
}

/* ------------------------------------------------------------------------- */
/* Layout tints                                                              */
/* ------------------------------------------------------------------------- */

static uint32_t tint(uint32_t c, int is_label, int keep_white) {
    int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    int mx = max(r, max(g, b)), mn = min(r, min(g, b));
    if (mx - mn > 12) return c;
    if (is_label && mx < 0x60) return 0x3A3D45;
    if (mn < 0xA0) return c;
    if (keep_white && r == 255) return c; /* tinted at runtime */
    double m[3];
    ramp((r + g + b) / 3.0, m);
    return (uint32_t)m[0] << 16 | (uint32_t)m[1] << 8 | (uint32_t)m[2];
}

static int relayout(val_t *root, arena_t *ar) {
    int n = 0;
    val_t *layouts = get(root, "layouts");
    if (!layouts || layouts->t != 9) return 0;
    for (member_t *l = layouts->first; l; l = l->next) {
        val_t *bitmaps = get(get(l->v, "children"), "bitmaps");
        if (!bitmaps || bitmaps->t != 9) continue;
        for (member_t *bm = bitmaps->first; bm; bm = bm->next) {
            val_t *attr = get(bm->v, "attributes"), *path = get(attr, "path"), *col = get(attr, "color");
            char p[512];
            if (!path || path->t != 6 || path->s.len >= sizeof(p)) continue;
            memcpy(p, path->s.p, path->s.len);
            p[path->s.len] = 0;
            if (!re_search(k_tintable, p)) continue;
            int is_label = strstr(p, "label-assets/") != NULL;
            int keep_white = is_label || strstr(p, "btnmask");
            if (col && col->t == 6 && col->s.len < 16) {
                char h[16] = {0};
                memcpy(h, col->s.p, col->s.len);
                uint32_t c = (uint32_t)strtoul(h, NULL, 16), d = tint(c, is_label, keep_white);
                char *s = d != c ? (char *)ar_alloc(ar, 16) : NULL;
                if (s) {
                    col->s.len = (uint32_t)snprintf(s, 16, "0x%06X", (unsigned)d);
                    col->s.p = s;
                    n++;
                }
            }
            val_t *frames = get(bm->v, "frames");
            for (member_t *f = frames && frames->t == 9 ? frames->first : NULL; f; f = f->next) {
                val_t *fc = get(f->v, "color");
                int c;
                if (!num(fc, &c)) continue;
                uint32_t d = tint((uint32_t)c, is_label, keep_white);
                if (d != (uint32_t)c) { fc->t = 4; fc->i = (int32_t)d; n++; }
            }
        }
    }
    return n;
}

/* ------------------------------------------------------------------------- */
/* PNG (8-bit RGBA, not interlaced: the only kind the atlases use)           */
/* ------------------------------------------------------------------------- */

typedef struct { int w, h; uint8_t *px; } image_t;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static int paeth(int a, int b, int c) {
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

static int predict(int f, int a, int b, int c) {
    return f == 1 ? a : f == 2 ? b : f == 3 ? (a + b) / 2 : f == 4 ? paeth(a, b, c) : 0;
}

static int png_decode(const uint8_t *d, size_t len, image_t *im) {
    dbuf_t z = {0};
    uint8_t *raw = NULL;
    memset(im, 0, sizeof(*im));
    if (len < 33 || memcmp(d + 12, "IHDR", 4) != 0 || d[24] != 8 || d[25] != 6 || d[28] != 0) return 0;
    uint32_t w = be32(d + 16), h = be32(d + 20);
    if (!w || !h || w > 16384 || h > 16384) return 0;
    for (size_t p = 8; p + 12 <= len;) {
        uint32_t n = be32(d + p);
        if (n > len - p - 12) break;
        if (memcmp(d + p + 4, "IDAT", 4) == 0) db_put(&z, d + p + 8, n);
        p += (size_t)n + 12;
    }
    size_t stride = (size_t)w * 4;
    mz_ulong got = (mz_ulong)((stride + 1) * h);
    int ok = !z.oom && (raw = (uint8_t *)malloc((stride + 1) * h)) && (im->px = (uint8_t *)malloc(stride * h)) &&
             mz_uncompress(raw, &got, z.p, (mz_ulong)z.len) == MZ_OK && got == (stride + 1) * h;
    for (uint32_t y = 0; ok && y < h; y++) {
        const uint8_t *s = raw + (stride + 1) * y;
        uint8_t *o = im->px + stride * y, *up = y ? o - stride : NULL;
        int f = *s++;
        if (f > 4) ok = 0;
        for (size_t x = 0; ok && x < stride; x++) {
            o[x] = (uint8_t)(s[x] + predict(f, x >= 4 ? o[x - 4] : 0, up ? up[x] : 0, up && x >= 4 ? up[x - 4] : 0));
        }
    }
    free(raw);
    free(z.p);
    if (!ok) { free(im->px); im->px = NULL; return 0; }
    im->w = (int)w;
    im->h = (int)h;
    return 1;
}

static void png_chunk(dbuf_t *o, const char *type, const uint8_t *d, size_t n) {
    uint8_t be[4] = { (uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n };
    db_put(o, be, 4);
    size_t at = o->len;
    db_put(o, type, 4);
    db_put(o, d, n);
    if (o->oom) return;
    uint32_t c = (uint32_t)mz_crc32(MZ_CRC32_INIT, o->p + at, n + 4);
    for (int i = 0; i < 4; i++) be[i] = (uint8_t)(c >> (24 - 8 * i));
    db_put(o, be, 4);
}

static uint8_t *png_encode(const image_t *im, size_t *len) {
    size_t stride = (size_t)im->w * 4, total = (stride + 1) * (size_t)im->h;
    uint8_t *raw = (uint8_t *)malloc(total), *best = (uint8_t *)malloc(stride), *cur = (uint8_t *)malloc(stride);
    mz_ulong zl = mz_compressBound((mz_ulong)total);
    uint8_t *z = (uint8_t *)malloc(zl);
    dbuf_t o = {0};
    int ok = raw && best && cur && z;
    for (int y = 0; ok && y < im->h; y++) {
        const uint8_t *s = im->px + stride * (size_t)y, *up = y ? s - stride : NULL;
        uint64_t best_sum = (uint64_t)-1;
        for (int f = 0; f < 5; f++) { /* usual heuristic: smallest sum of absolute differences */
            uint64_t sum = 0;
            for (size_t x = 0; x < stride; x++) {
                cur[x] = (uint8_t)(s[x] - predict(f, x >= 4 ? s[x - 4] : 0, up ? up[x] : 0, up && x >= 4 ? up[x - 4] : 0));
                sum += (uint64_t)abs((int8_t)cur[x]);
            }
            if (sum < best_sum) {
                uint8_t *t = best; best = cur; cur = t;
                best_sum = sum;
                raw[(stride + 1) * (size_t)y] = (uint8_t)f;
            }
        }
        memcpy(raw + (stride + 1) * (size_t)y + 1, best, stride);
    }
    if (ok && mz_compress2(z, &zl, raw, (mz_ulong)total, 6) == MZ_OK) {
        uint8_t hd[13] = { (uint8_t)(im->w >> 24), (uint8_t)(im->w >> 16), (uint8_t)(im->w >> 8), (uint8_t)im->w,
                           (uint8_t)(im->h >> 24), (uint8_t)(im->h >> 16), (uint8_t)(im->h >> 8), (uint8_t)im->h, 8, 6, 0, 0, 0 };
        db_put(&o, "\x89png\r\n\x1a\n", 8); /* the game stores the signature in lower case */
        png_chunk(&o, "IHDR", hd, 13);
        png_chunk(&o, "IDAT", z, zl);
        png_chunk(&o, "IEND", NULL, 0);
    } else {
        o.oom = 1;
    }
    free(raw); free(best); free(cur); free(z);
    if (o.oom) { free(o.p); return NULL; }
    *len = o.len;
    return o.p;
}

/* ------------------------------------------------------------------------- */
/* Atlas recolouring                                                         */
/* ------------------------------------------------------------------------- */

/* "scene/<x>/sprite_sheet[_xx]/name" -> "name" */
static const char *strip_sheet_prefix(const char *n) {
    if (strncmp(n, "scene/", 6) != 0) return n;
    const char *p = strchr(n + 6, '/');
    if (!p || strncmp(p, "/sprite_sheet", 13) != 0) return n;
    p += 13;
    if (*p == '_' && p[1] && p[2] && (p[3] == '-' || p[3] == '/')) p += 3;
    if (*p != '-' && *p != '/') return n;
    return *p == '/' ? p + 1 : p;
}

typedef struct { int x, y, w, h; const rule_t *rule; int box; } sprite_t;

static int recolour(image_t *im, val_t *atlas, const rule_t *rules) {
    size_t n = 0, cap = 0;
    int ok = 1;
    if (!atlas || atlas->t != 9) return 0;
    for (member_t *m = atlas->first; m; m = m->next) cap++;
    sprite_t *sp = (sprite_t *)calloc(cap + 1, sizeof(sprite_t));
    uint8_t *src = (uint8_t *)malloc((size_t)im->w * (size_t)im->h * 4);
    if (!sp || !src) { free(sp); free(src); return 0; }
    memcpy(src, im->px, (size_t)im->w * (size_t)im->h * 4);

    for (member_t *m = atlas->first; m && ok; m = m->next) {
        val_t *vn = get(m->v, "n");
        sprite_t s = {0};
        char name[512];
        /* w and h are the size inside the sheet, also for rotated sprites */
        if (!vn || vn->t != 6 || vn->s.len >= sizeof(name) || !num(get(m->v, "x"), &s.x) || !num(get(m->v, "y"), &s.y) ||
            !num(get(m->v, "w"), &s.w) || !num(get(m->v, "h"), &s.h) || s.x < 0 || s.y < 0 || s.w < 0 || s.h < 0 ||
            s.x > im->w || s.y > im->h || s.w > im->w - s.x || s.h > im->h - s.y) {
            ok = 0;
            break;
        }
        memcpy(name, vn->s.p, vn->s.len);
        name[vn->s.len] = 0;
        const char *nm = strip_sheet_prefix(name);
        for (const rule_t *r = rules; r->re && !s.rule; r++) if (re_search(r->re, nm)) s.rule = r;
        if (s.rule && s.rule->fn == TF_KEEP) s.rule = NULL;
        s.box = strstr(nm, "border_box") || strstr(nm, "check_box");
        size_t k = 0;
        while (k < n && (sp[k].x != s.x || sp[k].y != s.y || sp[k].w != s.w || sp[k].h != s.h)) k++;
        if (k == n) sp[n++] = s;
        else if (!sp[k].rule) sp[k].rule = s.rule; /* identical sprites share one rectangle */
    }

    for (size_t k = 0; ok && k < n; k++) {
        const sprite_t *s = &sp[k];
        if (!s->rule) continue;
        /* The packer repeats each sprite's edge 1px outwards; stretched sprites sample it. */
        for (int pad = 0; pad < 2; pad++) {
            int x0 = max(s->x - pad, 0), y0 = max(s->y - pad, 0);
            int x1 = min(s->x + s->w + pad, im->w), y1 = min(s->y + s->h + pad, im->h);
            size_t cnt = (size_t)(x1 - x0) * (size_t)(y1 - y0), i = 0;
            if (!pad && (s->rule->fn != TF_INVERT || s->box)) continue; /* only invert needs the check below */
            px_t *px = (px_t *)malloc((cnt + 1) * sizeof(px_t));
            if (!px) { ok = 0; break; }
            for (int y = y0; y < y1; y++) {
                const uint8_t *q = src + ((size_t)y * (size_t)im->w + (size_t)x0) * 4;
                for (int x = x0; x < x1; x++, q += 4, i++) {
                    px[i].r = q[0]; px[i].g = q[1]; px[i].b = q[2]; px[i].a = q[3];
                }
            }
            if (!pad) {
                double med = median_lum(px, cnt, 1);
                free(px);
                if (med >= 0 && med < 0x80) break; /* already a dark surface */
                continue;
            }
            transform(px, cnt, s->rule->fn, s->rule->arg);
            i = 0;
            for (int y = y0; y < y1; y++) {
                uint8_t *q = im->px + ((size_t)y * (size_t)im->w + (size_t)x0) * 4;
                for (int x = x0; x < x1; x++, q += 4, i++) {
                    q[0] = (uint8_t)clamp(px[i].r + .5, 0, 255);
                    q[1] = (uint8_t)clamp(px[i].g + .5, 0, 255);
                    q[2] = (uint8_t)clamp(px[i].b + .5, 0, 255);
                    q[3] = (uint8_t)clamp(px[i].a + .5, 0, 255);
                }
            }
            free(px);
        }
    }
    free(sp);
    free(src);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Game files                                                                */
/* ------------------------------------------------------------------------- */

static void sha1_hex(const char *s, char out[41]) {
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    uint8_t m[256] = {0};
    size_t n = strlen(s), total = (n + 9 + 63) / 64 * 64; /* asset paths are far shorter than 247 bytes */
    memcpy(m, s, n);
    m[n] = 0x80;
    m[total - 2] = (uint8_t)(n * 8 >> 8);
    m[total - 1] = (uint8_t)(n * 8);
    for (size_t o = 0; o < total; o += 64) {
        uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            w[i] = i < 16 ? be32(m + o + i * 4) : _rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
            uint32_t f = i < 20 ? ((b & c) | (~b & d)) + 0x5A827999 : i < 40 ? (b ^ c ^ d) + 0x6ED9EBA1
                       : i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC : (b ^ c ^ d) + 0xCA62C1D6;
            uint32_t t = _rotl(a, 5) + f + e + w[i];
            e = d; d = c; c = _rotl(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 5; i++) sprintf(out + i * 8, "%08x", (unsigned)h[i]);
}

static uint8_t *read_file(const wchar_t *path, size_t *len) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER sz;
    DWORD got = 0;
    uint8_t *b = NULL;
    if (f == INVALID_HANDLE_VALUE) return NULL;
    if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart < 512 << 20 && (b = (uint8_t *)malloc((size_t)sz.QuadPart))) {
        if (!ReadFile(f, b, (DWORD)sz.QuadPart, &got, NULL) || got != (DWORD)sz.QuadPart) { free(b); b = NULL; }
    }
    CloseHandle(f);
    *len = got;
    return b;
}

static int exists(const wchar_t *path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

typedef struct { mz_zip_archive z; uint8_t *data; int open; } zipmem_t;

static void zm_close(zipmem_t *z) {
    if (z->open) mz_zip_reader_end(&z->z);
    free(z->data);
    memset(z, 0, sizeof(*z));
}

static int zm_open(zipmem_t *z, const wchar_t *path) {
    size_t n;
    memset(z, 0, sizeof(*z));
    z->data = read_file(path, &n);
    z->open = z->data && mz_zip_reader_init_mem(&z->z, z->data, n, 0);
    if (!z->open) zm_close(z);
    return z->open;
}

typedef struct {
    wchar_t download[PATH_CAP]; /* ...\download */
    wchar_t asset[2][PATH_CAP]; /* extracted bundle.zip */
    wchar_t backup[PATH_CAP];   /* originals of files mods replaced; empty: not used */
    zipmem_t bundle;            /* bundle.zip next to the exe */
    zipmem_t old;               /* previous DarkModeUI.zip */
} source_t;

static void store_dir(int next_to_exe, wchar_t *out) {
    wchar_t appdata[MAX_PATH] = {0};
    if (next_to_exe || SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata) != S_OK) {
        swprintf(out, PATH_CAP, L"%ls", g_dir);
    } else {
        swprintf(out, PATH_CAP, L"%ls\\com.kakaogames.wdfp\\Local Store", appdata);
    }
}

static void file_path(wchar_t *out, const wchar_t *base, const char *rel) {
    swprintf(out, PATH_CAP, L"%ls\\production\\%hs", base, rel);
    for (wchar_t *c = out; *c; c++) if (*c == L'/') *c = L'\\';
}

/* rel = "<bucket>/<2 hex>/<38 hex>". bundle.zip comes first so sheets and their atlas tables always
 * match; the launcher's backups are the vanilla copies of other files that have mods applied. */
static int locate(source_t *s, const char *rel, wchar_t *path, int *zip_idx) {
    char name[256];
    snprintf(name, sizeof(name), "production/%s", rel);
    *zip_idx = -1;
    if (s->bundle.open && (*zip_idx = mz_zip_reader_locate_file(&s->bundle.z, name, NULL, 0)) >= 0) return 1;
    if (s->backup[0]) {
        file_path(path, s->backup, rel);
        if (exists(path)) return 1;
    }
    if (strstr(rel, "bundle/")) {
        for (int i = 0; i < 2; i++) {
            file_path(path, s->asset[i], rel);
            if (exists(path)) return 1;
        }
        return 0;
    }
    file_path(path, s->download, rel);
    return exists(path);
}

/* *dark is set when the file on disk is output of an earlier build (its backup is gone). */
static uint8_t *load(source_t *s, const char *rel, size_t *len, int *dark) {
    wchar_t path[PATH_CAP];
    char name[256];
    int zi;
    uint8_t *b;
    *dark = 0;
    if (!locate(s, rel, path, &zi)) return NULL;
    if (zi >= 0) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&s->bundle.z, (mz_uint)zi, &st) || !(b = (uint8_t *)malloc((size_t)st.m_uncomp_size + 1))) return NULL;
        if (!mz_zip_reader_extract_to_mem(&s->bundle.z, (mz_uint)zi, b, (size_t)st.m_uncomp_size, 0)) { free(b); return NULL; }
        *len = (size_t)st.m_uncomp_size;
        return b;
    }
    b = read_file(path, len);
    snprintf(name, sizeof(name), "production/%s", rel);
    int oi = b && s->old.open ? mz_zip_reader_locate_file(&s->old.z, name, NULL, 0) : -1;
    if (oi >= 0) {
        mz_zip_archive_file_stat st;
        *dark = mz_zip_reader_file_stat(&s->old.z, (mz_uint)oi, &st) && st.m_uncomp_size == *len &&
                st.m_crc32 == (mz_uint32)mz_crc32(MZ_CRC32_INIT, b, *len);
    }
    return b;
}

/* Finds an asset by its original path in bucket `b`; writes its relative file name. */
static int asset_rel(source_t *s, const char *bucket, const char *path, char *rel, size_t cap) {
    wchar_t wp[PATH_CAP];
    char salted[160], h[41];
    int zi;
    snprintf(salted, sizeof(salted), "%sK6R9T9Hz22OpeIGEWB0ui6c6PYFQnJGy", path);
    sha1_hex(salted, h);
    snprintf(rel, cap, "%s/%.2s/%s", bucket, h, h + 2);
    return locate(s, rel, wp, &zi);
}

static int find_atlas(source_t *s, size_t sheet, const char *bucket, char *rel, size_t cap) {
    char p[96];
    snprintf(p, sizeof(p), "%s.atlas.amf3.deflate", k_sheets[sheet].path);
    if (asset_rel(s, bucket, p, rel, cap)) return 1;
    for (size_t b = 0; b < COUNT(k_buckets); b++) if (asset_rel(s, k_buckets[b], p, rel, cap)) return 1;
    return 0;
}

static void source_close(source_t *s) {
    zm_close(&s->bundle);
    zm_close(&s->old);
}

/* Opens the first location holding a finished download: the one the game uses with this setting,
 * then the other one. */
static int source_open(source_t *s, int portable_cdn, wchar_t *base_ver, size_t cap) {
    wchar_t p[PATH_CAP];
    memset(s, 0, sizeof(*s));
    swprintf(p, PATH_CAP, L"%ls\\bundle.zip", g_dir);
    zm_open(&s->bundle, p);
    mods_backup_files_dir(portable_cdn, s->backup, PATH_CAP);
    for (int i = 0; i < 2; i++) {
        store_dir(i, p);
        swprintf(s->asset[i], PATH_CAP, L"%ls\\asset", p);
    }
    for (int i = 0; i < 2; i++) {
        store_dir(i == 0 ? portable_cdn : !portable_cdn, p);
        swprintf(s->download, PATH_CAP, L"%ls\\asset_download\\production---latest\\download", p);
        /* The game writes info.json when its download has finished */
        mods_read_base_version(s->download, base_ver, cap);
        int ok = base_ver[0] != 0;
        for (size_t k = 0; ok && k < COUNT(k_sheets); k++) {
            char png[96], rel[96];
            int found = 0;
            snprintf(png, sizeof(png), "%s.png", k_sheets[k].path);
            for (size_t b = 0; b < COUNT(k_buckets) && !found; b++) found = asset_rel(s, k_buckets[b], png, rel, sizeof(rel));
            ok = found && find_atlas(s, k, "", rel, sizeof(rel));
        }
        if (ok) return 1;
    }
    source_close(s);
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Public functions                                                          */
/* ------------------------------------------------------------------------- */

void dark_ui_init(const wchar_t *exe_dir) {
    swprintf(g_dir, MAX_PATH, L"%ls", exe_dir);
}

int dark_ui_data_ready(int portable_cdn) {
    source_t s;
    wchar_t ver[128];
    int ok = source_open(&s, portable_cdn, ver, COUNT(ver));
    if (ok) source_close(&s);
    return ok;
}

static void make_stamp(const wchar_t *ver, char *out, size_t cap) {
    snprintf(out, cap, "builder=%s\ndata=%.127ls\n", BUILDER_VERSION, ver);
}

int dark_ui_needs_build(int portable_cdn) {
    wchar_t p[PATH_CAP], ver[128];
    char want[192], have[192] = {0};
    zipmem_t z;
    swprintf(p, PATH_CAP, L"%ls\\mods\\%ls", g_dir, DARK_UI_ZIP);
    if (!zm_open(&z, p)) return 1;
    int i = mz_zip_reader_locate_file(&z.z, STAMP_NAME, NULL, 0);
    int stamped = i >= 0 && mz_zip_reader_extract_to_mem(&z.z, (mz_uint)i, have, sizeof(have) - 1, 0);
    zm_close(&z);
    if (!stamped) return 0; /* made by hand with the Python script */
    store_dir(portable_cdn, p);
    wcscat(p, L"\\asset_download\\production---latest\\download");
    mods_read_base_version(p, ver, COUNT(ver));
    if (!ver[0]) return 0; /* nothing newer to build from */
    make_stamp(ver, want, sizeof(want));
    return strcmp(have, want) != 0;
}

static int add_file(mz_zip_archive *out, const char *rel, const uint8_t *data, size_t len) {
    char name[128];
    snprintf(name, sizeof(name), "production/%s", rel);
    return mz_zip_writer_add_mem(out, name, data, len, MZ_BEST_SPEED);
}

static val_t *load_amf(source_t *s, const char *rel, arena_t *ar, uint8_t **raw, uint8_t **file, size_t *file_len, int *dark) {
    size_t n;
    *raw = NULL;
    *file = load(s, rel, file_len, dark);
    if (!*file) return NULL;
    *raw = (uint8_t *)tinfl_decompress_mem_to_heap(*file, *file_len, &n, 0);
    return *raw ? amf_parse(*raw, n, ar) : NULL;
}

static int build_sheet(source_t *s, mz_zip_archive *out, size_t k, const char *bucket) {
    char path[96], rel[96], arel[96];
    size_t len, alen, olen = 0;
    int dark, adark, ok = 0;
    snprintf(path, sizeof(path), "%s.png", k_sheets[k].path);
    if (!asset_rel(s, bucket, path, rel, sizeof(rel))) return 1;
    uint8_t *png = load(s, rel, &len, &dark);
    if (png && dark) {
        ok = add_file(out, rel, png, len);
    } else if (png && find_atlas(s, k, bucket, arel, sizeof(arel))) {
        arena_t ar = {0};
        uint8_t *raw, *file, *enc = NULL;
        image_t im = {0};
        val_t *atlas = load_amf(s, arel, &ar, &raw, &file, &alen, &adark);
        if (atlas && png_decode(png, len, &im) && recolour(&im, atlas, k_sheets[k].rules)) enc = png_encode(&im, &olen);
        ok = enc && add_file(out, rel, enc, olen);
        free(enc); free(im.px); free(raw); free(file);
        ar_free(&ar);
    }
    free(png);
    return ok;
}

static int build_layout(source_t *s, mz_zip_archive *out, const char *rel) {
    arena_t ar = {0};
    uint8_t *raw, *file;
    size_t len;
    int dark, ok = 1;
    val_t *v = load_amf(s, rel, &ar, &raw, &file, &len, &dark);
    if (file && dark) {
        ok = add_file(out, rel, file, len);
    } else if (file && !v) {
        ok = 0;
    } else if (v && relayout(v, &ar)) {
        size_t n = 0, zn = 0;
        uint8_t *enc = amf_encode(v, &n);
        void *z = enc ? tdefl_compress_mem_to_heap(enc, n, &zn, TDEFL_DEFAULT_MAX_PROBES) : NULL;
        ok = z && add_file(out, rel, (const uint8_t *)z, zn);
        mz_free(z);
        free(enc);
    }
    free(raw);
    free(file);
    ar_free(&ar);
    return ok; /* layouts missing from this game version are simply skipped */
}

int dark_ui_build(int portable_cdn, dark_ui_progress_t progress, void *userdata, wchar_t *err, size_t err_cap) {
    source_t s;
    wchar_t ver[128], dir[PATH_CAP], zip[PATH_CAP], tmp[PATH_CAP];
    const wchar_t *msg = NULL;
    if (err_cap) err[0] = 0;
    mods_undo_outdated(portable_cdn);
    if (!source_open(&s, portable_cdn, ver, COUNT(ver))) {
        swprintf(err, err_cap, L"The game data has not been downloaded yet.");
        return 0;
    }
    swprintf(dir, PATH_CAP, L"%ls\\mods", g_dir);
    swprintf(zip, PATH_CAP, L"%ls\\%ls", dir, DARK_UI_ZIP);
    swprintf(tmp, PATH_CAP, L"%ls\\DarkModeUI.tmp", dir);
    zm_open(&s.old, zip);

    mz_zip_archive out;
    void *data = NULL;
    size_t size = 0;
    memset(&out, 0, sizeof(out));
    if (!mz_zip_writer_init_heap(&out, 0, 24 << 20)) msg = L"Not enough memory.";
    for (size_t k = 0; !msg && k < COUNT(k_sheets); k++) {
        /* the two big general sheets take most of the time */
        if (progress) progress(k < 2 ? (int)k * 40 : 80 + (int)k, userdata);
        for (size_t b = 0; !msg && b < COUNT(k_buckets); b++) {
            if (!build_sheet(&s, &out, k, k_buckets[b])) msg = L"Could not recolour the game's UI images.";
        }
    }
    if (progress) progress(92, userdata);
    for (size_t i = 0; !msg && i < COUNT(k_layouts); i++) {
        if (!build_layout(&s, &out, k_layouts[i])) msg = L"Could not convert the game's UI layouts.";
    }
    if (!msg) {
        char stamp[192];
        make_stamp(ver, stamp, sizeof(stamp));
        if (!mz_zip_writer_add_mem(&out, STAMP_NAME, stamp, strlen(stamp), 0) ||
            !mz_zip_writer_finalize_heap_archive(&out, &data, &size)) msg = L"Not enough memory.";
    }
    mz_zip_writer_end(&out);
    source_close(&s);

    if (!msg) {
        DWORD nw = 0;
        CreateDirectoryW(dir, NULL);
        HANDLE f = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        int ok = f != INVALID_HANDLE_VALUE && WriteFile(f, data, (DWORD)size, &nw, NULL) && nw == size;
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        if (!ok || !MoveFileExW(tmp, zip, MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(tmp);
            msg = L"Could not write to the mods folder.";
        }
    }
    mz_free(data);
    if (msg) { swprintf(err, err_cap, L"%ls", msg); return 0; }
    if (progress) progress(100, userdata);
    return 1;
}

int dark_ui_read_sprites(ui_sprite_want_t want, ui_sprite_got_t got, void *userdata) {
    static const char *const sheet = "scene/general/sprite_sheet";
    source_t s;
    wchar_t zip[PATH_CAP];
    char path[96], rel[96];
    uint8_t *png = NULL, *raw = NULL, *file = NULL;
    size_t len = 0;
    int dark = 0, count = 0;
    arena_t ar = {0};
    image_t im = {0};
    memset(&s, 0, sizeof(s));
    swprintf(zip, PATH_CAP, L"%ls\\bundle.zip", g_dir);
    if (!zm_open(&s.bundle, zip)) return 0;
    snprintf(path, sizeof(path), "%s.png", sheet);
    if (asset_rel(&s, "bundle", path, rel, sizeof(rel))) png = load(&s, rel, &len, &dark);
    int ok = png && png_decode(png, len, &im);
    snprintf(path, sizeof(path), "%s.atlas.amf3.deflate", sheet);
    val_t *atlas = ok && asset_rel(&s, "bundle", path, rel, sizeof(rel)) ? load_amf(&s, rel, &ar, &raw, &file, &len, &dark) : NULL;
    for (member_t *m = atlas && atlas->t == 9 ? atlas->first : NULL; m; m = m->next) {
        val_t *vn = get(m->v, "n"), *rot = get(m->v, "r");
        char name[256];
        int x, y, w, h, fx = 0, fy = 0;
        if (!vn || vn->t != 6 || vn->s.len >= sizeof(name) || !num(get(m->v, "x"), &x) ||
            !num(get(m->v, "y"), &y) || !num(get(m->v, "w"), &w) || !num(get(m->v, "h"), &h) || x < 0 || y < 0 ||
            w <= 0 || h <= 0 || x > im.w || y > im.h || w > im.w - x || h > im.h - y) continue;
        memcpy(name, vn->s.p, vn->s.len);
        name[vn->s.len] = 0;
        const char *nm = strncmp(name, "scene/general/", 14) == 0 ? strip_sheet_prefix(name) : name;
        if (!want(nm)) continue;
        num(get(m->v, "fx"), &fx);
        num(get(m->v, "fy"), &fy);
        const uint8_t *px = im.px + ((size_t)y * (size_t)im.w + (size_t)x) * 4;
        if (rot && rot->t == 3) { /* stored turned clockwise by 90 degrees */
            uint32_t *up = (uint32_t *)malloc((size_t)w * (size_t)h * 4);
            if (!up) continue;
            for (int v = 0; v < w; v++) {
                for (int u = 0; u < h; u++) memcpy(&up[v * h + u], px + ((size_t)u * (size_t)im.w + (size_t)(w - 1 - v)) * 4, 4);
            }
            got(nm, h, w, -fx, -fy, (const uint8_t *)up, h * 4, userdata);
            free(up);
        } else {
            got(nm, w, h, -fx, -fy, px, im.w * 4, userdata);
        }
        count++;
    }
    ar_free(&ar);
    free(raw);
    free(file);
    free(png);
    free(im.px);
    source_close(&s);
    return count;
}
