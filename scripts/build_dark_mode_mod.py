#!/usr/bin/env python3
"""Build DarkModeUI.zip: dark versions of the game's own UI art and layouts.

Nothing is redrawn by hand: every sprite is recoloured pixel by pixel from the vanilla file, so
shapes, anti-aliasing and pixel art stay exactly aligned. Runtime text/tint colours are handled
by patch_dark_mode_hooks() in patch_swf_medium.py.

The launcher does the same natively (launcher/dark_ui.c); keep the rules, colours and layout list in sync.

usage: build_dark_mode_mod.py <game dir> <Local Store dir> <out.zip>
"""
import hashlib, io, os, re, struct, sys, zipfile, zlib

import numpy as np
from PIL import Image

SALT = "K6R9T9Hz22OpeIGEWB0ui6c6PYFQnJGy"
BUCKETS = ("bundle", "medium_bundle", "medium_upload", "upload", "android_medium_upload", "android_upload")

# input luminance -> dark theme colour
RAMP_L = [0, 0x44, 0x66, 0x80, 0xAA, 0xC9, 0xDD, 0xEA, 0xFA, 255]
RAMP_C = [0xF6F7F9, 0xECEDF0, 0xC3C6CD, 0x9A9EA8, 0x5F636D, 0x464A53, 0x363942, 0x2A2C33, 0x202227, 0x202227]
CARD = 0x202227


def rgb(c):
    return np.array([c >> 16, c >> 8 & 255, c & 255], np.float32)


RAMP = np.stack([rgb(c) for c in RAMP_C])


def neutral_weight(px, lo=22.0, hi=60.0):
    sat = px[..., :3].max(-1) - px[..., :3].min(-1)
    return np.clip((hi - sat) / (hi - lo), 0, 1)[..., None]


def lum(px):
    return px[..., :3] @ np.array([.299, .587, .114], np.float32)


def invert(px):
    """White surface -> dark card, dark ink -> light. Translucent dark pixels are shadows: kept."""
    l = lum(px)
    inv = np.stack([np.interp(l, RAMP_L, RAMP[:, i]) for i in range(3)], -1)
    shade = (l / 255)[..., None] * rgb(CARD)
    solid = np.clip((px[..., 3] - 235) / 18, 0, 1)[..., None]
    new = inv * solid + shade * (1 - solid)
    w = neutral_weight(px)
    px[..., :3] = new * w + px[..., :3] * (1 - w)
    return px


def ink(px):
    """Dark glyphs on transparency -> light."""
    l = lum(px)
    inv = np.stack([np.interp(l, RAMP_L, RAMP[:, i]) for i in range(3)], -1)
    w = neutral_weight(px)
    px[..., :3] = inv * w + px[..., :3] * (1 - w)
    return px


def text(px):
    """Baked labels: flip dark ink with a white outline, leave plain white lettering alone."""
    solid = px[..., 3] > 200
    dark = (solid & (lum(px) < 0x60) & (neutral_weight(px)[..., 0] > .5)).sum()
    return invert(px) if dark > .06 * max(1, solid.sum()) else px


def text_disabled(px):
    """Grey ink with a white outline -> dimmed ink with a dark outline."""
    t = np.clip((lum(px) - 0xBB) / (0xF0 - 0xBB), 0, 1)[..., None]
    px[..., :3] = rgb(0x6E727C) * (1 - t) + rgb(CARD) * t
    return px


def rank_badge(px):
    """Like invert(), but the 0x333333 gauge track stays a dark track."""
    ring = np.clip((0x40 - lum(px)) / 6, 0, 1)[..., None] * (px[..., 3:] > 200)
    new = invert(px.copy())
    new[..., :3] = new[..., :3] * (1 - ring) + rgb(0x3D414B) * ring
    return new


def flat(c):
    def f(px):
        px[..., :3] = rgb(c)
        return px
    return f


def night(px):
    """Re-light scenery for night: every pixel keeps its place and hue, only its brightness moves."""
    l = np.maximum(lum(px), 1)[..., None]
    sat = (px[..., :3].max(-1) - px[..., :3].min(-1))[..., None] / 255
    out = (12 + 62 * (l / 255) ** 4) * (1 + 1.1 * sat)
    new = px[..., :3] / l * out * np.array([.93, .97, 1.12], np.float32)
    w = np.clip((l - 0x50) / 0x50, 0, 1)  # parts that are dark already stay
    px[..., :3] = new * w + px[..., :3] * .75 * (1 - w)
    return px


