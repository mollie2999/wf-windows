#!/usr/bin/env python3
"""Patch World Flipper 0.0.81 SWF for Windows / Starpoint:
1. ScreenSizeSection.get_imageScale() always returns ImageScale.Medium (1.0x),
   matching Starpoint CDN's medium_upload assets regardless of window height.
2. ScreenSizeSection getNativeScreenSize() (#30497) no longer swaps width/height
   when width > height, so widescreen/borderless fullscreen centers cleanly at
   full height instead of cropping 1080x1920 at (0,0).
3. Story portrait offset (#78338) and message balloon offsetX (#78456) are forced
   to 0.0 so characters and dialogue balloons stay centered in the 9:16 column.
4. Full-width widescreen UI/background fixes (ABC Tag 323 / boot_ffc6):
   - FillImage.iinit (#86607): widen tiled kind="fill" backgrounds (width >= 700,
     leaving small <= 402.5 widgets untouched) to 4800px. Fixes Loading screen
     (loading_bg_panel), Story message window & bg (darken_tile), Units status
     panel (quest_bg_panel), Mana Board learn window, Character detail, Comic
     detail header, Hard Multi gradation, etc.
   - MinigameView.run (#74228) & readyForeground (#74229): widen Now Downloading
     background fills and RenderTexture from hardcoded 1440px to
     clamp(maxRect.width, 1440, 4096) so the right side has no dark void.
   - CharacterScene.setupBackground (#63434): extend the tilted menu_background
     mask_image and shadow_white_210 along their -15 deg axis so the Units
     diagonal white panel spans edge-to-edge without cutting off on the left.
   - CharacterSceneBackgroundView.run (#62725): add 1/6-scaled vertical
     stone-gradient Quad behind normalBackgroundWrapper in pixelArtBackgroundLayer
     (leaving pixelArtBlurryBackgroundLayer untouched).
   - ComicListView.getTownBackgroundAreaX (#65033): center the 4200px town map
     across the viewport instead of anchoring at width/5 (fixes left white gap
     on Flipper World).
   - MessageWindowView.run (#78521): widen shadow_top_60 to maxRect.x / width.
   - StoryBackgroundView.change (#78260): fill outer backdrop with dark
     (0x0A0E14) and fade crisp 6x story backgrounds smoothly to dark at both
     sides instead of stretching an ambient blurred backdrop.
   - EncyclopediaTopView.run (#65466), QuestLikeSceneTemplateView
     .backgroundImageLoaded (#85216) & pixelArtBackgroundLoaded (#85218),
     ShopLikeSceneTemplateView.run (#85242) & backgroundImageLoaded (#85256),
     RichShopBackgroundView.backgroundAnimationLoaded (#85266),
     EventTopSceneView.run (#68243), SideStoryEventSelectView.run (#68048),
     EpisodeCharacterSelectView.run (#63377), CharacterQuestSelectView.run
     (#64797), CharacterVoiceSceneView.run (#64843), CharacterInformationView
     .run (#64759), MultiBattleRoomView.run (#61247), PartySelectView.run
     (#74913), PlayerProfileView.run (#75447), and 1440px event quest/top
     views (#66624, #66683, #66807, #67358, #67428, #67532, #67800, #67970,
     #68106, #68333): fill outer backdrop with dark (0x0A0E14) and fade both
     edges of centered non-widescreen art smoothly to dark.
   - TitleView.run (#79080): fill outer backdrop and side masks with a deep
     twilight blue-to-lavender gradient (0x114A82 -> 0x2B385C) and softly fade
     the outer 110px edges of keyVisualAnimation into it (before particles,
     logo, and TAP TO START).
5. Widescreen UI scaling (applied when maxRect.width > 1200, leaving portrait
   9:16 mobile dimensions untouched):
   - HomeRankPointGaugeView.run (#72312): scale player rank circle & name 1.45x.
   - PauseButtonView (#60892): scale in-game pause button (and badge) 1.5x.
   - StoryQuestView.run (#78246), GachaBallMovieView.run (#70442), and
     TutorialGachaBallMovieView.run (#79132): scale Skip buttons 1.45x anchored
     to the right edge.
"""
import struct
import sys
import zlib

# Original fixed-offset patches
SIG_SCALE = bytes.fromhex(
    "d0 30 5e c7 d5 01 66 c7 d5 01 2f a2 01 0c 0b 00 00 "
    "60 f4 3e 66 b0 6a 48 10 07 00 00 60 f4 3e 66 af 6a 48"
)
OFF_SCALE = 24243365

SIG_NOSWAP = bytes.fromhex("d1 d2 af 12 09 00 00 d2 74 d7 d1 74 d6 d3 74 d5")
OFF_NOSWAP = 24243814

SIG_STORY_CHAR = bytes.fromhex(
    "5e c8 b8 01 66 c8 b8 01 66 84 d4 01 75 5e c8 b8 01 66 c8 b8 01 66 fd 25 75 a3 75"
)
OFF_STORY_CHAR = 30797372

SIG_STORY_BALLOON = bytes.fromhex(
    "5e c8 b8 01 66 c8 b8 01 66 84 d4 01 75 5e c8 b8 01 66 c8 b8 01 66 fd 25 75 a3 68 fd 32"
)
OFF_STORY_BALLOON = 30805269

# Opcode operand formats needed to walk & relocate AVM2 bytecode accurately
OP_FORMATS = {
    0x02: "", 0x03: "", 0x04: "u30", 0x05: "u30", 0x06: "u30", 0x07: "", 0x08: "u30", 0x09: "",
    0x0C: "s24", 0x0D: "s24", 0x0E: "s24", 0x0F: "s24", 0x10: "s24", 0x11: "s24", 0x12: "s24",
    0x13: "s24", 0x14: "s24", 0x15: "s24", 0x16: "s24", 0x17: "s24", 0x18: "s24", 0x19: "s24",
    0x1A: "s24", 0x1B: "switch", 0x1C: "", 0x1D: "", 0x1E: "", 0x1F: "", 0x20: "", 0x21: "",
    0x23: "", 0x24: "u8", 0x25: "u30", 0x26: "", 0x27: "", 0x28: "", 0x29: "", 0x2A: "",
    0x2B: "", 0x2C: "u30", 0x2D: "u30", 0x2E: "u30", 0x2F: "u30", 0x30: "", 0x31: "u30",
    0x32: "u30,u30", 0x40: "u30", 0x41: "u30", 0x42: "u30", 0x43: "u30,u30", 0x44: "u30,u30",
    0x45: "u30,u30", 0x46: "u30,u30", 0x47: "", 0x48: "", 0x49: "u30", 0x4A: "u30,u30",
    0x4C: "u30,u30", 0x4E: "u30,u30", 0x4F: "u30,u30", 0x53: "u30", 0x55: "u30", 0x56: "u30",
    0x57: "", 0x58: "u30", 0x59: "u30", 0x5A: "u30", 0x5D: "u30", 0x5E: "u30", 0x5F: "u30",
    0x60: "u30", 0x61: "u30", 0x62: "u30", 0x63: "u30", 0x64: "", 0x65: "u8", 0x66: "u30",
    0x68: "u30", 0x6A: "u30", 0x6C: "u30", 0x6D: "u30", 0x6E: "u30", 0x6F: "u30", 0x70: "",
    0x71: "", 0x72: "", 0x73: "", 0x74: "", 0x75: "", 0x76: "", 0x77: "", 0x78: "",
    0x80: "u30", 0x82: "", 0x85: "", 0x86: "u30", 0x87: "", 0x90: "", 0x91: "", 0x92: "u30",
    0x93: "", 0x94: "u30", 0x95: "", 0x96: "", 0x97: "", 0xA0: "", 0xA1: "", 0xA2: "", 0xA3: "",
    0xA4: "", 0xA5: "", 0xA6: "", 0xA7: "", 0xA8: "", 0xA9: "", 0xAA: "", 0xAB: "", 0xAC: "",
    0xAD: "", 0xAE: "", 0xAF: "", 0xB0: "", 0xB1: "", 0xB2: "u30", 0xB3: "", 0xB4: "",
    0xC0: "", 0xC1: "", 0xC2: "u30", 0xC3: "u30", 0xC4: "", 0xC5: "", 0xC6: "", 0xC7: "",
    0xD0: "", 0xD1: "", 0xD2: "", 0xD3: "", 0xD4: "", 0xD5: "", 0xD6: "", 0xD7: "",
    0xEF: "debug", 0xF0: "u30", 0xF1: "u30", 0xF2: "u30",
}


def enc_u30(val: int) -> bytes:
    assert 0 <= val <= 0xFFFFFFFF
    out = bytearray()
    while True:
        b = val & 0x7F
        val >>= 7
        if val:
            out.append(b | 0x80)
        else:
            out.append(b)
            break
    return bytes(out)


def enc_s32(val: int) -> bytes:
    return enc_u30(val & 0xFFFFFFFF)


def enc_s24(val: int) -> bytes:
    assert -(1 << 23) <= val < (1 << 23), f"s24 out of range: {val}"
    v = val & 0xFFFFFF
    return bytes((v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF))


class Rdr:
    def __init__(self, buf: bytes, pos: int = 0):
        self.buf = buf
        self.p = pos

    def u8(self) -> int:
        v = self.buf[self.p]
        self.p += 1
        return v

    def u16(self) -> int:
        v = struct.unpack_from("<H", self.buf, self.p)[0]
        self.p += 2
        return v

    def s24(self) -> int:
        b0, b1, b2 = self.buf[self.p], self.buf[self.p + 1], self.buf[self.p + 2]
        self.p += 3
        v = b0 | (b1 << 8) | (b2 << 16)
        return v - (1 << 24) if v & 0x800000 else v

    def u30(self) -> int:
        res = 0
        shift = 0
        for _ in range(5):
            b = self.buf[self.p]
            self.p += 1
            res |= (b & 0x7F) << shift
            if not (b & 0x80):
                break
            shift += 7
        return res & 0xFFFFFFFF

    def s32(self) -> int:
        v = self.u30()
        return v - (1 << 32) if v & 0x80000000 else v


def skip_traits(r: Rdr) -> None:
    for _ in range(r.u30()):
        r.u30()
        kb = r.u8()
        k = kb & 0x0F
        if k in (0, 6):
            r.u30(); r.u30()
            if r.u30() != 0:
                r.u8()
        elif k in (1, 2, 3):
            r.u30(); r.u30()
        elif k in (4, 5):
            r.u30(); r.u30()
        else:
            raise ValueError(f"Unknown trait kind {k}")
        if (kb >> 4) & 0x4:
            for _ in range(r.u30()):
                r.u30()