def card_shaded(px):
    """Cards with baked shadows: tint the card colour, so shadows stay darker than the card."""
    l = lum(px)
    ref = float(np.median(l[px[..., 3] > 200]))
    base = np.array([np.interp(ref, RAMP_L, RAMP[:, i]) for i in range(3)], np.float32)
    px[..., :3] = np.clip(l / ref, 0, 1.1)[..., None] ** 2 * base
    return px


def flip_lightness(px):
    """Pale artwork -> deep version of the same hues (HSL lightness inversion)."""
    c = px[..., :3]
    inv = c - c.max(-1, keepdims=True) - c.min(-1, keepdims=True) + 255
    px[..., :3] = rgb(0x181A1F) + inv * .7
    return px


def speech_bubble(px):
    """The bubble is assembled from 80% opaque pieces; overlaps show as seams on dark, so make it solid."""
    px = invert(px)
    px[..., 3] = np.minimum(px[..., 3] / .8, 255)
    return px


def story_cell(px):
    """Only the white middle goes dark; the coloured corners keep their colours."""
    w = neutral_weight(px, 8, 24)
    px[..., :3] = invert(px.copy())[..., :3] * w + px[..., :3] * (1 - w)
    return px


def frame(px):
    """White frames go dark; the dark hairline that separates them from the portrait stays dark."""
    w = np.clip((lum(px) - 0x70) / 0x30, 0, 1)[..., None]
    px[..., :3] = invert(px.copy())[..., :3] * w + px[..., :3] * (1 - w)
    return px


def keep(px):
    return px


GEAR = flat(0x34373F)  # layouts tint these with ~0xEAEAEA
# (regex on sprite name without its "scene/<x>/sprite_sheet[_lang]/" prefix, transform); first match wins
# Only UI surfaces and ink belong here. Illustrations, mascots and item art keep their own colours.
GENERAL = [
    (r"scene/general/animation/", keep),
    (r"white_check$", flat(0x0B0C0F)),  # checkered veil behind dialogs
    # ink on transparency
    (r"bitmap_text-assets/(title_label_|unread|next_24_444444|latest_comic|ability_soul_ability|party_paramater_support_skill|voice_volume_b|time_small)", ink),
    (r"list_cell-assets/quest_select_story_label_444444|component-assets/transparent_carousel_arrow(_small)?_?444444", ink),
    (r"accordion_arrow_b|general_icon_arrow_up", ink),
    # coloured or white-on-colour text stays, dark ink with a white outline flips
    (r"bitmap_text-assets/(chapter_number|experience_gauge_level_max|status_|new(?!s)|banner_label|number_\d+_size\d+_f|cleared_border)", keep),
    (r"bitmap_text-assets/\w*_gray", text_disabled),
    (r"bitmap_text-assets/", text),
    # gears and wheels behind panels
    (r"decoration-assets/(bottom_|dialog_|top_right|character_top_button|flipper_border)|wheel[12]$|dialog_deco2", GEAR),
    (r"balloon-assets/\w*alpha80", speech_bubble),
    (r"balloon-assets/|town_balloon_a|town_choro_a|gacha_balloon", invert),
    (r"bg-assets/(colorffffff$|colorffffff_round\d+$|color(0|1|2|3|4|5|6|8|e[a]?[38]|fc|ff9))", keep),
    (r"bg-assets/\w*inner_?shadow", card_shaded),
    (r"bg-assets/", invert),
    (r"border_box-assets/border_box_(fafafa|eaeaea|ffffff|transparent_(dddddd|333333)|4_)", invert),
    (r"circle-assets/color(fafafa|c9c9c9|000000_radius71)|circle_radius_fafafa", invert),
    (r"component-assets/(check_box_off_blank|party_group_tab|progress_stepper_background_inactive|switch_button_(locked|bg_locked)|slider_track_off)", invert),
    (r"fade-assets/(colorfafafa_left|shadow_white)", flat(0x121316)),
    (r"thumbnail-assets/hollow|outside_bg_float_fafafa|general_base_inner_box|general_bg_sub|bg0101", card_shaded),
    (r"fake_alpha_mask_fafafa|frame-assets/|gauge-assets/home_name_bg", invert),
    (r"gauge-assets/home_rank_bg", rank_badge),
    (r"general_(base|bg_|btn_(base|side)|window_base|fill_(fafafa|cccccc|dddddd|bbbbbb|eaeaea)|dotline_base)", invert),
    (r"fill_cccccc_round2|dash_line|tab_base|list_icon_tile_bg|rhombus_tile_bg", invert),
    (r"header_footer-assets/(battery_frame|header_bg|footer_bg|footer_(center|left|right)_dis?abled|footer_\w+_diabled)", invert),
    (r"label-assets/(list_cell_label_(left_)?colorfafafa|slope_colordddddd|party_attribute_label|party_name_label_bg|title_with_button_line)", invert),
    (r"level_up-assets/(lvup_card_over|lvup_popup)", invert),
    (r"list_cell-assets/quest_select_story_bg_", story_cell),
    (r"quest_bg_panel|loading_bg_panel|tile-assets/", invert),
    (r"special_button-assets/(character_top_button_base|contents_guide_toast|home_feature_banner_bg|home_stage_node_(balloon|cover)|main_quest_guide_icon_background_home|shop_special_pack_gacha_rate|slope_button$|top_side_button_background)", invert),
    (r"thumbnail-assets/(item_white|item_short_white|party_empty_plus)", keep),  # sit with uncoloured art
    (r"thumbnail-assets/(character_list|party)_\w*frame(?!\w*overlay)", frame),
    (r"vector_icon_color-assets/(ex_boost_empty|main_character_not_set|sub_progress_check_off)", invert),
    (r"thumbnail-assets/(\w*frame\w*|hollow\w*|item_number_background|item_empty|item_short_empty|party_\w*(tone|background|empty)\w*|\w*element_background\w*|news_tile_bg|character_list_pattern)", invert),
    (r"vector_icon_color-assets/(arrow_|plus|minus|copy_|emotion|\w*_inactive|\w*disabled?)", ink),
    (r"pixelart-assets/background_town_hall", night),
]
SHEETS = {
    "general/sprite_sheet": GENERAL,
    "general/sprite_sheet_lang": GENERAL,
    "general/sprite_sheet_minimal": GENERAL,
    "chapter_select/sprite_sheet": [(r"(top|bottom)_line|light_gradation|_not_selected", invert)],
    "character/sprite_sheet": [(r"background", night), (r"-assets/(status_frame|type_label_bg|leader_attack_bg)", invert)],
    "login_bonus/sprite_sheet": [(r"week_balloon_frame|period_bg|next_thumbnail_box", invert)],
    "player_profile/sprite_sheet": [(r"player_profile-assets/background|player_profile_share-assets/frame", flip_lightness),
                                    (r"profile_background|\w+_count_label", invert)],
    "stage_select/sprite_sheet": [(r"main_quest_guide_icon_background", invert), (r"radial_fade", flat(0x121316))],
    # The other headers are illustrations; this one is a blurred backdrop under the letter tabs.
    "encyclopedia/sprite_sheet": [(r"keyword_list_all_header_background", night)],
    "town/sprite_sheet": [(r"\.gen/town_balloon/|character_(background_decoration|border)", invert)],
}

# Layouts tint plain white sprites; those surfaces follow the theme too.
TINTABLE = re.compile(r"(bg-assets/colorffffff(_round\d+)?$|general_fill_ffffff|label-assets/|general_dot_gradation|water_mark|general_btnmask_base|circle-assets/colorffffff)")
INK_LABEL = 0x3A3D45