class Asm:
    """Tiny AVM2 assembler with labels for clean, verified bytecode patches."""
    def __init__(self, abc_ctx: "AbcContext"):
        self.ctx = abc_ctx
        self.ops = []  # (kind, payload)
        self.labels = {}

    def label(self, name: str) -> "Asm":
        self.ops.append(("label", name))
        return self

    def emit(self, b: bytes) -> "Asm":
        self.ops.append(("raw", b))
        return self

    def branch(self, opcode: int, target: str) -> "Asm":
        self.ops.append(("br", (opcode, target)))
        return self

    def nop(self): return self.emit(b"\x02")
    def pop(self): return self.emit(b"\x29")
    def dup(self): return self.emit(b"\x2A")
    def pushnull(self): return self.emit(b"\x20")
    def pushtrue(self): return self.emit(b"\x26")
    def pushfalse(self): return self.emit(b"\x27")
    def pushbyte(self, v: int): return self.emit(bytes((0x24, v & 0xFF)))
    def pushint_val(self, v: int): return self.emit(b"\x2D" + enc_u30(self.ctx.int_idx(v)))
    def pushdbl_val(self, v: float): return self.emit(b"\x2F" + enc_u30(self.ctx.dbl_idx(v)))
    def pushstr(self, s: str): return self.emit(b"\x2C" + enc_u30(self.ctx.str_idx(s)))
    def convert_d(self): return self.emit(b"\x75")
    def add(self): return self.emit(b"\xA0")
    def subtract(self): return self.emit(b"\xA1")
    def multiply(self): return self.emit(b"\xA2")
    def divide(self): return self.emit(b"\xA3")
    def getlocal(self, i: int):
        if 0 <= i <= 3: return self.emit(bytes((0xD0 + i,)))
        return self.emit(b"\x62" + enc_u30(i))
    def setlocal(self, i: int):
        if 0 <= i <= 3: return self.emit(bytes((0xD4 + i,)))
        return self.emit(b"\x63" + enc_u30(i))
    def findpropstrict(self, mn: int): return self.emit(b"\x5D" + enc_u30(mn))
    def findproperty(self, mn: int): return self.emit(b"\x5E" + enc_u30(mn))
    def getlex(self, mn: int): return self.emit(b"\x60" + enc_u30(mn))
    def getproperty(self, mn: int): return self.emit(b"\x66" + enc_u30(mn))
    def setproperty(self, mn: int): return self.emit(b"\x61" + enc_u30(mn))
    def initproperty(self, mn: int): return self.emit(b"\x68" + enc_u30(mn))
    def coerce(self, mn: int): return self.emit(b"\x80" + enc_u30(mn))
    def callproperty(self, mn: int, argc: int): return self.emit(b"\x46" + enc_u30(mn) + enc_u30(argc))
    def callpropvoid(self, mn: int, argc: int): return self.emit(b"\x4F" + enc_u30(mn) + enc_u30(argc))
    def constructprop(self, mn: int, argc: int): return self.emit(b"\x4A" + enc_u30(mn) + enc_u30(argc))
    def returnvalue(self): return self.emit(b"\x48")
    def returnvoid(self): return self.emit(b"\x47")
    def ifnlt(self, lbl: str): return self.branch(0x0C, lbl)
    def iflt(self, lbl: str): return self.branch(0x15, lbl)
    def ifge(self, lbl: str): return self.branch(0x18, lbl)
    def ifgt(self, lbl: str): return self.branch(0x17, lbl)
    def ifeq(self, lbl: str): return self.branch(0x13, lbl)
    def ifne(self, lbl: str): return self.branch(0x14, lbl)
    def jump(self, lbl: str): return self.branch(0x10, lbl)

    def build(self) -> bytes:
        pos = 0
        self.labels = {}
        for kind, payload in self.ops:
            if kind == "label":
                self.labels[payload] = pos
            elif kind == "raw":
                pos += len(payload)
            elif kind == "br":
                pos += 4
        out = bytearray()
        pos = 0
        for kind, payload in self.ops:
            if kind == "label":
                continue
            elif kind == "raw":
                out.extend(payload)
                pos += len(payload)
            elif kind == "br":
                op, tgt = payload
                rel = self.labels[tgt] - (pos + 4)
                out.append(op)
                out.extend(enc_s24(rel))
                pos += 4
        return bytes(out)


def parse_instructions(code: bytes):
    r = Rdr(code, 0)
    insns = []
    while r.p < len(code):
        start = r.p
        op = r.u8()
        fmt = OP_FORMATS.get(op)
        if fmt is None:
            raise ValueError(f"Unknown opcode {op:#x} at {start}")
        refs = []  # (field_offset_in_code, base_for_rel, old_target)
        if fmt == "u8":
            r.u8()
        elif fmt == "u30":
            r.u30()
        elif fmt == "u30,u30":
            r.u30(); r.u30()
        elif fmt == "s24":
            fp = r.p
            off = r.s24()
            refs.append((fp, r.p, r.p + off))
        elif fmt == "switch":
            fp = r.p
            dflt = r.s24()
            refs.append((fp, start, start + dflt))
            cnt = r.u30()
            for _ in range(cnt + 1):
                cfp = r.p
                co = r.s24()
                refs.append((cfp, start, start + co))
        elif fmt == "debug":
            r.u8(); r.u30(); r.u8(); r.u30()
        insns.append((start, r.p, op, refs))
    return insns


def splice_and_relocate(code: bytes, at: int, delete_len: int, insert_bytes: bytes) -> bytes:
    insns = parse_instructions(code)
    boundaries = {s for s, _, _, _ in insns} | {len(code)}
    end_del = at + delete_len
    assert at in boundaries, f"splice start {at} not on instruction boundary"
    assert end_del in boundaries, f"splice end {end_del} not on instruction boundary"

    # Make sure no branch targets land inside the deleted region (strictly after at and before end_del)
    if delete_len > 0:
        for s, _, _, refs in insns:
            for _, _, tgt in refs:
                if at < tgt < end_del:
                    raise ValueError(f"branch from {s} jumps into deleted range ({at}..{end_del}) at {tgt}")

    delta = len(insert_bytes) - delete_len
    def map_pos(p: int) -> int:
        return p + delta if p >= end_del else p

    new_code = bytearray()
    for s, e, op, refs in insns:
        if s == at:
            new_code.extend(insert_bytes)
        if at <= s < end_del:
            continue
        chunk = bytearray(code[s:e])
        for fp, base, tgt in refs:
            new_base = map_pos(base)
            new_tgt = map_pos(tgt)
            # If a branch jumps directly to `at` from before `at`, keep it targeting the start of inserted code
            if tgt == at and s < at:
                new_tgt = at
            rel = new_tgt - new_base
            chunk[fp - s:fp - s + 3] = enc_s24(rel)
        new_code.extend(chunk)
    if at == len(code):
        new_code.extend(insert_bytes)

    # Verify the resulting instruction stream parses cleanly and every branch lands on a boundary
    new_insns = parse_instructions(bytes(new_code))
    new_bounds = {s for s, _, _, _ in new_insns} | {len(new_code)}
    for s, _, _, refs in new_insns:
        for _, _, tgt in refs:
            assert tgt in new_bounds, f"relocated branch from {s} lands at non-boundary {tgt}"
    return bytes(new_code)


class AbcContext:
    def __init__(self, abc_bytes: bytes):
        self.orig = abc_bytes
        r = Rdr(abc_bytes, 0)
        self.minor = r.u16()
        self.major = r.u16()

        self.ints_start = r.p
        n = r.u30()
        self.ints = [0] + [r.s32() for _ in range(max(0, n - 1))]
        self.ints_end = r.p
        self.extra_ints = []

        self.uints_start = r.p
        n = r.u30()
        self.uints = [0] + [r.u30() for _ in range(max(0, n - 1))]
        self.uints_end = r.p

        self.dbls_start = r.p
        n = r.u30()
        self.dbls = [0.0]
        for _ in range(max(0, n - 1)):
            self.dbls.append(struct.unpack_from("<d", abc_bytes, r.p)[0])
            r.p += 8
        self.dbls_end = r.p
        self.extra_dbls = []

        self.strs_start = r.p
        n = r.u30()
        self.strs = [""]
        for _ in range(max(0, n - 1)):
            ln = r.u30()
            self.strs.append(abc_bytes[r.p:r.p + ln].decode("utf-8", "replace"))
            r.p += ln
        self.strs_end = r.p

        # Skip namespaces, ns_sets, multinames, methods, metadata, instances, classes, scripts
        n = r.u30()
        for _ in range(max(0, n - 1)): r.u8(); r.u30()
        n = r.u30()
        for _ in range(max(0, n - 1)):
            for __ in range(r.u30()): r.u30()
        n = r.u30()
        for _ in range(max(0, n - 1)):
            k = r.u8()
            if k in (0x07, 0x0D, 0x09, 0x0E): r.u30(); r.u30()
            elif k in (0x0F, 0x10, 0x1B, 0x1C): r.u30()
            elif k == 0x1D:
                r.u30()
                for __ in range(r.u30()): r.u30()
        mc = r.u30()
        for _ in range(mc):
            pc = r.u30(); r.u30()
            for __ in range(pc): r.u30()
            r.u30(); fl = r.u8()
            if fl & 0x08:
                for __ in range(r.u30()): r.u30(); r.u8()
            if fl & 0x80:
                for __ in range(pc): r.u30()
        for _ in range(r.u30()):
            r.u30()
            for __ in range(r.u30()): r.u30(); r.u30()
        cc = r.u30()
        for _ in range(cc):
            r.u30(); r.u30(); fl = r.u8()
            if fl & 0x08: r.u30()
            for __ in range(r.u30()): r.u30()
            r.u30(); skip_traits(r)
        for _ in range(cc):
            r.u30(); skip_traits(r)
        for _ in range(r.u30()):
            r.u30(); skip_traits(r)

        self.bodies_start = r.p
        bc = r.u30()
        self.bodies = []  # list of dicts preserving exact order
        self.body_by_mid = {}
        for _ in range(bc):
            mid = r.u30()
            ms = r.u30()
            lc = r.u30()
            isd = r.u30()
            msd = r.u30()
            clen = r.u30()
            code = abc_bytes[r.p:r.p + clen]
            r.p += clen
            tail_start = r.p
            ec = r.u30()
            for __ in range(ec): r.u30(); r.u30(); r.u30(); r.u30(); r.u30()
            skip_traits(r)
            rec = {"mid": mid, "ms": ms, "lc": lc, "isd": isd, "msd": msd, "code": code, "ec": ec, "tail": abc_bytes[tail_start:r.p]}
            self.bodies.append(rec)
            self.body_by_mid[mid] = rec
        assert r.p == len(abc_bytes), f"trailing ABC bytes: {len(abc_bytes) - r.p}"

        self._int_map = {v: i for i, v in enumerate(self.ints) if i > 0}
        self._dbl_map = {v: i for i, v in enumerate(self.dbls) if i > 0}
        self._str_map = {v: i for i, v in enumerate(self.strs) if i > 0}

    def int_idx(self, v: int) -> int:
        if v in self._int_map:
            return self._int_map[v]
        idx = len(self.ints) + len(self.extra_ints)
        self.extra_ints.append(v)
        self._int_map[v] = idx
        return idx

    def dbl_idx(self, v: float) -> int:
        if v in self._dbl_map:
            return self._dbl_map[v]
        idx = len(self.dbls) + len(self.extra_dbls)
        self.extra_dbls.append(v)
        self._dbl_map[v] = idx
        return idx

    def str_idx(self, s: str) -> int:
        assert s in self._str_map, f"String not in ABC pool: {s!r}"
        return self._str_map[s]

    def rebuild(self) -> bytes:
        out = bytearray()
        out.extend(self.orig[:self.ints_start])
        all_ints = self.ints[1:] + self.extra_ints
        out.extend(enc_u30(len(all_ints) + 1))
        for v in all_ints:
            out.extend(enc_s32(v))
        out.extend(self.orig[self.uints_start:self.dbls_start])
        all_dbls = self.dbls[1:] + self.extra_dbls
        out.extend(enc_u30(len(all_dbls) + 1))
        for v in all_dbls:
            out.extend(struct.pack("<d", v))
        out.extend(self.orig[self.strs_start:self.bodies_start])
        out.extend(enc_u30(len(self.bodies)))
        for rec in self.bodies:
            out.extend(enc_u30(rec["mid"]))
            out.extend(enc_u30(rec["ms"]))
            out.extend(enc_u30(rec["lc"]))
            out.extend(enc_u30(rec["isd"]))
            out.extend(enc_u30(rec["msd"]))
            out.extend(enc_u30(len(rec["code"])))
            out.extend(rec["code"])
            out.extend(rec["tail"])
        return bytes(out)