class Reader:
    def __init__(s, b):
        s.b, s.p, s.s, s.o, s.t = b, 0, [], [], []

    def u8(s):
        s.p += 1
        return s.b[s.p - 1]

    def u29(s):
        r = 0
        for _ in range(3):
            c = s.u8()
            r = r << 7 | c & 127
            if c < 128:
                return r
        return r << 8 | s.u8()

    def st(s):
        r = s.u29()
        if not r & 1:
            return s.s[r >> 1]
        if r == 1:
            return ""
        v = s.b[s.p:s.p + (r >> 1)].decode()
        s.p += r >> 1
        s.s.append(v)
        return v

    def read(s):
        t = s.u8()
        if t < 4:
            return (None, None, False, True)[t]
        if t == 4:
            v = s.u29()
            return v - (1 << 29) if v >> 28 else v
        if t == 5:
            s.p += 8
            return struct.unpack(">d", s.b[s.p - 8:s.p])[0]
        if t == 6:
            return s.st()
        if t == 9:
            r = s.u29()
            if not r & 1:
                return s.o[r >> 1]
            a = []
            s.o.append(a)
            if s.st():
                raise ValueError("associative array")
            a.extend(s.read() for _ in range(r >> 1))
            return a
        if t == 10:
            r = s.u29()
            if not r & 1:
                return s.o[r >> 1]
            if not r & 2:
                tr = s.t[r >> 2]
            else:
                if s.st():
                    raise ValueError("typed object")
                tr = (r & 8, [s.st() for _ in range(r >> 4)])
                s.t.append(tr)
            o = {}
            s.o.append(o)
            for k in tr[1]:
                o[k] = s.read()
            if tr[0]:
                while k := s.st():
                    o[k] = s.read()
            return o
        raise ValueError(f"AMF3 type {t}")


def encode(v):
    out, strs = bytearray(), {}

    def u29(n):
        n &= 0x1FFFFFFF
        if n < 0x80: out.append(n)
        elif n < 0x4000: out.extend((n >> 7 | 128, n & 127))
        elif n < 0x200000: out.extend((n >> 14 | 128, n >> 7 & 127 | 128, n & 127))
        else: out.extend((n >> 22 | 128, n >> 15 & 127 | 128, n >> 8 & 127 | 128, n & 255))

    def st(x):
        if x in strs:
            return u29(strs[x] << 1)
        b = x.encode()
        if b:
            strs[x] = len(strs)
        u29(len(b) << 1 | 1)
        out.extend(b)

    first = True

    def w(x):
        nonlocal first
        if x is None: out.append(1)
        elif x is False: out.append(2)
        elif x is True: out.append(3)
        elif isinstance(x, int): out.append(4); u29(x)
        elif isinstance(x, float): out.append(5); out.extend(struct.pack(">d", x))
        elif isinstance(x, str): out.append(6); st(x)
        elif isinstance(x, list):
            out.append(9); u29(len(x) << 1 | 1); st("")
            for y in x: w(y)
        else:
            out.append(10)
            if first: u29(0x0B); st(""); first = False  # one anonymous dynamic trait
            else: u29(1)
            for k, y in x.items(): st(k); w(y)
            st("")
    w(v)
    return bytes(out)


def inflate(b):
    return zlib.decompress(b, -15)


def deflate(b):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    return c.compress(b) + c.flush()


class Source:
    """Vanilla game files: bundle.zip first, then launcher backups, then the installed assets."""
    def __init__(s, game, store):
        s.backups = [os.path.join(os.path.dirname(os.path.abspath(store)), "mods_backup", "files", "production"),
                     os.path.join(game, "mods", ".backup", "files", "production")]
        s.dl = os.path.join(store, "asset_download", "production---latest", "download", "production")
        s.asset = os.path.join(store, "asset", "production")
        s.zip = zipfile.ZipFile(os.path.join(game, "bundle.zip"))
        s.names = {n[n.index("production/"):]: n for n in s.zip.namelist() if "production/" in n}

    def get(s, bucket, h):
        rel = f"{bucket}/{h}"
        if n := s.names.get("production/" + rel):
            return s.zip.read(n)
        for base in s.backups:
            if os.path.isfile(p := os.path.join(base, rel)):
                return open(p, "rb").read()
        root = s.asset if "bundle" in bucket else s.dl
        if os.path.isfile(p := os.path.join(root, rel)):
            return open(p, "rb").read()

    def find(s, path):
        x = hashlib.sha1((path + SALT).encode()).hexdigest()
        h = x[:2] + "/" + x[2:]
        return [(b, h, d) for b in BUCKETS if (d := s.get(b, h)) is not None]

    def everything(s):
        seen = set()
        for n in s.names:
            _, b, a, f = (n.split("/") + [""] * 4)[:4]
            if b in BUCKETS and f:
                seen.add((b, f"{a}/{f}"))
        for b in BUCKETS:
            root = os.path.join(s.asset if "bundle" in b else s.dl, b)
            for d, _, fs in os.walk(root):
                seen.update((b, f"{os.path.basename(d)}/{f}") for f in fs)
        return sorted(seen)


def recolour(data, atlas, rules):
    im = Image.open(io.BytesIO(b"\x89PNG" + data[4:])).convert("RGBA")
    px = np.array(im).astype(np.float32)
    src = px.copy()
    rects = {}
    for e in atlas:
        name = re.sub(r"^scene/\w+/sprite_sheet(_\w\w)?(?=[-/])/?", "", e["n"])
        fn = next((f for r, f in rules if re.search(r, name)), keep)
        # w and h are the size inside the sheet, also for rotated sprites
        w, h = int(e["w"]), int(e["h"])
        rects.setdefault((int(e["x"]), int(e["y"]), w, h), []).append((name, fn))
    n = 0
    for (x, y, w, h), users in rects.items():
        fns = {f for _, f in users}
        if len(fns) > 1:
            print("  shared rect:", [(a, f.__name__) for a, f in users][:4])
        fn = next((f for _, f in users if f is not keep), keep)
        if fn is not keep:
            if fn is invert and not re.search(r"border_box|check_box", users[0][0]):
                r = src[y:y + h, x:x + w]
                m = (r[..., 3] > 200) & (neutral_weight(r)[..., 0] > .5)
                if m.any() and np.median(lum(r)[m]) < 0x80:
                    continue  # already a dark surface
            # The packer repeats each sprite's edge 1px outwards; stretched sprites sample it.
            box = np.s_[max(y - 1, 0):y + h + 1, max(x - 1, 0):x + w + 1]
            px[box] = fn(src[box].copy())
            n += 1
    b = io.BytesIO()
    Image.fromarray(np.clip(px + .5, 0, 255).astype(np.uint8), "RGBA").save(b, "PNG", compress_level=9)
    return b"\x89png" + b.getvalue()[4:], n


def tint(c, path):
    r, g, b = c >> 16 & 255, c >> 8 & 255, c & 255
    if max(r, g, b) - min(r, g, b) > 12:
        return c
    if "label-assets/" in path and max(r, g, b) < 0x60:
        return INK_LABEL
    if min(r, g, b) < 0xA0:
        return c
    if ("label-assets/" in path or "btnmask" in path) and r == 255:
        return c  # tinted at runtime, or a mask
    m = [int(np.interp((r + g + b) / 3, RAMP_L, RAMP[:, i])) for i in range(3)]
    return m[0] << 16 | m[1] << 8 | m[2]


def relayout(o):
    n = 0
    for l in o["layouts"]:
        for bm in l["children"]["bitmaps"]:
            a = bm["attributes"]
            p = a.get("path") or ""
            if not TINTABLE.search(p):
                continue
            if isinstance(a.get("color"), str):
                c = int(a["color"], 16)
                if (d := tint(c, p)) != c:
                    a["color"] = "0x%06X" % d
                    n += 1
            for f in bm["frames"]:
                if f and "color" in f and (d := tint(int(f["color"]), p)) != int(f["color"]):
                    f["color"] = d
                    n += 1
    return n


def main():
    game, store, out = sys.argv[1:4]
    src = Source(game, store)
    files = {}
    for sheet, rules in SHEETS.items():
        atl = src.find(f"scene/{sheet}.atlas.amf3.deflate")
        for bucket, h, data in src.find(f"scene/{sheet}.png"):
            atlas = next((d for b, _, d in atl if b == bucket), atl[0][2])
            files[f"production/{bucket}/{h}"], n = recolour(data, Reader(inflate(atlas)).read(), rules)
            print(f"{sheet} [{bucket}]: {n} sprites")
    layouts = 0
    for bucket, h in src.everything():
        d = src.get(bucket, h)
        if d[:4].lower() == b"\x89png" or len(d) > 3_000_000:
            continue
        try:
            raw = inflate(d)
            if raw[:1] != b"\n" or b"layouts" not in raw:
                continue
            o = Reader(raw).read()
            if not isinstance(o, dict) or "layouts" not in o:
                continue
        except (zlib.error, ValueError, IndexError, UnicodeDecodeError):
            continue
        if relayout(o):
            enc = encode(o)
            assert Reader(enc).read() == o
            files[f"production/{bucket}/{h}"] = deflate(enc)
            layouts += 1
    print(f"{layouts} layouts")
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for n in sorted(files):
            zi = zipfile.ZipInfo(n, (2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(zi, files[n])
    print(out, os.path.getsize(out), "bytes")


if __name__ == "__main__":
    main()