def find_pattern(code: bytes, pat: bytes, label: str) -> int:
    idx = code.find(pat)
    assert idx != -1, f"Signature not found for {label}"
    assert code.find(pat, idx + 1) == -1, f"Signature not unique for {label}"
    return idx


def patch_widescreen_abc(raw: bytearray, target_fps: float = 240.0) -> bytes:
    # Locate DoABC tag 323 ("boot_ffc6")
    nbits = raw[8] >> 3
    rect_bytes = (5 + nbits * 4 + 7) // 8
    pos = 8 + rect_bytes + 4
    abc_idx = 0
    target_span = None
    while pos < len(raw):
        tag_start = pos
        hdr = struct.unpack_from("<H", raw, pos)[0]; pos += 2
        code_t, length = hdr >> 6, hdr & 0x3F
        if length == 0x3F:
            length = struct.unpack_from("<I", raw, pos)[0]; pos += 4
        if code_t == 82:
            if abc_idx == 323:
                nul = raw.index(b"\x00", pos + 4)
                tname = raw[pos + 4:nul].decode("utf-8", "replace")
                assert tname == "boot_ffc6", f"Expected boot_ffc6, got {tname}"
                target_span = (tag_start, pos, pos + length, nul + 1)
                break
            abc_idx += 1
        elif code_t == 0:
            break
        pos += length
    assert target_span is not None, "DoABC boot_ffc6 (idx 323) not found"
    tag_start, hdr_end, tag_end, abc_start = target_span
    abc_prefix = bytes(raw[hdr_end:abc_start])
    ctx = AbcContext(bytes(raw[abc_start:tag_end]))

    # Known multiname IDs in abc 323 (verified against boot_ffc6)
    MN_WIDTH = 146
    MN_HEIGHT = 157
    MN_X = 4854
    MN_Y = 4855
    MN_ALPHA = 4860
    MN_SCALE = 4861
    MN_COLOR = 139
    MN_VISIBLE = 4850
    MN_SCALEX = 8829
    MN_SCALEY = 8830
    MN_RIGHT = 5083
    MN_TEXTURE = 7941
    MN_TEX_SMOOTH = 4910
    MN_BILINEAR = 14259
    MN_TEXSMOOTH_CLS = 4915
    MN_IMAGE = 5091
    MN_QUAD = 4764
    MN_SET_VERTEX_COLOR = 54086
    MN_ADD_CHILD_AT = 27879
    MN_GET_CHILD_AT = 38107
    MN_NUM_CHILDREN = 6231
    MN_GET_BOUNDS = 5074
    MN_GET_IMAGE = 5096
    MN_ALIGN_PIVOT = 14933
    MN_ALIGN = 4470
    MN_CENTER = 4471
    MN_TOP = 30752
    MN_LOCAL_LAYER = 27703
    MN_MAX_RECT = 27716
    MN_SAFE_AREA = 27717
    MN_BG_LAYER = 28595
    MN_LAYER = 27779
    MN_PX_BG_LAYER = 51280
    MN_NORMAL_BG_WRAP = 51380
    MN_VIEW_ASSET = 31349
    MN_BG_VIEW = 56865
    MN_TOWN_BG_VIEW = 53066
    MN_SIZE = 6189
    MN_TEMPLATE_VIEW = 38812
    MN_MSG_WINDOW = 60463
    MN_MATH = 78
    MN_MIN = 55
    MN_MAX = 57
    MN_CEIL = 4933
    MN_LAYOUT = 27909
    MN_GET_CONTAINER = 27766
    MN_UI_CTR = 20511
    MN_BASE_WIDTH = 63740
    MN_SET_VERTEX_ALPHA = 54214
    MN_ADD_CHILD = 151
    MN_HEADER_MENU = 32039
    MN_SKIP_BTN_CTR = 60306
    MN_BG_ANIM = 7692
    MN_BG_BLUR_IMG = 54176
    MN_BG_OBJ = 28652
    MN_STORY_IMAGE = 7727

    def emit_maxrect_prop(a: Asm, prop: int) -> None:
        a.findproperty(MN_MAX_RECT).getproperty(MN_MAX_RECT).getproperty(prop)

    def emit_fade_to_dark(a: Asm, img_reg: int, emit_layer, t_q: int, t_left: int, t_right: int, pfx: str, dark_rgb: int = 0x0A0E14, fade_w: float = 180.0) -> None:
        """Fill background behind a centered banner with dark_rgb and fade both outer edges smoothly to dark_rgb."""
        # Solid dark backdrop at index 0 spanning maxRect width and banner height
        a.findpropstrict(MN_QUAD)
        emit_maxrect_prop(a, MN_WIDTH)
        a.getlocal(img_reg).getproperty(MN_HEIGHT)
        a.pushint_val(dark_rgb)
        a.constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q); emit_maxrect_prop(a, MN_X); a.initproperty(MN_X)
        a.getlocal(t_q).getlocal(img_reg).getproperty(MN_Y).initproperty(MN_Y)
        emit_layer(a); a.getlocal(t_q).pushbyte(0).callpropvoid(MN_ADD_CHILD_AT, 2)

        # Compute banner left/right edges; only add fade overlays when viewport is wider than the banner
        a.getlocal(img_reg).getproperty(MN_X).convert_d()
        a.getlocal(img_reg).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply()
        a.subtract().setlocal(t_left)
        a.getlocal(img_reg).getproperty(MN_X).convert_d()
        a.getlocal(img_reg).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply()
        a.add().setlocal(t_right)

        # Left fade: [t_left - 2 .. t_left - 2 + fade_w], alpha 1 -> 0
        a.getlocal(t_left); emit_maxrect_prop(a, MN_X); a.convert_d().ifgt(f"{pfx}_do_left")
        a.jump(f"{pfx}_right")
        a.label(f"{pfx}_do_left")
        a.findpropstrict(MN_QUAD).pushdbl_val(fade_w).getlocal(img_reg).getproperty(MN_HEIGHT).pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q).getlocal(t_left).pushdbl_val(2.0).subtract().initproperty(MN_X)
        a.getlocal(t_q).getlocal(img_reg).getproperty(MN_Y).initproperty(MN_Y)
        a.getlocal(t_q).pushbyte(0).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(1).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(2).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(3).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)

        # Right fade: [t_right + 2 - fade_w .. t_right + 2], alpha 0 -> 1
        a.label(f"{pfx}_right")
        emit_maxrect_prop(a, MN_X); a.convert_d(); emit_maxrect_prop(a, MN_WIDTH); a.convert_d().add()
        a.getlocal(t_right).ifgt(f"{pfx}_do_right")
        a.jump(f"{pfx}_done")
        a.label(f"{pfx}_do_right")
        a.findpropstrict(MN_QUAD).pushdbl_val(fade_w).getlocal(img_reg).getproperty(MN_HEIGHT).pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q).getlocal(t_right).pushdbl_val(fade_w - 2.0).subtract().initproperty(MN_X)
        a.getlocal(t_q).getlocal(img_reg).getproperty(MN_Y).initproperty(MN_Y)
        a.getlocal(t_q).pushbyte(0).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(1).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(2).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(3).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
        a.label(f"{pfx}_done")

    def emit_fade_to_dark_inset(a: Asm, img_reg: int, emit_layer, t_q: int, t_left: int, t_right: int, pfx: str, inset: float = 180.0, dark_rgb: int = 0x0A0E14, fade_w: float = 200.0) -> None:
        """Mask out baked side borders (inset px) with solid dark_rgb and fade the inner art edges smoothly to dark_rgb."""
        # Solid dark backdrop at index 0 spanning maxRect width and image height
        a.findpropstrict(MN_QUAD)
        emit_maxrect_prop(a, MN_WIDTH)
        a.getlocal(img_reg).getproperty(MN_HEIGHT)
        a.pushint_val(dark_rgb)
        a.constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q); emit_maxrect_prop(a, MN_X); a.initproperty(MN_X)
        a.getlocal(t_q).getlocal(img_reg).getproperty(MN_Y).initproperty(MN_Y)
        emit_layer(a); a.getlocal(t_q).pushbyte(0).callpropvoid(MN_ADD_CHILD_AT, 2)

        # Compute inner art edges (after inset border on each side)
        a.getlocal(img_reg).getproperty(MN_X).convert_d()
        a.getlocal(img_reg).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply()
        a.subtract().pushdbl_val(inset).add().setlocal(t_left)
        a.getlocal(img_reg).getproperty(MN_X).convert_d()
        a.getlocal(img_reg).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply()
        a.add().pushdbl_val(inset).subtract().setlocal(t_right)

        # Left side mask [maxRect.x .. t_left + 2] + fade [t_left .. t_left + fade_w]
        a.getlocal(t_left); emit_maxrect_prop(a, MN_X); a.convert_d().ifgt(f"{pfx}_do_left")
        a.jump(f"{pfx}_right")
        a.label(f"{pfx}_do_left")
        a.findpropstrict(MN_QUAD)
        a.getlocal(t_left).pushdbl_val(2.0).add(); emit_maxrect_prop(a, MN_X); a.convert_d().subtract()
        a.getlocal(img_reg).getproperty(MN_HEIGHT).pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q); emit_maxrect_prop(a, MN_X); a.initproperty(MN_X)
        a.getlocal(t_q).getlocal(img_reg).getproperty(MN_Y).initproperty(MN_Y)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
        a.findpropstrict(MN_QUAD).pushdbl_val(fade_w).getlocal(img_reg).getproperty(MN_HEIGHT).pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q).getlocal(t_left).initproperty(MN_X)
        a.getlocal(t_q).getlocal(img_reg).getproperty(MN_Y).initproperty(MN_Y)
        a.getlocal(t_q).pushbyte(0).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(1).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(2).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(3).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)

        # Right side mask [t_right - 2 .. maxRect.right] + fade [t_right - fade_w .. t_right]
        a.label(f"{pfx}_right")
        emit_maxrect_prop(a, MN_X); a.convert_d(); emit_maxrect_prop(a, MN_WIDTH); a.convert_d().add()
        a.getlocal(t_right).ifgt(f"{pfx}_do_right")
        a.jump(f"{pfx}_done")
        a.label(f"{pfx}_do_right")
        a.findpropstrict(MN_QUAD)
        emit_maxrect_prop(a, MN_X); a.convert_d(); emit_maxrect_prop(a, MN_WIDTH); a.convert_d().add()
        a.getlocal(t_right).pushdbl_val(2.0).subtract().subtract()
        a.getlocal(img_reg).getproperty(MN_HEIGHT).pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q).getlocal(t_right).pushdbl_val(2.0).subtract().initproperty(MN_X)
        a.getlocal(t_q).getlocal(img_reg).getproperty(MN_Y).initproperty(MN_Y)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
        a.findpropstrict(MN_QUAD).pushdbl_val(fade_w).getlocal(img_reg).getproperty(MN_HEIGHT).pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q).getlocal(t_right).pushdbl_val(fade_w).subtract().initproperty(MN_X)
        a.getlocal(t_q).getlocal(img_reg).getproperty(MN_Y).initproperty(MN_Y)
        a.getlocal(t_q).pushbyte(0).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(1).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(2).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(3).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
        a.label(f"{pfx}_done")

    def emit_fade_to_dark_rect(a: Asm, left_x: float, right_x: float, emit_y, emit_h, emit_layer, t_q: int, pfx: str, dark_rgb: int = 0x0A0E14, fade_w: float = 220.0, bot_rgb: int = None) -> None:
        """Fill background with dark_rgb (or top->bot vertical gradient), mask any overflowing art outside [left_x .. right_x], and fade edges smoothly."""
        def apply_grad(asm: Asm) -> None:
            if bot_rgb is not None and bot_rgb != dark_rgb:
                asm.getlocal(t_q).pushbyte(0).pushint_val(dark_rgb).callpropvoid(MN_SET_VERTEX_COLOR, 2)
                asm.getlocal(t_q).pushbyte(1).pushint_val(dark_rgb).callpropvoid(MN_SET_VERTEX_COLOR, 2)
                asm.getlocal(t_q).pushbyte(2).pushint_val(bot_rgb).callpropvoid(MN_SET_VERTEX_COLOR, 2)
                asm.getlocal(t_q).pushbyte(3).pushint_val(bot_rgb).callpropvoid(MN_SET_VERTEX_COLOR, 2)

        a.findpropstrict(MN_QUAD)
        emit_maxrect_prop(a, MN_WIDTH)
        emit_h(a)
        a.pushint_val(dark_rgb)
        a.constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q); emit_maxrect_prop(a, MN_X); a.initproperty(MN_X)
        a.getlocal(t_q); emit_y(a); a.initproperty(MN_Y)
        apply_grad(a)
        emit_layer(a); a.getlocal(t_q).pushbyte(0).callpropvoid(MN_ADD_CHILD_AT, 2)

        # Left solid dark mask [maxRect.x .. left_x + 2] + fade [left_x .. left_x + fade_w]
        a.pushdbl_val(left_x); emit_maxrect_prop(a, MN_X); a.convert_d().ifgt(f"{pfx}_do_left")
        a.jump(f"{pfx}_right")
        a.label(f"{pfx}_do_left")
        a.findpropstrict(MN_QUAD)
        a.pushdbl_val(left_x + 2.0); emit_maxrect_prop(a, MN_X); a.convert_d().subtract()
        emit_h(a); a.pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q); emit_maxrect_prop(a, MN_X); a.initproperty(MN_X)
        a.getlocal(t_q); emit_y(a); a.initproperty(MN_Y)
        apply_grad(a)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
        a.findpropstrict(MN_QUAD).pushdbl_val(fade_w); emit_h(a); a.pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q).pushdbl_val(left_x).initproperty(MN_X)
        a.getlocal(t_q); emit_y(a); a.initproperty(MN_Y)
        apply_grad(a)
        a.getlocal(t_q).pushbyte(0).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(1).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(2).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(3).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)

        # Right solid dark mask [right_x - 2 .. maxRect.right] + fade [right_x - fade_w .. right_x]
        a.label(f"{pfx}_right")
        emit_maxrect_prop(a, MN_X); a.convert_d(); emit_maxrect_prop(a, MN_WIDTH); a.convert_d().add()
        a.pushdbl_val(right_x).ifgt(f"{pfx}_do_right")
        a.jump(f"{pfx}_done")
        a.label(f"{pfx}_do_right")
        a.findpropstrict(MN_QUAD)
        emit_maxrect_prop(a, MN_X); a.convert_d(); emit_maxrect_prop(a, MN_WIDTH); a.convert_d().add()
        a.pushdbl_val(right_x - 2.0).subtract()
        emit_h(a); a.pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q).pushdbl_val(right_x - 2.0).initproperty(MN_X)
        a.getlocal(t_q); emit_y(a); a.initproperty(MN_Y)
        apply_grad(a)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
        a.findpropstrict(MN_QUAD).pushdbl_val(fade_w); emit_h(a); a.pushint_val(dark_rgb).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
        a.getlocal(t_q).pushdbl_val(right_x - fade_w).initproperty(MN_X)
        a.getlocal(t_q); emit_y(a); a.initproperty(MN_Y)
        apply_grad(a)
        a.getlocal(t_q).pushbyte(0).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(1).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(2).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a.getlocal(t_q).pushbyte(3).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        emit_layer(a); a.getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
        a.label(f"{pfx}_done")

    def emit_scale_right_anchored(a: Asm, emit_obj, scale_val: float, t_obj: int, t_w: int) -> None:
        """Scale a top-left-origin display object by scale_val while keeping its right edge fixed."""
        emit_obj(a); a.setlocal(t_obj)
        a.getlocal(t_obj).getproperty(MN_WIDTH).convert_d().setlocal(t_w)
        a.getlocal(t_obj).getlocal(t_obj).getproperty(MN_X).convert_d()
        a.getlocal(t_w).pushdbl_val(scale_val - 1.0).multiply().subtract().initproperty(MN_X)
        a.getlocal(t_obj).pushdbl_val(scale_val).initproperty(MN_SCALE)

    def emit_if_widescreen(a: Asm, skip_lbl: str) -> None:
        emit_maxrect_prop(a, MN_WIDTH); a.convert_d().pushdbl_val(1200.0).iflt(skip_lbl)

    def emit_tpl_bg(a: Asm) -> None:
        a.findproperty(MN_TEMPLATE_VIEW).getproperty(MN_TEMPLATE_VIEW).getproperty(MN_BG_LAYER)

    def emit_bg_layer(a: Asm) -> None:
        a.findproperty(MN_BG_LAYER).getproperty(MN_BG_LAYER)

    def emit_local_layer(a: Asm) -> None:
        a.findproperty(MN_LOCAL_LAYER).getproperty(MN_LOCAL_LAYER)

    def emit_mr_y(a: Asm) -> None:
        emit_maxrect_prop(a, MN_Y)

    def emit_mr_h(a: Asm) -> None:
        emit_maxrect_prop(a, MN_HEIGHT)

    # 1. FillImage.iinit (#86607): widen baseWidth >= 700 to 4800.0
    rec = ctx.body_by_mid[86607]
    assert rec["ec"] == 0
    a = Asm(ctx)
    a.getlocal(2).convert_d().pushdbl_val(700.0).iflt("skip_widen")
    a.getlocal(2).convert_d().pushdbl_val(4800.0).ifge("skip_widen")
    a.pushdbl_val(4800.0).setlocal(2)
    a.label("skip_widen")
    # Insert right after `constructsuper 1` (offset 15: 11 d0 d1 49 01)
    assert rec["code"][11:15] == b"\xd0\xd1\x49\x01", "FillImage.iinit signature mismatch"
    rec["code"] = splice_and_relocate(rec["code"], 15, 0, a.build())
    rec["ms"] = max(rec["ms"], 4)

    # 2. MinigameView.readyForeground (#74229): replace hardcoded `pushint 1440` with clamp(ceil(maxRect.width), 1440, 4096)
    rec = ctx.body_by_mid[74229]
    assert rec["ec"] == 0
    pat_1440 = b"\xd1\x2d" + enc_u30(ctx.int_idx(1440)) + b"\x68" + enc_u30(MN_WIDTH)
    off = find_pattern(rec["code"], pat_1440, "MinigameView.readyForeground 1440")
    a = Asm(ctx)
    a.getlocal(1)
    a.getlex(MN_MATH)
    a.pushdbl_val(4096.0)
    a.getlex(MN_MATH)
    a.pushdbl_val(1440.0)
    a.getlex(MN_MATH)
    emit_maxrect_prop(a, MN_WIDTH)
    a.callproperty(MN_CEIL, 1)
    a.callproperty(MN_MAX, 2)
    a.callproperty(MN_MIN, 2)
    a.initproperty(MN_WIDTH)
    rec["code"] = splice_and_relocate(rec["code"], off, len(pat_1440), a.build())
    rec["ms"] = max(rec["ms"], 12)

    # 3. MinigameView.run (#74228): widen backgroundView children 0 & 1 (eaeaea / efe9e6 solid fills) to maxRect
    rec = ctx.body_by_mid[74228]
    assert rec["ec"] == 0
    pat_mg_bg = (
        b"\x5e" + enc_u30(MN_BG_LAYER) + b"\x66" + enc_u30(MN_BG_LAYER) +
        b"\x5e" + enc_u30(MN_BG_VIEW) + b"\x66" + enc_u30(MN_BG_VIEW) +
        b"\x4f" + enc_u30(151) + b"\x01"
    )
    off = find_pattern(rec["code"], pat_mg_bg, "MinigameView.run bgLayer.addChild")
    tmp = rec["lc"]
    rec["lc"] += 1
    a = Asm(ctx)
    a.findproperty(MN_BG_VIEW).getproperty(MN_BG_VIEW).getproperty(MN_NUM_CHILDREN).pushbyte(2).iflt("mg_done")
    for ci in (0, 1):
        a.findproperty(MN_BG_VIEW).getproperty(MN_BG_VIEW).pushbyte(ci).callproperty(MN_GET_CHILD_AT, 1).setlocal(tmp)
        a.getlocal(tmp); emit_maxrect_prop(a, MN_X); a.initproperty(MN_X)
        a.getlocal(tmp); emit_maxrect_prop(a, MN_WIDTH); a.initproperty(MN_WIDTH)
    a.label("mg_done")
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_mg_bg), 0, a.build())
    rec["ms"] = max(rec["ms"], 8)

    # 4. CharacterScene.setupBackground (#63434): extend mask_image (child 0) and shadow_white_210 (child 1)
    #    along their -15 deg axis BEFORE addChildAt(quest_bg, 0) so the diagonal cut spans edge-to-edge
    rec = ctx.body_by_mid[63434]
    assert rec["ec"] == 0
    pat_cs_end = b"\xd1\x24\x00\x4f" + enc_u30(MN_ADD_CHILD_AT) + b"\x02\x47"
    off = find_pattern(rec["code"], pat_cs_end, "CharacterScene.setupBackground end")
    tmp_c = rec["lc"]
    tmp_e = rec["lc"] + 1
    rec["lc"] += 2
    a = Asm(ctx)
    # bgContainer is already on top of the stack right before `getlocal 1; pushbyte 0; addChildAt 2`
    a.dup().setlocal(tmp_c)
    a.getlocal(tmp_c).getproperty(MN_NUM_CHILDREN).pushbyte(1).iflt("cs_skip_mask")
    # mask_image (child 0): scaleX *= 3.0, shift (-2704.6, +724.7) along (-cos15, +sin15)
    a.getlocal(tmp_c).pushbyte(0).callproperty(MN_GET_CHILD_AT, 1).setlocal(tmp_e)
    a.getlocal(tmp_e).getlocal(tmp_e).getproperty(MN_X).pushdbl_val(2704.6).subtract().setproperty(MN_X)
    a.getlocal(tmp_e).getlocal(tmp_e).getproperty(MN_Y).pushdbl_val(724.7).add().setproperty(MN_Y)
    a.getlocal(tmp_e).getlocal(tmp_e).getproperty(MN_SCALEX).pushdbl_val(3.0).multiply().setproperty(MN_SCALEX)
    a.label("cs_skip_mask")
    a.getlocal(tmp_c).getproperty(MN_NUM_CHILDREN).pushbyte(2).iflt("cs_skip_shadow")
    # shadow_white_210 (child 1): flipped a < 0, scaleX *= 3.0, shift (+2816.6, -754.7)
    a.getlocal(tmp_c).pushbyte(1).callproperty(MN_GET_CHILD_AT, 1).setlocal(tmp_e)
    a.getlocal(tmp_e).getlocal(tmp_e).getproperty(MN_X).pushdbl_val(2816.6).add().setproperty(MN_X)
    a.getlocal(tmp_e).getlocal(tmp_e).getproperty(MN_Y).pushdbl_val(754.7).subtract().setproperty(MN_Y)
    a.getlocal(tmp_e).getlocal(tmp_e).getproperty(MN_SCALEX).pushdbl_val(3.0).multiply().setproperty(MN_SCALEX)
    a.label("cs_skip_shadow")
    # Keep the original `getlocal 1; pushbyte 0; addChildAt 2; returnvoid` right after (consumes bgContainer)
    rec["code"] = splice_and_relocate(rec["code"], off, 0, a.build())
    rec["ms"] = max(rec["ms"], 11)

    # 5. CharacterSceneBackgroundView.run (#62725): add clean stone-gradient Quad behind normalBackgroundWrapper
    #    in pixelArtBackgroundLayer (note: parent pixelArtLayer has scale=6!). Do NOT touch pixelArtBlurryBackgroundLayer,
    #    which sits above the scene and is toggled via blurryBackgroundImage.visible/alpha.
    rec = ctx.body_by_mid[62725]
    assert rec["ec"] == 0
    pat_csb_end = b"\x5e" + enc_u30(51321)  # findproperty commandDeliver
    off = find_pattern(rec["code"], pat_csb_end, "CharacterSceneBackgroundView.run commandDeliver")
    t_q = rec["lc"]
    rec["lc"] += 1
    a = Asm(ctx)
    a.findpropstrict(MN_QUAD)
    emit_maxrect_prop(a, MN_WIDTH); a.convert_d().pushdbl_val(6.0).divide()
    emit_maxrect_prop(a, MN_HEIGHT); a.convert_d().pushdbl_val(6.0).divide()
    a.pushint_val(0xE0E2DC)
    a.constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
    a.getlocal(t_q); emit_maxrect_prop(a, MN_X); a.convert_d().pushdbl_val(6.0).divide(); a.initproperty(MN_X)
    a.getlocal(t_q); emit_maxrect_prop(a, MN_Y); a.convert_d().pushdbl_val(6.0).divide(); a.initproperty(MN_Y)
    a.getlocal(t_q).pushbyte(0).pushint_val(0xCFD2CE).callpropvoid(MN_SET_VERTEX_COLOR, 2)
    a.getlocal(t_q).pushbyte(1).pushint_val(0xCFD2CE).callpropvoid(MN_SET_VERTEX_COLOR, 2)
    a.getlocal(t_q).pushbyte(2).pushint_val(0xE7E7E1).callpropvoid(MN_SET_VERTEX_COLOR, 2)
    a.getlocal(t_q).pushbyte(3).pushint_val(0xE7E7E1).callpropvoid(MN_SET_VERTEX_COLOR, 2)
    a.findproperty(MN_PX_BG_LAYER).getproperty(MN_PX_BG_LAYER).getlocal(t_q).pushbyte(0).callpropvoid(MN_ADD_CHILD_AT, 2)
    rec["code"] = splice_and_relocate(rec["code"], off, 0, a.build())
    rec["ms"] = max(rec["ms"], 11)

    # 6. ComicListView.getTownBackgroundAreaX (#65033): center the 4200px town map cleanly
    rec = ctx.body_by_mid[65033]
    assert rec["ec"] == 0
    a = Asm(ctx)
    a.getlocal(0).emit(b"\x30")  # pushscope
    emit_maxrect_prop(a, MN_X)
    a.findproperty(MN_TOWN_BG_VIEW).getproperty(MN_TOWN_BG_VIEW).getproperty(MN_SIZE).getproperty(MN_WIDTH)
    a.pushdbl_val(1080.0).subtract().pushdbl_val(2.0).divide()
    a.add().convert_d().returnvalue()
    rec["code"] = a.build()
    rec["ms"] = max(rec["ms"], 4)

    # 7. MessageWindowView.run (#78521): widen shadow_top_60 (child 0 of messageWindow) to maxRect.x / width
    rec = ctx.body_by_mid[78521]
    assert rec["ec"] == 0
    pat_mw_add = (
        b"\x5e" + enc_u30(MN_BG_LAYER) + b"\x66" + enc_u30(MN_BG_LAYER) +
        b"\x5e" + enc_u30(MN_MSG_WINDOW) + b"\x66" + enc_u30(MN_MSG_WINDOW) +
        b"\x4f" + enc_u30(151) + b"\x01"
    )
    off = find_pattern(rec["code"], pat_mw_add, "MessageWindowView.run addChild")
    tmp = rec["lc"]
    rec["lc"] += 1
    a = Asm(ctx)
    a.findproperty(MN_MSG_WINDOW).getproperty(MN_MSG_WINDOW).getproperty(MN_NUM_CHILDREN).pushbyte(1).iflt("mw_done")
    a.findproperty(MN_MSG_WINDOW).getproperty(MN_MSG_WINDOW).pushbyte(0).callproperty(MN_GET_CHILD_AT, 1).setlocal(tmp)
    a.getlocal(tmp); emit_maxrect_prop(a, MN_X); a.initproperty(MN_X)
    a.getlocal(tmp); emit_maxrect_prop(a, MN_WIDTH); a.initproperty(MN_WIDTH)
    a.label("mw_done")
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_mw_add), 0, a.build())
    rec["ms"] = max(rec["ms"], 11)

    # 8. StoryBackgroundView.change (#78260): fill outer backdrop with dark (0x0A0E14) and fade crisp 6x bg edges to dark
    rec = ctx.body_by_mid[78260]
    assert rec["ec"] == 0
    assert rec["code"][-1:] == b"\x47", "StoryBackgroundView.change must end with returnvoid"
    t_img = rec["lc"]
    t_q = rec["lc"] + 1
    t_left = rec["lc"] + 2
    t_right = rec["lc"] + 3
    rec["lc"] += 4
    a = Asm(ctx)
    a.getlocal(4).getproperty(41).pushbyte(0).ifne("sb_hide")  # local4.index != 0 -> Option.None
    a.findproperty(MN_STORY_IMAGE).getproperty(MN_STORY_IMAGE).setlocal(t_img)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).getproperty(MN_NUM_CHILDREN).pushbyte(4).ifge("sb_reuse")
    # Create [backdrop@0, image@1, left_fade@2, right_fade@3]
    a.findpropstrict(MN_QUAD).pushdbl_val(100.0).pushdbl_val(100.0).pushint_val(0x0A0E14).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).getlocal(t_q).pushbyte(0).callpropvoid(MN_ADD_CHILD_AT, 2)
    a.findpropstrict(MN_QUAD).pushdbl_val(220.0).pushdbl_val(100.0).pushint_val(0x0A0E14).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
    a.getlocal(t_q).pushbyte(0).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
    a.getlocal(t_q).pushbyte(1).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
    a.getlocal(t_q).pushbyte(2).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
    a.getlocal(t_q).pushbyte(3).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
    a.findpropstrict(MN_QUAD).pushdbl_val(220.0).pushdbl_val(100.0).pushint_val(0x0A0E14).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
    a.getlocal(t_q).pushbyte(0).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
    a.getlocal(t_q).pushbyte(1).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
    a.getlocal(t_q).pushbyte(2).pushdbl_val(0.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
    a.getlocal(t_q).pushbyte(3).pushdbl_val(1.0).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).getlocal(t_q).callpropvoid(MN_ADD_CHILD, 1)
    a.label("sb_reuse")
    # Update full-screen dark backdrop
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).pushbyte(0).callproperty(MN_GET_CHILD_AT, 1).setlocal(t_q)
    a.getlocal(t_q); emit_maxrect_prop(a, MN_X); a.initproperty(MN_X)
    a.getlocal(t_q); emit_maxrect_prop(a, MN_Y); a.initproperty(MN_Y)
    a.getlocal(t_q); emit_maxrect_prop(a, MN_WIDTH); a.initproperty(MN_WIDTH)
    a.getlocal(t_q); emit_maxrect_prop(a, MN_HEIGHT); a.initproperty(MN_HEIGHT)
    a.getlocal(t_q).pushtrue().initproperty(MN_VISIBLE)
    # Compute image left/right edges
    a.getlocal(t_img).getproperty(MN_X).convert_d().getlocal(t_img).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply().subtract().setlocal(t_left)
    a.getlocal(t_img).getproperty(MN_X).convert_d().getlocal(t_img).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply().add().setlocal(t_right)
    # Left fade (child 2)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).pushbyte(2).callproperty(MN_GET_CHILD_AT, 1).setlocal(t_q)
    a.getlocal(t_left); emit_maxrect_prop(a, MN_X); a.convert_d().ifgt("sb_show_l")
    a.getlocal(t_q).pushfalse().initproperty(MN_VISIBLE)
    a.jump("sb_check_r")
    a.label("sb_show_l")
    a.getlocal(t_q).getlocal(t_left).pushdbl_val(2.0).subtract().initproperty(MN_X)
    a.getlocal(t_q).getlocal(t_img).getproperty(MN_Y).initproperty(MN_Y)
    a.getlocal(t_q).pushdbl_val(220.0).initproperty(MN_WIDTH)
    a.getlocal(t_q).getlocal(t_img).getproperty(MN_HEIGHT).initproperty(MN_HEIGHT)
    a.getlocal(t_q).pushtrue().initproperty(MN_VISIBLE)
    # Right fade (child 3)
    a.label("sb_check_r")
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).pushbyte(3).callproperty(MN_GET_CHILD_AT, 1).setlocal(t_q)
    emit_maxrect_prop(a, MN_X); a.convert_d(); emit_maxrect_prop(a, MN_WIDTH); a.convert_d().add()
    a.getlocal(t_right).ifgt("sb_show_r")
    a.getlocal(t_q).pushfalse().initproperty(MN_VISIBLE)
    a.jump("sb_done")
    a.label("sb_show_r")
    a.getlocal(t_q).getlocal(t_right).pushdbl_val(218.0).subtract().initproperty(MN_X)
    a.getlocal(t_q).getlocal(t_img).getproperty(MN_Y).initproperty(MN_Y)
    a.getlocal(t_q).pushdbl_val(220.0).initproperty(MN_WIDTH)
    a.getlocal(t_q).getlocal(t_img).getproperty(MN_HEIGHT).initproperty(MN_HEIGHT)
    a.getlocal(t_q).pushtrue().initproperty(MN_VISIBLE)
    a.jump("sb_done")
    a.label("sb_hide")
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).getproperty(MN_NUM_CHILDREN).pushbyte(4).iflt("sb_done")
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).pushbyte(0).callproperty(MN_GET_CHILD_AT, 1).pushfalse().initproperty(MN_VISIBLE)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).pushbyte(2).callproperty(MN_GET_CHILD_AT, 1).pushfalse().initproperty(MN_VISIBLE)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).pushbyte(3).callproperty(MN_GET_CHILD_AT, 1).pushfalse().initproperty(MN_VISIBLE)
    a.label("sb_done")
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a.build())
    rec["ms"] = max(rec["ms"], 8)

    # 9. EncyclopediaTopView.run (#65466): fade centered 1440px top_background smoothly to dark at both sides
    rec = ctx.body_by_mid[65466]
    assert rec["ec"] == 0
    pat_ency = (
        b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
        b"\x66" + enc_u30(MN_BG_LAYER) + b"\xd1\x24\x00\x4f" + enc_u30(MN_ADD_CHILD_AT) + b"\x02"
    )
    off = find_pattern(rec["code"], pat_ency, "EncyclopediaTopView.run top_background addChildAt")
    base = rec["lc"]
    rec["lc"] += 3
    a = Asm(ctx)
    emit_fade_to_dark(
        a, 1,
        lambda asm: asm.findproperty(MN_TEMPLATE_VIEW).getproperty(MN_TEMPLATE_VIEW).getproperty(MN_BG_LAYER),
        base, base + 1, base + 2,
        "ency"
    )
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_ency), 0, a.build())
    rec["ms"] = max(rec["ms"], 13)

    # 10. QuestLikeSceneTemplateView.backgroundImageLoaded (#85216): fade centered Encyclopedia list + Event/Shop headers to dark
    rec = ctx.body_by_mid[85216]
    assert rec["ec"] == 0
    assert rec["code"][-1:] == b"\x47", "QuestLikeSceneTemplateView.backgroundImageLoaded must end with returnvoid"
    base = rec["lc"]
    rec["lc"] += 3
    a = Asm(ctx)
    emit_fade_to_dark(
        a, 2,
        lambda asm: asm.findproperty(MN_BG_LAYER).getproperty(MN_BG_LAYER),
        base, base + 1, base + 2,
        "qst"
    )
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a.build())
    rec["ms"] = max(rec["ms"], 8)

    # 11. TitleView.run (#79080): dark backdrop behind keyVisualAnimation + fade its 1440px edges to dark
    #     (inserted right after keyVisualAnimation addChild so particleLayer, logo, and TAP TO START stay bright)
    rec = ctx.body_by_mid[79080]
    assert rec["ec"] == 0
    pat_title_kv = (
        b"\x5e" + enc_u30(MN_BG_LAYER) + b"\x66" + enc_u30(MN_BG_LAYER) +
        b"\x5e" + enc_u30(60833) + b"\x66" + enc_u30(60833) +
        b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01"
    )
    off = find_pattern(rec["code"], pat_title_kv, "TitleView.run keyVisualAnimation addChild")
    t_q = rec["lc"]
    rec["lc"] += 1
    a = Asm(ctx)
    emit_fade_to_dark_rect(a, -180.0, 1260.0, emit_mr_y, emit_mr_h, emit_bg_layer, t_q, "ttl", dark_rgb=0x114A82, fade_w=110.0, bot_rgb=0x2B385C)
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_title_kv), 0, a.build())
    rec["ms"] = max(rec["ms"], 10)

    # 12. QuestLikeSceneTemplateView.pixelArtBackgroundLoaded (#85218): fade centered pixel art bg to dark
    rec = ctx.body_by_mid[85218]
    assert rec["ec"] == 0
    assert rec["code"][-1:] == b"\x47"
    base = rec["lc"]; rec["lc"] += 3
    a = Asm(ctx)
    emit_fade_to_dark(a, 2, emit_bg_layer, base, base + 1, base + 2, "qpx", fade_w=220.0)
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a.build())
    rec["ms"] = max(rec["ms"], 8)

    # 13. ShopLikeSceneTemplateView.backgroundImageLoaded (#85256): fade centered shop bg to dark
    rec = ctx.body_by_mid[85256]
    assert rec["ec"] == 0
    assert rec["code"][-1:] == b"\x47"
    base = rec["lc"]; rec["lc"] += 3
    a = Asm(ctx)
    emit_fade_to_dark(a, 2, emit_tpl_bg, base, base + 1, base + 2, "shpi", fade_w=220.0)
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a.build())
    rec["ms"] = max(rec["ms"], 8)

    # 14. RichShopBackgroundView.backgroundAnimationLoaded (#85266): fade 1440px animated shop bg to dark
    rec = ctx.body_by_mid[85266]
    assert rec["ec"] == 0
    pat_rshop = (
        b"\x5e" + enc_u30(MN_BG_LAYER) + b"\x66" + enc_u30(MN_BG_LAYER) +
        b"\xd1\x24\x00\x4f" + enc_u30(MN_ADD_CHILD_AT) + b"\x02"
    )
    off = find_pattern(rec["code"], pat_rshop, "RichShopBackgroundView addChildAt")
    t_q = rec["lc"]; rec["lc"] += 1
    a = Asm(ctx)
    emit_fade_to_dark_rect(a, -180.0, 1260.0, emit_mr_y, emit_mr_h, emit_bg_layer, t_q, "rshp", fade_w=220.0)
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_rshop), 0, a.build())
    rec["ms"] = max(rec["ms"], 10)

    # 15. ShopLikeSceneTemplateView.run (#85242): fade 1440px shop bg image (local11) to dark
    rec = ctx.body_by_mid[85242]
    assert rec["ec"] == 0
    pat_shop_run = (
        b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
        b"\x66" + enc_u30(MN_BG_LAYER) + b"\x62\x0b\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01"
    )
    off = find_pattern(rec["code"], pat_shop_run, "ShopLikeSceneTemplateView.run bg addChild")
    t_q = rec["lc"]; rec["lc"] += 1
    a = Asm(ctx)
    emit_fade_to_dark_rect(a, -180.0, 1260.0, emit_mr_y, emit_mr_h, emit_tpl_bg, t_q, "shpr", fade_w=220.0)
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_shop_run), 0, a.build())
    rec["ms"] = max(rec["ms"], 10)

    # 16. EventTopSceneView.run (#68243) & SideStoryEventSelectView.run (#68048):
    #     fade event_top_bg (tavern pixel art + grey side stripes) smoothly to dark BEFORE guild girl is added
    for mid, label, pfx in (
        (68243, "EventTopSceneView.run event_top_bg", "evtp"),
        (68048, "SideStoryEventSelectView.run event_top_bg", "sdst"),
    ):
        rec = ctx.body_by_mid[mid]
        assert rec["ec"] == 0
        pat_ev = (
            b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
            b"\x66" + enc_u30(MN_BG_LAYER) + b"\xd1\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01"
        )
        off = find_pattern(rec["code"], pat_ev, label)
        base = rec["lc"]; rec["lc"] += 3
        a = Asm(ctx)
        # Mask the 180px grey border on each side of event_top_bg and fade 200px inward over the tavern walls
        emit_fade_to_dark_inset(a, 1, emit_tpl_bg, base, base + 1, base + 2, pfx, inset=180.0, fade_w=200.0)
        rec["code"] = splice_and_relocate(rec["code"], off + len(pat_ev), 0, a.build())
        rec["ms"] = max(rec["ms"], 11)

    # 17. EpisodeCharacterSelectView.run (#63377), CharacterQuestSelectView.run (#64797),
    #     CharacterVoiceSceneView.run (#64843): centered templateView.backgroundLayer images in local1
    for mid, label, pfx in (
        (63377, "EpisodeCharacterSelectView.run", "epcs"),
        (64797, "CharacterQuestSelectView.run", "chqs"),
        (64843, "CharacterVoiceSceneView.run", "chvc"),
    ):
        rec = ctx.body_by_mid[mid]
        assert rec["ec"] == 0
        pat_l1 = (
            b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
            b"\x66" + enc_u30(MN_BG_LAYER) + b"\xd1\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01"
        )
        off = find_pattern(rec["code"], pat_l1, label)
        base = rec["lc"]; rec["lc"] += 3
        a = Asm(ctx)
        emit_fade_to_dark(a, 1, emit_tpl_bg, base, base + 1, base + 2, pfx, fade_w=220.0)
        rec["code"] = splice_and_relocate(rec["code"], off + len(pat_l1), 0, a.build())
        rec["ms"] = max(rec["ms"], 11)

    # 18. MultiBattleRoomView.run (#61247) & PartySelectView.run (#74913):
    #     centered background_town_hall pixel art on starlingLocalLayer
    for mid, label, pfx in (
        (61247, "MultiBattleRoomView.run", "mbrm"),
        (74913, "PartySelectView.run", "psel"),
    ):
        rec = ctx.body_by_mid[mid]
        assert rec["ec"] == 0
        pat_th = (
            b"\x5e" + enc_u30(MN_LOCAL_LAYER) + b"\x66" + enc_u30(MN_LOCAL_LAYER) +
            b"\xd1\x24\x00\x4f" + enc_u30(MN_ADD_CHILD_AT) + b"\x02"
        )
        off = find_pattern(rec["code"], pat_th, label)
        base = rec["lc"]; rec["lc"] += 3
        a = Asm(ctx)
        emit_fade_to_dark(a, 1, emit_local_layer, base, base + 1, base + 2, pfx, fade_w=220.0)
        rec["code"] = splice_and_relocate(rec["code"], off + len(pat_th), 0, a.build())
        rec["ms"] = max(rec["ms"], 13)

    # 19. CharacterInformationView.run (#64759): 1440px background_blurry on starlingLocalLayer
    rec = ctx.body_by_mid[64759]
    assert rec["ec"] == 0
    pat_ci = (
        b"\x5e" + enc_u30(MN_LOCAL_LAYER) + b"\x66" + enc_u30(MN_LOCAL_LAYER) +
        b"\xd1\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01"
    )
    off = find_pattern(rec["code"], pat_ci, "CharacterInformationView.run bg")
    t_q = rec["lc"]; rec["lc"] += 1
    a = Asm(ctx)
    emit_fade_to_dark_rect(a, -180.0, 1260.0, emit_mr_y, emit_mr_h, emit_local_layer, t_q, "cinf", fade_w=220.0)
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_ci), 0, a.build())
    rec["ms"] = max(rec["ms"], 10)

    # 20. PlayerProfileView.run (#75447): centered background on backgroundLayer
    rec = ctx.body_by_mid[75447]
    assert rec["ec"] == 0
    pat_pp = (
        b"\x5e" + enc_u30(MN_BG_LAYER) + b"\x66" + enc_u30(MN_BG_LAYER) +
        b"\x5e" + enc_u30(MN_BG_OBJ) + b"\x66" + enc_u30(MN_BG_OBJ) +
        b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01"
    )
    off = find_pattern(rec["code"], pat_pp, "PlayerProfileView.run bg")
    t_img = rec["lc"]; t_b = rec["lc"] + 1; rec["lc"] += 4
    a = Asm(ctx)
    a.findproperty(MN_BG_OBJ).getproperty(MN_BG_OBJ).setlocal(t_img)
    emit_fade_to_dark(a, t_img, emit_bg_layer, t_b, t_b + 1, t_b + 2, "pprf", fade_w=220.0)
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_pp), 0, a.build())
    rec["ms"] = max(rec["ms"], 12)

    # 21. All 1440px (x=-180) event top/quest select views on templateView.backgroundLayer
    event_bg_specs = [
        (66624, "AdventEventQuestSelectView",
            b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
            b"\x66" + enc_u30(MN_BG_LAYER) + b"\xd3\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "adv"),
        (66683, "CarnivalEventFolderSelectView",
            b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
            b"\x66" + enc_u30(MN_BG_LAYER) + b"\x5e" + enc_u30(MN_BG_ANIM) + b"\x66" + enc_u30(MN_BG_ANIM) +
            b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "crnf"),
        (66807, "CarnivalEventQuestSelectView",
            b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
            b"\x66" + enc_u30(MN_BG_LAYER) + b"\x5e" + enc_u30(MN_BG_ANIM) + b"\x66" + enc_u30(MN_BG_ANIM) +
            b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "crnq"),
        (67358, "RaidEventTopView",
            b"\xd2\x66" + enc_u30(MN_BG_LAYER) + b"\x62\x04\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "raid"),
        (67428, "RankingEventQuestSelectView",
            b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
            b"\x66" + enc_u30(MN_BG_LAYER) + b"\x5e" + enc_u30(MN_BG_BLUR_IMG) + b"\x66" + enc_u30(MN_BG_BLUR_IMG) +
            b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "rnkq"),
        (67532, "RushEventQuestSelectView",
            b"\xd3\x66" + enc_u30(MN_BG_LAYER) + b"\x5e" + enc_u30(MN_BG_ANIM) + b"\x66" + enc_u30(MN_BG_ANIM) +
            b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "rshq"),
        (67800, "RushEventTopView",
            b"\xd2\x66" + enc_u30(MN_BG_LAYER) + b"\x5e" + enc_u30(MN_BG_ANIM) + b"\x66" + enc_u30(MN_BG_ANIM) +
            b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "rsht"),
        (67970, "ScoreAttackEventQuestSelectView",
            b"\xd2\x66" + enc_u30(MN_BG_LAYER) + b"\x5e" + enc_u30(MN_BG_ANIM) + b"\x66" + enc_u30(MN_BG_ANIM) +
            b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "scra"),
        (68106, "SoloTimeAttackEventQuestSelectView",
            b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
            b"\x66" + enc_u30(MN_BG_LAYER) + b"\x5e" + enc_u30(MN_BG_ANIM) + b"\x66" + enc_u30(MN_BG_ANIM) +
            b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "staa"),
        (68333, "WorldStoryEventQuestSelectBaseView",
            b"\x5e" + enc_u30(MN_TEMPLATE_VIEW) + b"\x66" + enc_u30(MN_TEMPLATE_VIEW) +
            b"\x66" + enc_u30(MN_BG_LAYER) + b"\x5e" + enc_u30(MN_BG_ANIM) + b"\x66" + enc_u30(MN_BG_ANIM) +
            b"\x4f" + enc_u30(MN_ADD_CHILD) + b"\x01", "wstr"),
    ]
    for mid, label, pat, pfx in event_bg_specs:
        rec = ctx.body_by_mid[mid]
        assert rec["ec"] == 0
        off = find_pattern(rec["code"], pat, label)
        t_q = rec["lc"]; rec["lc"] += 1
        a = Asm(ctx)
        emit_fade_to_dark_rect(a, -180.0, 1260.0, emit_mr_y, emit_mr_h, emit_tpl_bg, t_q, pfx, fade_w=220.0)
        rec["code"] = splice_and_relocate(rec["code"], off + len(pat), 0, a.build())
        rec["ms"] = max(rec["ms"], 10)

    # 22. Widescreen UI scaling (applied when maxRect.width > 1200)
    UI_SCALE = 1.45

    # 23. HomeRankPointGaugeView.run (#72312): scale rank circle + name 1.45x (top bar stays default height)
    rec = ctx.body_by_mid[72312]
    assert rec["ec"] == 0
    assert rec["code"][-1:] == b"\x47"
    a = Asm(ctx)
    emit_if_widescreen(a, "hrpg_skip")
    a.findproperty(MN_LAYOUT).getproperty(MN_LAYOUT).pushdbl_val(UI_SCALE).initproperty(MN_SCALE)
    a.label("hrpg_skip")
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a.build())
    rec["ms"] = max(rec["ms"], 10)

    # 25. PauseButtonView (#60892): scale in-game pause button & badge 1.5x anchored to top-left
    # Note: PauseButtonView has no this.maxRect field; _loc6_ holds param1.globalLogic.getMaxRect().
    PAUSE_SCALE = 1.5
    rec = ctx.body_by_mid[60892]
    assert rec["ec"] == 0
    pat_pb = b"\x5e" + enc_u30(49865) + b"\x62\x07\x68" + enc_u30(49865)
    off = find_pattern(rec["code"], pat_pb, "PauseButtonView buttonAnimation")
    a = Asm(ctx)
    a.getlocal(6).getproperty(MN_WIDTH).convert_d().pushdbl_val(1200.0).iflt("pb_skip")
    a.findproperty(MN_LAYER).getproperty(MN_LAYER).pushdbl_val(PAUSE_SCALE).initproperty(MN_SCALE)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER)
    a.getlocal(6).getproperty(MN_X).convert_d().pushdbl_val(1.0 - PAUSE_SCALE).multiply().initproperty(MN_X)
    a.findproperty(MN_LAYER).getproperty(MN_LAYER)
    a.pushdbl_val(113.0 * (1.0 - PAUSE_SCALE) + 18.0).initproperty(MN_Y)
    a.label("pb_skip")
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_pb), 0, a.build())
    rec["ms"] = max(rec["ms"], 8)

    # 26. StoryQuestView.run (#78246): scale Skip button 1.45x right-aligned
    rec = ctx.body_by_mid[78246]
    assert rec["ec"] == 0
    pat_sq = (
        b"\x46" + enc_u30(60320) + b"\x02\x80" + enc_u30(60317) + b"\x4f" + enc_u30(60321) + b"\x02"
    )
    off = rec["code"].find(pat_sq)
    assert off != -1, "StoryQuestView skip_button constraint not found"
    assert rec["code"][off + len(pat_sq):off + len(pat_sq) + 10].endswith(b"\x24\x00"), "Expected button 0 (skip_button)"
    t_obj = rec["lc"]; t_w = rec["lc"] + 1; rec["lc"] += 2
    a = Asm(ctx)
    emit_if_widescreen(a, "sqsk_skip")
    emit_scale_right_anchored(a, lambda asm: asm.findproperty(MN_SKIP_BTN_CTR).getproperty(MN_SKIP_BTN_CTR), UI_SCALE, t_obj, t_w)
    a.label("sqsk_skip")
    rec["code"] = splice_and_relocate(rec["code"], off + len(pat_sq), 0, a.build())
    rec["ms"] = max(rec["ms"], 13)

    # 27. GachaBallMovieView.run (#70442) & TutorialGachaBallMovieView.run (#79132): scale skipButton & allSkipButton 1.45x
    pat_gc_base = (
        b"\xd2\xd2\x66" + enc_u30(MN_X) +
        b"\x5e" + enc_u30(MN_MAX_RECT) + b"\x66" + enc_u30(MN_MAX_RECT) + b"\x66" + enc_u30(MN_RIGHT) +
        b"\x2d" + enc_u30(ctx.int_idx(1080)) + b"\xa1\xa0\x75\x68" + enc_u30(MN_X)
    )
    for mid, label, pfx, count in (
        (70442, "GachaBallMovieView", "gcm", 2),
        (79132, "TutorialGachaBallMovieView", "tgcm", 1),
    ):
        rec = ctx.body_by_mid[mid]
        assert rec["ec"] == 0
        t_obj = rec["lc"]; t_w = rec["lc"] + 1; rec["lc"] += 2
        search_from = 0
        for k in range(count):
            idx = rec["code"].find(pat_gc_base, search_from)
            assert idx != -1, f"Pattern not found for {label} skip #{k}"
            a = Asm(ctx)
            emit_if_widescreen(a, f"{pfx}_{k}_skip")
            emit_scale_right_anchored(a, lambda asm: asm.getlocal(2), UI_SCALE, t_obj, t_w)
            a.label(f"{pfx}_{k}_skip")
            ins = a.build()
            rec["code"] = splice_and_relocate(rec["code"], idx + len(pat_gc_base), 0, ins)
            search_from = idx + len(pat_gc_base) + len(ins)
        rec["ms"] = max(rec["ms"], 10)

    # 28. Optimize uncached multi-pass BlurFilter in QuestResultView.run (#75914) & HomeView.run (#71788):
    #     Neither view calls .cache(), so Starling re-runs all blur passes every frame.
    #     Drop from (5/8, 5/8, 0.8) [6-8 passes at 0.8x res] to (1.75, 1.75, 0.25) [2 passes at 0.25x res at 1080p].
    MN_BLUR_FILTER = 56856
    dbl_08 = ctx.dbl_idx(0.8)
    for mid, label, blur_val in (
        (75914, "QuestResultView", 5),
        (71788, "HomeView", 8),
    ):
        rec = ctx.body_by_mid[mid]
        assert rec["ec"] == 0
        pat_blur = (
            b"\x5D" + enc_u30(MN_BLUR_FILTER) +
            bytes((0x24, blur_val, 0x24, blur_val)) +
            b"\x2F" + enc_u30(dbl_08) +
            b"\x4A" + enc_u30(MN_BLUR_FILTER) + b"\x03"
        )
        off = find_pattern(rec["code"], pat_blur, f"{label} BlurFilter")
        a = Asm(ctx)
        a.findpropstrict(MN_BLUR_FILTER)
        a.pushdbl_val(1.75)
        a.pushdbl_val(1.75)
        a.pushdbl_val(0.25)
        a.constructprop(MN_BLUR_FILTER, 3)
        rec["code"] = splice_and_relocate(rec["code"], off, len(pat_blur), a.build())
        rec["ms"] = max(rec["ms"], 6)

    # 29. Unlock UpdateTransmission.applyFrameRate (#44500) to target_fps (default 240.0).
    #     Top.frame (#27699) already uses a getTimer()-based 60 Hz fixed-timestep accumulator,
    #     so raising stage.frameRate unlocks rendering/input/Starling without speeding up gameplay.
    rec = ctx.body_by_mid[44500]
    assert rec["ec"] == 0
    assert rec["code"][:2] == b"\xd0\x30" and rec["code"][60:61] == b"\x60" and rec["code"][-1:] == b"\x47", (
        "UpdateTransmission.applyFrameRate signature mismatch"
    )
    a = Asm(ctx)
    a.pushdbl_val(float(target_fps)).setlocal(1)
    rec["code"] = rec["code"][:2] + a.build() + rec["code"][60:]
    # Verify resulting instruction stream parses cleanly
    parse_instructions(rec["code"])
    rec["ms"] = max(rec["ms"], 2)

    # 30. Disable Starling.skipUnchangedFrames (#44844) so Starling presents every frame
    #     at target_fps instead of skipping the 3/4 frames between Top.frame's 60 Hz logic ticks.
    rec = ctx.body_by_mid[44844]
    pat_skip = b"\x26\x68\xd4\xa9\x02"  # pushtrue; initproperty skipUnchangedFrames
    assert rec["code"].count(pat_skip) == 1, "skipUnchangedFrames signature mismatch"
    idx_skip = rec["code"].index(pat_skip)
    rec["code"] = rec["code"][:idx_skip] + b"\x27" + rec["code"][idx_skip + 1:]
    parse_instructions(rec["code"])

    # 31. Allow true on-demand streaming in shortened mode (AssetDownloader.isDownloaded #28152):
    #     Keep the partialDownloadedInfoFile check, but replace the shortened-mode forced-false
    #     branch with pop; pushfalse; nop*26 so Title/applyLoad accept the starter install while
    #     FileReader keeps streaming missing .hash assets lazily on demand.
    rec = ctx.body_by_mid[28152]
    pat_short = bytes.fromhex("29 60 bf 19 5e a4 13 66 a4 13 46 f0")
    pat_tail = bytes.fromhex("12 02 00 00 27 48")
    assert len(rec["code"]) >= 60, "AssetDownloader.isDownloaded too short"
    assert rec["code"][26:38] == pat_short and rec["code"][54:60] == pat_tail, (
        "AssetDownloader.isDownloaded (#28152) signature mismatch"
    )
    rec["code"] = rec["code"][:26] + b"\x29\x27" + b"\x02" * (54 - 28) + rec["code"][54:]
    parse_instructions(rec["code"])

    # 32. Prevent pausing/slowing down when the window loses focus:
    #     - devConfig.iinit (#4792): set disableApplicationDeactivate = true
    #     - Activity.application_deactivate (#28006) & application_activate (#28007):
    #       return immediately so focus changes don't toggle marker files, call
    #       KGSESSION_PAUSE/RESUME, or trigger ClockInput verification.
    rec = ctx.body_by_mid[4792]
    pat_deact = bytes.fromhex("5e ef 35 27 68 ef 35")  # findproperty; pushfalse; initproperty disableApplicationDeactivate
    assert rec["code"].count(pat_deact) == 1, "disableApplicationDeactivate signature mismatch"
    idx_deact = rec["code"].index(pat_deact)
    rec["code"] = rec["code"][:idx_deact + 3] + b"\x26" + rec["code"][idx_deact + 4:]
    parse_instructions(rec["code"])

    for mid_act, label_act in ((28006, "Activity.application_deactivate"), (28007, "Activity.application_activate")):
        rec = ctx.body_by_mid[mid_act]
        assert rec["ec"] == 0 and rec["code"][:2] == b"\xd0\x30" and rec["code"][-1:] == b"\x47", (
            f"{label_act} (#{mid_act}) signature mismatch"
        )
        rec["code"] = b"\x47"
        parse_instructions(rec["code"])

    new_abc = ctx.rebuild()
    new_tag_body = abc_prefix + new_abc
    new_tag_hdr = struct.pack("<HI", (82 << 6) | 0x3F, len(new_tag_body))
    new_raw = bytearray(raw[:tag_start]) + new_tag_hdr + new_tag_body + raw[tag_end:]
    struct.pack_into("<I", new_raw, 4, len(new_raw))
    return bytes(new_raw)


def main() -> None:
    args = sys.argv[1:]
    target_fps = 240
    if len(args) == 4 and args[2] == "--fps":
        target_fps = int(args[3])
        args = args[:2]
    elif len(args) != 2:
        sys.exit("usage: patch_swf_medium.py <src.swf> <dst.swf> [--fps <30..255>]")
    if not (30 <= target_fps <= 255):
        sys.exit("ERROR: --fps must be between 30 and 255 (SWF 8.8 fixed-point limit)")
    src, dst = args[0], args[1]
    data = open(src, "rb").read()
    assert data[:3] == b"CWS", "Expected CWS-compressed SWF"
    raw = bytearray(data[:8] + zlib.decompress(data[8:]))

    # Unlock SWF header FrameRate (8.8 fixed point right after RECT)
    nbits = raw[8] >> 3
    fps_off = 8 + (5 + nbits * 4 + 7) // 8
    orig_fps = struct.unpack_from("<H", raw, fps_off)[0] / 256.0
    assert orig_fps == 60.0, f"Unexpected SWF header fps: {orig_fps}"
    struct.pack_into("<H", raw, fps_off, target_fps * 256)

    # Original 4 fixed-offset patches
    if bytes(raw[OFF_SCALE:OFF_SCALE + len(SIG_SCALE)]) != SIG_SCALE:
        sys.exit(
            "ERROR: get_imageScale signature mismatch.\n"
            "This patcher requires World Flipper Global 0.0.81.81 (com.kakaogames.wdfp-0.0.81.81.apk)."
        )
    assert raw[OFF_SCALE + 21] == 0xB0
    raw[OFF_SCALE + 21] = 0xAF

    assert bytes(raw[OFF_NOSWAP:OFF_NOSWAP + len(SIG_NOSWAP)]) == SIG_NOSWAP, "getNativeScreenSize signature mismatch"
    assert raw.count(SIG_NOSWAP) == 1, "getNativeScreenSize signature not unique"
    raw[OFF_NOSWAP:OFF_NOSWAP + len(SIG_NOSWAP)] = b"\x02" * len(SIG_NOSWAP)

    assert bytes(raw[OFF_STORY_CHAR:OFF_STORY_CHAR + len(SIG_STORY_CHAR)]) == SIG_STORY_CHAR, "story char signature mismatch"
    assert raw.count(SIG_STORY_CHAR) == 1, "story char signature not unique"
    raw[OFF_STORY_CHAR:OFF_STORY_CHAR + len(SIG_STORY_CHAR)] = b"\x24\x00\x75" + b"\x02" * (len(SIG_STORY_CHAR) - 3)

    assert bytes(raw[OFF_STORY_BALLOON:OFF_STORY_BALLOON + len(SIG_STORY_BALLOON)]) == SIG_STORY_BALLOON, "story balloon signature mismatch"
    assert raw.count(SIG_STORY_BALLOON) == 1, "story balloon signature not unique"
    raw[OFF_STORY_BALLOON:OFF_STORY_BALLOON + 26] = b"\x24\x00\x75" + b"\x02" * 23

    # Keep Starling's SystemUtil.sApplicationActive true on deactivate so
    # executeWhenApplicationIsActive calls don't stall while unfocused.
    sig_sysutil_deact = bytes.fromhex("d0 30 27 5e 03 2b 61 03 47")
    assert raw.count(sig_sysutil_deact) == 1, "SystemUtil.onDeactivate signature mismatch"
    idx_su = raw.index(sig_sysutil_deact)
    raw[idx_su + 2] = 0x26  # pushfalse -> pushtrue

    # Widescreen UI & background patches inside DoABC boot_ffc6
    patched_raw = patch_widescreen_abc(raw, float(target_fps))

    out = patched_raw[:8] + zlib.compress(patched_raw[8:], level=6)
    assert struct.unpack_from("<I", out, 4)[0] == len(patched_raw)
    open(dst, "wb").write(out)
    print(f"Patched Medium + widescreen + BlurFilter + {target_fps} FPS unlock: {dst} ({len(out)} bytes, raw {len(patched_raw)} bytes)")


if __name__ == "__main__":
    main()
