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
   - PauseButtonView (#60892): kept at vanilla 1x scale and top-left anchor.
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
    def pushthemed(self, light: int, dark: int):
        """Push `dark` when Object.__wfDark is set, else `light` (boot_ffc6 multinames only)."""
        n = len(self.ops)
        self.getlex(29).pushstr("__wfDark").getproperty(14).branch(0x12, f"th{n}_light")
        self.pushint_val(dark).jump(f"th{n}_end")
        return self.label(f"th{n}_light").pushint_val(light).label(f"th{n}_end")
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
        self.extra_strs = []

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
        if s in self._str_map:
            return self._str_map[s]
        idx = len(self.strs) + len(self.extra_strs)
        self.extra_strs.append(s)
        self._str_map[s] = idx
        return idx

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
        if self.extra_strs:
            all_strs = self.strs[1:] + self.extra_strs
            out.extend(enc_u30(len(all_strs) + 1))
            for s in all_strs:
                sb = s.encode("utf-8")
                out.extend(enc_u30(len(sb)))
                out.extend(sb)
            out.extend(self.orig[self.strs_end:self.bodies_start])
        else:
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


def patch_widescreen_abc(raw: bytearray, target_fps: float = 240.0, any_beads: bool = False) -> bytes:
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
    a.pushthemed(0xE0E2DC, 0x25272B)
    a.constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(t_q)
    a.getlocal(t_q); emit_maxrect_prop(a, MN_X); a.convert_d().pushdbl_val(6.0).divide(); a.initproperty(MN_X)
    a.getlocal(t_q); emit_maxrect_prop(a, MN_Y); a.convert_d().pushdbl_val(6.0).divide(); a.initproperty(MN_Y)
    a.getlocal(t_q).pushbyte(0).pushthemed(0xCFD2CE, 0x16181A).callpropvoid(MN_SET_VERTEX_COLOR, 2)
    a.getlocal(t_q).pushbyte(1).pushthemed(0xCFD2CE, 0x16181A).callpropvoid(MN_SET_VERTEX_COLOR, 2)
    a.getlocal(t_q).pushbyte(2).pushthemed(0xE7E7E1, 0x34373D).callpropvoid(MN_SET_VERTEX_COLOR, 2)
    a.getlocal(t_q).pushbyte(3).pushthemed(0xE7E7E1, 0x34373D).callpropvoid(MN_SET_VERTEX_COLOR, 2)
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

    # 23. HomeRankPointGaugeView.run (#72312): replace the corner-clipped quarter-circle
    #     with a crisp floating full-circle rank badge + progress ring in widescreen.
    #     (Portrait <= 1200 stays completely untouched.)
    MN_SHAPE = 49483
    MN_GRAPHICS = 5018
    MN_BEGIN_FILL = 49693
    MN_DRAW_RECT = 49694
    MN_DRAW_CIRCLE = 46925
    MN_END_FILL = 49695
    MN_LINE_STYLE = 46924
    MN_MOVE_TO = 24914
    MN_LINE_TO = 46923
    MN_BITMAP_DATA = 7811
    MN_DRAW = 6539
    MN_TEXTURE_CLS = 7810
    MN_FROM_BITMAP_DATA = 7812
    MN_RECTANGLE = 2988
    MN_TOUCHABLE = 4871
    MN_MATRIX = 2952
    MN_TRIG_CLS = 3586
    MN_COS = 5496
    MN_SIN = 5498
    MN_FONT_GETTER_CLS = 2524
    MN_GET_FONT = 8688
    MN_FONT = 8689
    MN_FONT_NAME = 8690
    MN_TEXT_FORMAT = 133
    MN_TF_ALIGN = 8687
    MN_TEXT_FIELD = 113
    MN_TF_AUTOSIZE = 147
    MN_LEFT = 148
    MN_EMBED_FONTS = 8698
    MN_WORD_WRAP = 8699
    MN_MULTILINE = 8700
    MN_DEFAULT_TF = 143
    MN_AUTOSIZE = 149
    MN_TEXT = 155
    MN_FONT_PROP = 142
    MN_ALIGN = 171
    MN_PEEK = 27765
    MN_GET_PLAYER_NAME = 57166
    MN_GET_RANK = 57165
    MN_TO_NEXT_RANK = 57163
    MN_STD = 18
    MN_STRING = 19
    MN_STR_CLS = 11

    def emit_rank_text(asm: Asm, emit_text, size_px: int, color_rgb: tuple, y_pos: float) -> None:
        # Locals: 14=bmd, 16=fontName, 17=fmt, 18=tf, 13=mtx
        asm.findpropstrict(MN_TEXT_FORMAT).constructprop(MN_TEXT_FORMAT, 0).coerce(MN_TEXT_FORMAT).setlocal(17)
        asm.getlocal(17).getlocal(16).setproperty(MN_FONT_PROP)
        asm.getlocal(17).pushint_val(size_px).setproperty(MN_SIZE)
        asm.getlocal(17).pushthemed(*color_rgb).setproperty(MN_COLOR)
        asm.getlocal(17).getlex(MN_TF_ALIGN).getproperty(MN_CENTER).setproperty(MN_ALIGN)
        asm.findpropstrict(MN_TEXT_FIELD).constructprop(MN_TEXT_FIELD, 0).coerce(MN_TEXT_FIELD).setlocal(18)
        asm.getlocal(18).pushtrue().setproperty(MN_EMBED_FONTS)
        asm.getlocal(18).pushfalse().setproperty(MN_WORD_WRAP)
        asm.getlocal(18).pushfalse().setproperty(MN_MULTILINE)
        asm.getlocal(18).getlocal(17).setproperty(MN_DEFAULT_TF)
        asm.getlocal(18).getlex(MN_TF_AUTOSIZE).getproperty(MN_LEFT).setproperty(MN_AUTOSIZE)
        asm.getlocal(18)
        emit_text(asm)
        asm.setproperty(MN_TEXT)
        asm.findpropstrict(MN_MATRIX)
        asm.pushdbl_val(1.0).pushdbl_val(0.0).pushdbl_val(0.0).pushdbl_val(1.0)
        asm.pushdbl_val(360.0).getlocal(18).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply().subtract().convert_d()
        asm.pushdbl_val(y_pos)
        asm.constructprop(MN_MATRIX, 6).coerce(MN_MATRIX).setlocal(13)
        asm.getlocal(14).getlocal(18).getlocal(13).callpropvoid(MN_DRAW, 2)

    import math as _math
    rec = ctx.body_by_mid[72312]
    assert rec["ec"] == 0
    assert rec["code"][-1:] == b"\x47"
    a = Asm(ctx)
    emit_if_widescreen(a, "hrpg_skip")
    # Hide all original quarter-circle children inside layout
    a.findproperty(MN_LAYOUT).getproperty(MN_LAYOUT).getproperty(MN_NUM_CHILDREN).emit(b"\x73").setlocal(11)
    a.pushbyte(0).emit(b"\x73").setlocal(10)
    a.label("hrpg_hide_loop")
    a.emit(b"\x09")
    a.getlocal(10).getlocal(11).ifge("hrpg_hide_done")
    a.findproperty(MN_LAYOUT).getproperty(MN_LAYOUT).getlocal(10).callproperty(MN_GET_CHILD_AT, 1).pushfalse().setproperty(MN_VISIBLE)
    a.getlocal(10).pushbyte(1).add().emit(b"\x73").setlocal(10)
    a.jump("hrpg_hide_loop")
    a.label("hrpg_hide_done")
    # Clamp rpRatio (local 9) to [0.0, 1.0]
    a.getlocal(9).convert_d().setlocal(9)
    a.getlocal(9).pushdbl_val(0.0).ifge("hrpg_r_lo")
    a.pushdbl_val(0.0).setlocal(9)
    a.label("hrpg_r_lo")
    a.getlocal(9).pushdbl_val(1.0).iflt("hrpg_r_hi")
    a.pushdbl_val(1.0).setlocal(9)
    a.label("hrpg_r_hi")
    # Compute dynamic centered X inside the left banner zone [0 .. islandLeft] -> local 15
    # (layout local x=0 is the left edge of the screen; do NOT add maxRect.x!)
    # islandW = max(1080, maxRect.width * 0.5); badgeX = max(24, (maxRect.width - islandW) * 0.25 - 230)
    emit_maxrect_prop(a, MN_WIDTH); a.convert_d().pushdbl_val(0.5).multiply().convert_d().setlocal(15)
    a.getlocal(15).pushdbl_val(1080.0).ifge("hrpg_iw_ok")
    a.pushdbl_val(1080.0).setlocal(15)
    a.label("hrpg_iw_ok")
    emit_maxrect_prop(a, MN_WIDTH); a.convert_d().getlocal(15).subtract().convert_d().pushdbl_val(0.25).multiply().convert_d()
    a.pushdbl_val(230.0).subtract().convert_d().setlocal(15)
    a.getlocal(15).pushdbl_val(24.0).ifge("hrpg_bx_ok")
    a.pushdbl_val(24.0).setlocal(15)
    a.label("hrpg_bx_ok")
    # Canvas 760x400 anchored at x=0.0, y=148.0; clean white circular rank gauge at (360, 200)
    # blended into -2.2 deg speed-bar extensions matching the Home banner lines behind it.
    # Matrix for rotating -2.2 deg (-0.0383972435 rad) around (360, 200):
    _CX = 360.0
    _BARS = (
        # Left-anchored main white speed-ribbon body fusing screen edge -> circular bezel
        (-30.0, 114.0, 390.0, 172.0, 0xFFFFFF, 0.99),
        (-30.0,  78.0, 390.0,  26.0, 0xFFFFFF, 0.96),
        (-30.0, 296.0, 390.0,  26.0, 0xFFFFFF, 0.96),
        # Left-side inlaid cyan & yellow racing stripes matching the banner
        (-30.0,  85.0, 255.0,   7.0, 0x00FCFF, 0.95),
        (-30.0,  96.0, 185.0,   4.0, 0xFFFC00, 0.95),
        (-30.0, 302.0, 235.0,   6.0, 0xFFFC00, 0.95),
        (-30.0, 312.0, 165.0,   4.0, 0x00FCFF, 0.95),
        # Right-side staggered trailing speed bars feathering off the circle
        (360.0,  96.0, 295.0,  14.0, 0x00FCFF, 0.92),
        (360.0, 114.0, 325.0,   5.0, 0xFFFFFF, 0.95),
        (360.0, 276.0, 265.0,  12.0, 0xFFFC00, 0.92),
        (360.0, 292.0, 215.0,   5.0, 0xFFFFFF, 0.90),
    )
    _ROT_COS = 0.9992629086578914
    _ROT_SIN = -0.038387802497302685
    _ROT_TX = -7.412207616301437
    _ROT_TY = 13.967027167450685
    # Layer 1: Soft outer drop shadow matching the entire blended bar+circle silhouette
    a.findpropstrict(MN_SHAPE).constructprop(MN_SHAPE, 0).coerce(MN_SHAPE).setlocal(12)
    a.getlocal(12).getproperty(MN_GRAPHICS).setlocal(13)
    for _bx, _by, _bw, _bh, _bc, _ba in _BARS:
        if _bc == 0xFFFFFF and _bh >= 12.0:
            a.getlocal(13).pushint_val(0xFFFFFF).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
            a.getlocal(13).pushdbl_val(_bx).pushdbl_val(_by).pushdbl_val(_bw).pushdbl_val(_bh).callpropvoid(MN_DRAW_RECT, 4)
            a.getlocal(13).callpropvoid(MN_END_FILL, 0)
    a.getlocal(13).pushint_val(0xFFFFFF).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
    a.getlocal(13).pushdbl_val(_CX).pushdbl_val(200.0).pushdbl_val(184.0).callpropvoid(MN_DRAW_CIRCLE, 3)
    a.getlocal(13).callpropvoid(MN_END_FILL, 0)
    a.findpropstrict(MN_MATRIX).pushdbl_val(_ROT_COS).pushdbl_val(_ROT_SIN).pushdbl_val(-_ROT_SIN).pushdbl_val(_ROT_COS).pushdbl_val(_ROT_TX).pushdbl_val(_ROT_TY).constructprop(MN_MATRIX, 6).coerce(MN_MATRIX).setlocal(13)
    a.findpropstrict(MN_BITMAP_DATA).pushint_val(760).pushint_val(400).pushtrue().pushint_val(0).constructprop(MN_BITMAP_DATA, 4).coerce(MN_BITMAP_DATA).setlocal(14)
    a.getlocal(14).getlocal(12).getlocal(13).callpropvoid(MN_DRAW, 2)
    a.getlex(MN_TEXTURE_CLS).getlocal(14).callproperty(MN_FROM_BITMAP_DATA, 1).coerce(MN_TEXTURE_CLS).setlocal(19)
    a.findpropstrict(MN_IMAGE).getlocal(19).constructprop(MN_IMAGE, 1).coerce(MN_IMAGE).setlocal(19)
    a.getlocal(19).pushint_val(0x0B1926).setproperty(MN_COLOR)
    a.getlocal(19).pushdbl_val(0.20).setproperty(MN_ALPHA)
    a.getlocal(19).pushdbl_val(0.0).setproperty(MN_X)
    a.getlocal(19).pushdbl_val(155.0).setproperty(MN_Y)
    a.getlocal(19).pushfalse().setproperty(MN_TOUCHABLE)
    a.findproperty(MN_LAYOUT).getproperty(MN_LAYOUT).getlocal(19).callpropvoid(MN_ADD_CHILD, 1)
    # Layer 2: Blended -2.2 deg speed-bar backing shape (drawn first into 760x400 bmd)
    a.findpropstrict(MN_SHAPE).constructprop(MN_SHAPE, 0).coerce(MN_SHAPE).setlocal(12)
    a.getlocal(12).getproperty(MN_GRAPHICS).setlocal(13)
    for _bx, _by, _bw, _bh, _bc, _ba in _BARS:
        a.getlocal(13).pushthemed(_bc, 0x23262D if _bc == 0xFFFFFF and _bh >= 12.0 else _bc).pushdbl_val(_ba).callpropvoid(MN_BEGIN_FILL, 2)
        a.getlocal(13).pushdbl_val(_bx).pushdbl_val(_by).pushdbl_val(_bw).pushdbl_val(_bh).callpropvoid(MN_DRAW_RECT, 4)
        a.getlocal(13).callpropvoid(MN_END_FILL, 0)
    a.findpropstrict(MN_MATRIX).pushdbl_val(_ROT_COS).pushdbl_val(_ROT_SIN).pushdbl_val(-_ROT_SIN).pushdbl_val(_ROT_COS).pushdbl_val(_ROT_TX).pushdbl_val(_ROT_TY).constructprop(MN_MATRIX, 6).coerce(MN_MATRIX).setlocal(13)
    a.findpropstrict(MN_BITMAP_DATA).pushint_val(760).pushint_val(400).pushtrue().pushint_val(0).constructprop(MN_BITMAP_DATA, 4).coerce(MN_BITMAP_DATA).setlocal(14)
    a.getlocal(14).getlocal(12).getlocal(13).callpropvoid(MN_DRAW, 2)
    # Layer 3: Clean light circular rank medallion centered at (360, 200) on top of the bars
    a.findpropstrict(MN_SHAPE).constructprop(MN_SHAPE, 0).coerce(MN_SHAPE).setlocal(12)
    a.getlocal(12).getproperty(MN_GRAPHICS).setlocal(13)
    # Subtle outer luminous teal halo ring (r=191)
    a.getlocal(13).pushdbl_val(5.0).pushint_val(0x2BC4B6).pushdbl_val(0.22).callpropvoid(MN_LINE_STYLE, 3)
    a.getlocal(13).pushdbl_val(_CX).pushdbl_val(200.0).pushdbl_val(191.0).callpropvoid(MN_DRAW_CIRCLE, 3)
    # Thick pure-white porcelain outer bezel (r=184, hairline border 2px @ 0.08)
    a.getlocal(13).pushthemed(0xFFFFFF, 0x23262D).pushdbl_val(0.99).callpropvoid(MN_BEGIN_FILL, 2)
    a.getlocal(13).pushdbl_val(2.0).pushint_val(0x000000).pushdbl_val(0.08).callpropvoid(MN_LINE_STYLE, 3)
    a.getlocal(13).pushdbl_val(_CX).pushdbl_val(200.0).pushdbl_val(184.0).callpropvoid(MN_DRAW_CIRCLE, 3)
    a.getlocal(13).callpropvoid(MN_END_FILL, 0)
    # Subtle recessed inner dial face (r=136, cool tint 0xF3F7FA + crisp 1.5px hairline 0xDCE4EC)
    a.getlocal(13).pushthemed(0xF3F7FA, 0x17191E).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
    a.getlocal(13).pushdbl_val(1.5).pushthemed(0xDCE4EC, 0x343942).pushdbl_val(1.0).callpropvoid(MN_LINE_STYLE, 3)
    a.getlocal(13).pushdbl_val(_CX).pushdbl_val(200.0).pushdbl_val(136.0).callpropvoid(MN_DRAW_CIRCLE, 3)
    a.getlocal(13).callpropvoid(MN_END_FILL, 0)
    # 12 delicate radial watchmaker tick marks on the white bezel (r=166..174)
    for _k in range(12):
        _ang = -_math.pi * 0.5 + _k * (_math.pi / 6.0)
        _is_card = (_k % 3 == 0)
        _r0 = 166.0 if _is_card else 168.5
        _r1 = 174.5 if _is_card else 173.0
        _col = 0x24C2B3 if _is_card else 0xC8D3DF
        _alp = 0.72 if _is_card else 0.85
        _lw = 2.6 if _is_card else 1.6
        a.getlocal(13).pushdbl_val(_lw).pushthemed(_col, _col if _is_card else 0x565D69).pushdbl_val(_alp).callpropvoid(MN_LINE_STYLE, 3)
        a.getlocal(13).pushdbl_val(_CX + _r0 * _math.cos(_ang)).pushdbl_val(200.0 + _r0 * _math.sin(_ang)).callpropvoid(MN_MOVE_TO, 2)
        a.getlocal(13).pushdbl_val(_CX + _r1 * _math.cos(_ang)).pushdbl_val(200.0 + _r1 * _math.sin(_ang)).callpropvoid(MN_LINE_TO, 2)
    # Flanking teal accent dashes beside RANK label + thin hairline divider above NEXT RP
    a.getlocal(13).pushdbl_val(0.0).pushint_val(0).pushdbl_val(0.0).callpropvoid(MN_LINE_STYLE, 3)
    for _rx, _ry, _rw, _rh, _rc, _ra in (
        (_CX - 50.0, 130.0, 18.0, 2.5, 0x24C2B3, 0.65),
        (_CX + 32.0, 130.0, 18.0, 2.5, 0x24C2B3, 0.65),
        (_CX - 52.0, 236.0, 104.0, 1.5, 0xD5DFE8, 1.0),
    ):
        a.getlocal(13).pushthemed(_rc, 0x3A404A if _rc == 0xD5DFE8 else _rc).pushdbl_val(_ra).callpropvoid(MN_BEGIN_FILL, 2)
        a.getlocal(13).pushdbl_val(_rx).pushdbl_val(_ry).pushdbl_val(_rw).pushdbl_val(_rh).callpropvoid(MN_DRAW_RECT, 4)
        a.getlocal(13).callpropvoid(MN_END_FILL, 0)
    # Deep slate progress track ring (r=148, stroke=18 -> white bezel=27px)
    a.getlocal(13).pushdbl_val(18.0).pushthemed(0x262E38, 0x3A404B).pushdbl_val(1.0).callpropvoid(MN_LINE_STYLE, 3)
    a.getlocal(13).pushdbl_val(_CX).pushdbl_val(200.0).pushdbl_val(148.0).callpropvoid(MN_DRAW_CIRCLE, 3)
    # Dual-tone glossy teal progress arc clockwise from 12 o'clock (-PI/2)
    a.getlocal(9).pushdbl_val(0.005).iflt("hrpg_arc_done")
    a.getlocal(13).pushdbl_val(18.0).pushint_val(0x24C2B3).pushdbl_val(1.0).callpropvoid(MN_LINE_STYLE, 3)
    a.getlocal(13).pushdbl_val(_CX).pushdbl_val(52.0).callpropvoid(MN_MOVE_TO, 2)
    a.pushint_val(96).setlocal(11)
    a.pushbyte(1).emit(b"\x73").setlocal(10)
    a.label("hrpg_arc_loop")
    a.emit(b"\x09")
    a.getlocal(10).getlocal(11).ifgt("hrpg_arc_s1_done")
    a.pushdbl_val(-1.5707963267948966)
    a.getlocal(9).pushdbl_val(6.283185307179586).multiply()
    a.getlocal(10).convert_d().pushdbl_val(96.0).divide().multiply()
    a.add().convert_d().setlocal(19)
    a.getlocal(13)
    a.pushdbl_val(_CX).pushdbl_val(148.0).getlex(MN_TRIG_CLS).getlocal(19).callproperty(MN_COS, 1).convert_d().multiply().add().convert_d()
    a.pushdbl_val(200.0).pushdbl_val(148.0).getlex(MN_TRIG_CLS).getlocal(19).callproperty(MN_SIN, 1).convert_d().multiply().add().convert_d()
    a.callpropvoid(MN_LINE_TO, 2)
    a.getlocal(10).pushbyte(1).add().emit(b"\x73").setlocal(10)
    a.jump("hrpg_arc_loop")
    a.label("hrpg_arc_s1_done")
    # Specular inner aqua sheen along the arc
    a.getlocal(13).pushdbl_val(6.0).pushint_val(0x7CF5EA).pushdbl_val(0.58).callpropvoid(MN_LINE_STYLE, 3)
    a.getlocal(13).pushdbl_val(_CX).pushdbl_val(52.0).callpropvoid(MN_MOVE_TO, 2)
    a.pushbyte(1).emit(b"\x73").setlocal(10)
    a.label("hrpg_sheen_loop")
    a.emit(b"\x09")
    a.getlocal(10).getlocal(11).ifgt("hrpg_sheen_done")
    a.pushdbl_val(-1.5707963267948966)
    a.getlocal(9).pushdbl_val(6.283185307179586).multiply()
    a.getlocal(10).convert_d().pushdbl_val(96.0).divide().multiply()
    a.add().convert_d().setlocal(19)
    a.getlocal(13)
    a.pushdbl_val(_CX).pushdbl_val(148.0).getlex(MN_TRIG_CLS).getlocal(19).callproperty(MN_COS, 1).convert_d().multiply().add().convert_d()
    a.pushdbl_val(200.0).pushdbl_val(148.0).getlex(MN_TRIG_CLS).getlocal(19).callproperty(MN_SIN, 1).convert_d().multiply().add().convert_d()
    a.callpropvoid(MN_LINE_TO, 2)
    a.getlocal(10).pushbyte(1).add().emit(b"\x73").setlocal(10)
    a.jump("hrpg_sheen_loop")
    a.label("hrpg_sheen_done")
    # Crisp glowing tip indicator dot at leading head of progress arc
    a.getlocal(13).pushdbl_val(0.0).pushint_val(0).pushdbl_val(0.0).callpropvoid(MN_LINE_STYLE, 3)
    a.getlocal(13).pushint_val(0x24C2B3).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
    a.getlocal(13)
    a.pushdbl_val(_CX).pushdbl_val(148.0).getlex(MN_TRIG_CLS).getlocal(19).callproperty(MN_COS, 1).convert_d().multiply().add().convert_d()
    a.pushdbl_val(200.0).pushdbl_val(148.0).getlex(MN_TRIG_CLS).getlocal(19).callproperty(MN_SIN, 1).convert_d().multiply().add().convert_d()
    a.pushdbl_val(10.5).callpropvoid(MN_DRAW_CIRCLE, 3)
    a.getlocal(13).callpropvoid(MN_END_FILL, 0)
    a.getlocal(13).pushint_val(0xFFFFFF).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
    a.getlocal(13)
    a.pushdbl_val(_CX).pushdbl_val(148.0).getlex(MN_TRIG_CLS).getlocal(19).callproperty(MN_COS, 1).convert_d().multiply().add().convert_d()
    a.pushdbl_val(200.0).pushdbl_val(148.0).getlex(MN_TRIG_CLS).getlocal(19).callproperty(MN_SIN, 1).convert_d().multiply().add().convert_d()
    a.pushdbl_val(5.2).callpropvoid(MN_DRAW_CIRCLE, 3)
    a.getlocal(13).callpropvoid(MN_END_FILL, 0)
    a.label("hrpg_arc_done")
    # Composite medallion on top of the speed-bar BitmapData
    a.getlocal(14).getlocal(12).callpropvoid(MN_DRAW, 1)
    # Get World Flipper's embedded font name
    a.getlex(MN_FONT_GETTER_CLS).callproperty(MN_GET_FONT, 0).coerce(MN_FONT).getproperty(MN_FONT_NAME).setlocal(16)
    # 1. Player name
    emit_rank_text(a, lambda asm: asm.findproperty(MN_PEEK).getproperty(MN_PEEK).callproperty(MN_GET_PLAYER_NAME, 0).coerce(MN_STR_CLS), 21, (0x52606D, 0xB9C1CC), 90.0)
    # 2. RANK label
    emit_rank_text(a, lambda asm: asm.pushstr("RANK"), 15, (0x1CAFA1, 0x24C2B3), 120.0)
    # 3. Rank number
    emit_rank_text(a, lambda asm: asm.getlex(MN_STD).findproperty(MN_PEEK).getproperty(MN_PEEK).callproperty(MN_GET_RANK, 0).emit(b"\x73").callproperty(MN_STRING, 1).coerce(MN_STR_CLS), 92, (0x1B222A, 0xF4F6F8), 132.0)
    # 4. NEXT <n> RP
    emit_rank_text(a, lambda asm: asm.pushstr("NEXT ").findproperty(MN_PEEK).getproperty(MN_PEEK).callproperty(MN_TO_NEXT_RANK, 0).emit(b"\x73").add().pushstr(" RP").add().coerce(MN_STR_CLS), 17, (0x64748B, 0x98A2B0), 247.0)
    # Upload texture & place blended speed-bar rank widget flush at left screen edge
    a.getlex(MN_TEXTURE_CLS).getlocal(14).callproperty(MN_FROM_BITMAP_DATA, 1).coerce(MN_TEXTURE_CLS).setlocal(19)
    a.findpropstrict(MN_IMAGE).getlocal(19).constructprop(MN_IMAGE, 1).coerce(MN_IMAGE).setlocal(19)
    a.getlocal(19).pushdbl_val(0.0).setproperty(MN_X)
    a.getlocal(19).pushdbl_val(148.0).setproperty(MN_Y)
    a.getlocal(19).pushfalse().setproperty(MN_TOUCHABLE)
    a.findproperty(MN_LAYOUT).getproperty(MN_LAYOUT).getlocal(19).callpropvoid(MN_ADD_CHILD, 1)
    a.label("hrpg_skip")
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a.build())
    parse_instructions(rec["code"])
    rec["lc"] = max(rec["lc"], 20)
    rec["ms"] = max(rec["ms"], 12)

    # 25. PauseButtonView (#60892): kept at vanilla 1x scale and top-left position.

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

    # 33. MacBook Dynamic Island top header bar in widescreen (safeArea.width > 1200):
    #     - HeaderMenu.getHeaderPosition (#37344): center the header horizontally with
    #       islandW = max(1080, safeArea.width * 0.5). AttentionButton follows automatically
    #       because getAttentionButtonPosition (#37350) adds its offset to getHeaderPosition.
    #     - HeaderMenuView.run (#37365): compute effectiveW = max(1080, safeArea.width * 0.5),
    #       size stamina_bar / right_align_container / notch filler to effectiveW (keeping
    #       this.region at full safeArea.width), hide the flat full-width background image,
    #       and draw a crisp anti-aliased 9-slice white rounded-bottom pill with hairline
    #       border and soft drop shadow behind all header elements.
    MN_SHAPE = 49483
    MN_GRAPHICS = 5018
    MN_BEGIN_FILL = 49693
    MN_DRAW_RECT = 49694
    MN_DRAW_CIRCLE = 46925
    MN_END_FILL = 49695
    MN_BITMAP_DATA = 7811
    MN_DRAW = 6539
    MN_TEXTURE_CLS = 7810
    MN_FROM_BITMAP_DATA = 7812
    MN_SCALE9_GRID = 30299
    MN_RECTANGLE = 2988
    MN_TOUCHABLE = 4871

    def emit_safe_area_width(asm: Asm) -> None:
        asm.findproperty(MN_SAFE_AREA).getproperty(MN_SAFE_AREA).getproperty(MN_WIDTH).convert_d()

    # 33a. HeaderMenu.getHeaderPosition (#37344)
    rec = ctx.body_by_mid[37344]
    pat_hdr_pos = bytes.fromhex("d0 30 5e c5 d8 01 66 c5 d8 01 66 f6 25 75 d6")
    assert rec["code"][:len(pat_hdr_pos)] == pat_hdr_pos, "HeaderMenu.getHeaderPosition (#37344) signature mismatch"
    a = Asm(ctx)
    emit_safe_area_width(a)
    a.pushdbl_val(1200.0).iflt("hdr_pos_skip")
    emit_safe_area_width(a)
    a.pushdbl_val(0.5).multiply().convert_d().setlocal(4)
    a.getlocal(4).pushdbl_val(1080.0).ifge("hdr_pos_wok")
    a.pushdbl_val(1080.0).setlocal(4)
    a.label("hdr_pos_wok")
    a.getlocal(2)
    emit_safe_area_width(a)
    a.getlocal(4).subtract().convert_d()
    a.pushdbl_val(0.5).multiply().convert_d()
    a.add().convert_d().setlocal(2)
    a.label("hdr_pos_skip")
    rec["code"] = splice_and_relocate(rec["code"], len(pat_hdr_pos), 0, a.build())
    parse_instructions(rec["code"])
    rec["lc"] = max(rec["lc"], 5)
    rec["ms"] = max(rec["ms"], 6)

    # 33b. HeaderMenuView.run (#37365)
    rec = ctx.body_by_mid[37365]
    pat_sw = bytes.fromhex("5e c5 d8 01 66 c5 d8 01 66 92 01")
    sw_offs = []
    search_pos = 0
    while True:
        idx = rec["code"].find(pat_sw, search_pos)
        if idx == -1:
            break
        sw_offs.append(idx)
        search_pos = idx + 1
    assert sw_offs == [253, 1174, 1543, 1562, 1614], f"Unexpected safeArea.width offsets in #37365: {sw_offs}"
    pat_after_region = bytes.fromhex("4a ac 17 04 68 a1 f9 01")
    assert rec["code"][265:273] == pat_after_region, "HeaderMenuView.run region init signature mismatch"
    pat_after_right_x = bytes.fromhex("68 f6 25")
    assert rec["code"][1573:1576] == pat_after_right_x, "HeaderMenuView.run right.x signature mismatch"

    def emit_pill_layer(asm: Asm, tex_reg: int, grid_reg: int, tmp_reg: int,
                        x_val: float, w_extra: float, h_extra: float,
                        tint_rgb=None, alpha_val=None) -> None:
        asm.findpropstrict(MN_IMAGE).getlocal(tex_reg).constructprop(MN_IMAGE, 1).coerce(MN_IMAGE).setlocal(tmp_reg)
        asm.getlocal(tmp_reg).getlocal(grid_reg).setproperty(MN_SCALE9_GRID)
        if tint_rgb is not None:
            asm.getlocal(tmp_reg).pushint_val(tint_rgb).setproperty(MN_COLOR)
        if alpha_val is not None:
            asm.getlocal(tmp_reg).pushdbl_val(alpha_val).setproperty(MN_ALPHA)
        asm.getlocal(tmp_reg).getlocal(14)
        if w_extra:
            asm.pushdbl_val(w_extra).add().convert_d()
        asm.setproperty(MN_WIDTH)
        asm.getlocal(tmp_reg).getlocal(15)
        if h_extra:
            asm.pushdbl_val(h_extra).add().convert_d()
        asm.setproperty(MN_HEIGHT)
        asm.getlocal(tmp_reg).pushdbl_val(x_val).setproperty(MN_X)
        asm.getlocal(tmp_reg).pushdbl_val(0.0).setproperty(MN_Y)
        asm.getlocal(tmp_reg).pushfalse().setproperty(MN_TOUCHABLE)
        asm.findproperty(MN_HEADER_MENU).getproperty(MN_HEADER_MENU).getlocal(tmp_reg).pushbyte(0).callpropvoid(MN_ADD_CHILD_AT, 2)

    MN_OBJECT = 29
    MN_PROTOTYPE = 187
    MN_MNL = 14
    MN_KAKAO_CLS = 2365
    MN_KAKAO_INST = 2721
    MN_KAKAO_CTX = 2590
    MN_EXT_CTX = 2593
    MN_EXT_CALL = 2591

    # KakaoGameSdk.getContextInstance (#2340): publish the dark mode flag before the title screen
    rec_dm = ctx.body_by_mid[2340]
    assert rec_dm["code"][16:22] == bytes.fromhex("5e9e1460d215") and rec_dm["code"][52:56] == bytes.fromhex("4faf0102"), (
        "KakaoGameSdk.getContextInstance signature mismatch")
    a_dm = Asm(ctx)
    a_dm.getlex(MN_OBJECT).pushstr("__wfDark")
    a_dm.getlocal(0).getproperty(MN_KAKAO_CTX).pushstr("WF_GET_DARK_MODE").callproperty(MN_EXT_CALL, 1).emit(b"\x76")
    a_dm.setproperty(MN_MNL)
    # Object.__wfCtx: the extension context, so any class can call wfkakao.dll
    a_dm.getlex(MN_OBJECT).pushstr("__wfCtx").getlocal(0).getproperty(MN_KAKAO_CTX).setproperty(MN_MNL)
    MN_FILE, MN_STORAGE_DIR, MN_APP_DIR, MN_NATIVE_PATH = 6841, 6842, 7972, 8144
    a_dm.getlocal(0).getproperty(MN_KAKAO_CTX).pushstr("WF_SET_FOLDERS")
    a_dm.getlex(MN_FILE).getproperty(MN_STORAGE_DIR).getproperty(MN_NATIVE_PATH)
    a_dm.getlex(MN_FILE).getproperty(MN_APP_DIR).getproperty(MN_NATIVE_PATH)
    a_dm.callpropvoid(MN_EXT_CALL, 3)
    rec_dm["code"] = splice_and_relocate(rec_dm["code"], 56, 0, a_dm.build())
    rec_dm["ms"] = max(rec_dm["ms"], 5)

    # Loading speed. FileReader.fileExistsSync (#5360): File.exists takes 0.4-0.6 ms per file under
    # Wine, and loading a scene asks hundreds of times. Ask Windows directly through wfkakao.dll.
    MN_GET_TIMER = 5666
    rec_fe = ctx.body_by_mid[5360]
    std_exists = bytes.fromhex("5db935d14ab9350180b93563046204" "66af12766305")
    assert rec_fe["code"][140:161] == std_exists, "FileReader.fileExistsSync signature mismatch"
    a_fe = Asm(ctx)
    a_fe.getlex(MN_OBJECT).pushstr("__wfCtx").getproperty(MN_MNL).branch(0x12, "fe_std")
    a_fe.getlex(MN_OBJECT).pushstr("__wfCtx").getproperty(MN_MNL).pushstr("WF_FILE_EXISTS").getlocal(1)
    a_fe.callproperty(MN_EXT_CALL, 2).emit(b"\x73").setlocal(6)  # convert_i; -1 = path it cannot map
    a_fe.getlocal(6).pushbyte(0).iflt("fe_std")
    a_fe.getlocal(6).emit(b"\x76").setlocal(5).jump("fe_end")
    a_fe.label("fe_std").emit(std_exists).label("fe_end")
    rec_fe["code"] = splice_and_relocate(rec_fe["code"], 140, 21, a_fe.build())
    rec_fe["lc"] = max(rec_fe["lc"], 7)
    rec_fe["ms"] = max(rec_fe["ms"], 4)

    # GlobalLogic getters that build a new read-only object per call; reuse it for up to a second.
    # getConfig (#29099) is asked for every frame by the header. getGachaRepository (#29087) sorts the
    # whole gacha list, once per home screen banner.
    MN_LOGIC_ASSETS = 7729
    for mid, cls, key in ((29099, "961a", "__wfConfig"), (29087, "d33a", "__wfGacha")):
        rec_gc = ctx.body_by_mid[mid]
        make = bytes.fromhex(f"5d{cls}5eb13c66b13c4a{cls}01")  # new cls(logicAssets)
        assert rec_gc["code"] == b"\xd0\x30" + make + b"\x48", f"GlobalLogic getter #{mid} signature mismatch"
        a_gc = Asm(ctx)
        a_gc.findpropstrict(MN_GET_TIMER).callproperty(MN_GET_TIMER, 0).emit(b"\x73").setlocal(1)
        a_gc.getlex(MN_OBJECT).pushstr(key + "From").getproperty(MN_MNL)
        a_gc.findproperty(MN_LOGIC_ASSETS).getproperty(MN_LOGIC_ASSETS).branch(0x1A, "gc_new")  # ifstrictne
        a_gc.getlocal(1).getlex(MN_OBJECT).pushstr(key + "Time").getproperty(MN_MNL).subtract()
        a_gc.pushint_val(1000).ifge("gc_new")
        a_gc.getlex(MN_OBJECT).pushstr(key).getproperty(MN_MNL).returnvalue()
        a_gc.label("gc_new")
        a_gc.getlex(MN_OBJECT).pushstr(key).emit(make).setproperty(MN_MNL)
        a_gc.getlex(MN_OBJECT).pushstr(key + "From").findproperty(MN_LOGIC_ASSETS).getproperty(MN_LOGIC_ASSETS).setproperty(MN_MNL)
        a_gc.getlex(MN_OBJECT).pushstr(key + "Time").getlocal(1).setproperty(MN_MNL)
        a_gc.getlex(MN_OBJECT).pushstr(key).getproperty(MN_MNL)
        rec_gc["code"] = b"\xd0\x30" + a_gc.build() + b"\x48"
        rec_gc["lc"], rec_gc["ms"] = 2, 5

    # Feature banners, getBanners (#15136): the home screen rebuilds the whole list three times while
    # it opens. Reuse it for 10 s; its only caller, getViewableBanners, just reads it.
    rec_bn = ctx.body_by_mid[15136]
    assert rec_bn["code"][52:60] == bytes.fromhex("808a38d724007363") and rec_bn["code"][145:] == bytes.fromhex("4fe43201d148"), (
        "feature banner getBanners signature mismatch")
    a_bn = Asm(ctx)
    a_bn.getlex(MN_OBJECT).pushstr("__wfBanners").getlocal(1).setproperty(MN_MNL)
    a_bn.getlex(MN_OBJECT).pushstr("__wfBannersFrom").getlocal(3).setproperty(MN_MNL)
    a_bn.getlex(MN_OBJECT).pushstr("__wfBannersTime")
    a_bn.findpropstrict(MN_GET_TIMER).callproperty(MN_GET_TIMER, 0).setproperty(MN_MNL)
    rec_bn["code"] = splice_and_relocate(rec_bn["code"], 149, 0, a_bn.build())
    a_bn = Asm(ctx)
    a_bn.getlex(MN_OBJECT).pushstr("__wfBannersFrom").getproperty(MN_MNL).getlocal(3).branch(0x1A, "bn_new")
    a_bn.findpropstrict(MN_GET_TIMER).callproperty(MN_GET_TIMER, 0)
    a_bn.getlex(MN_OBJECT).pushstr("__wfBannersTime").getproperty(MN_MNL).subtract()
    a_bn.pushint_val(10000).ifge("bn_new")
    a_bn.getlex(MN_OBJECT).pushstr("__wfBanners").getproperty(MN_MNL).returnvalue()
    a_bn.label("bn_new")
    rec_bn["code"] = splice_and_relocate(rec_bn["code"], 56, 0, a_bn.build())

    # Party group labels are white shapes tinted with the group colour, 0x444444 by default. That is
    # also the ink tint dark mode turns light, so nudge it (|= 1, invisible) to keep the label dark.
    for mid in (63936, 74727, 75032, 75043):
        rec_pg = ctx.body_by_mid[mid]
        pat_pg = b"\x73\x68\x8b\x01"  # convert_i; initproperty color
        assert rec_pg["code"].count(pat_pg) == 1, f"party group label tint not found in #{mid}"
        rec_pg["code"] = splice_and_relocate(rec_pg["code"], rec_pg["code"].index(pat_pg) + 1, 0, b"\x24\x01\xa9\x73")
        rec_pg["ms"] += 1

    a_pill = Asm(ctx)
    emit_safe_area_width(a_pill)
    a_pill.pushdbl_val(1200.0).iflt("hdr_pill_skip")
    # Hide original full-width flat background image (local 1)
    a_pill.getlocal(1).pushfalse().setproperty(MN_VISIBLE)
    # Query dark mode flag (local 19 = isDark int 0/1) and store on Object class object (NOT Object.prototype!)
    a_pill.pushbyte(0).setlocal(19)
    a_pill.getlex(MN_KAKAO_CLS).getproperty(MN_KAKAO_INST).coerce(MN_KAKAO_CLS).setlocal(18)
    a_pill.getlocal(18).pushnull().ifeq("hdr_dm_chk_done")
    a_pill.getlocal(18).getproperty(MN_KAKAO_CTX).coerce(MN_EXT_CTX).setlocal(18)
    a_pill.getlocal(18).pushnull().ifeq("hdr_dm_chk_done")
    a_pill.getlocal(18).pushstr("WF_GET_DARK_MODE").callproperty(MN_EXT_CALL, 1).emit(b"\x76")  # convert_b
    a_pill.setlocal(18)
    a_pill.getlex(MN_OBJECT).pushstr("__wfDark").getlocal(18).setproperty(MN_MNL)
    a_pill.getlocal(18).branch(0x12, "hdr_dm_chk_done")  # iffalse
    a_pill.pushbyte(1).setlocal(19)
    a_pill.label("hdr_dm_chk_done")
    # pillH = max(96.0, local 2) where local 2 = bg.height - 12 (~119)
    a_pill.getlocal(2).convert_d().setlocal(15)
    a_pill.getlocal(15).pushdbl_val(96.0).ifge("hdr_pill_hok")
    a_pill.pushdbl_val(96.0).setlocal(15)
    a_pill.label("hdr_pill_hok")
    # Build anti-aliased 128x128 opaque white rounded-bottom pill (radius 32)
    a_pill.findpropstrict(MN_SHAPE).constructprop(MN_SHAPE, 0).coerce(MN_SHAPE).setlocal(16)
    a_pill.getlocal(16).getproperty(MN_GRAPHICS).setlocal(17)
    for rx, ry, rw, rh in ((0, 0, 128, 97), (31, 95, 66, 33)):
        a_pill.getlocal(17).pushint_val(0xFFFFFF).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
        a_pill.getlocal(17).pushint_val(rx).pushint_val(ry).pushint_val(rw).pushint_val(rh).callpropvoid(MN_DRAW_RECT, 4)
        a_pill.getlocal(17).callpropvoid(MN_END_FILL, 0)
    for cx, cy, cr in ((32, 96, 32), (96, 96, 32)):
        a_pill.getlocal(17).pushint_val(0xFFFFFF).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
        a_pill.getlocal(17).pushint_val(cx).pushint_val(cy).pushint_val(cr).callpropvoid(MN_DRAW_CIRCLE, 3)
        a_pill.getlocal(17).callpropvoid(MN_END_FILL, 0)
    # Rasterize to BitmapData (local 17) then upload as Starling Texture (local 16)
    a_pill.findpropstrict(MN_BITMAP_DATA).pushint_val(128).pushint_val(128).pushtrue().pushint_val(0).constructprop(MN_BITMAP_DATA, 4).coerce(MN_BITMAP_DATA).setlocal(17)
    a_pill.getlocal(17).getlocal(16).callpropvoid(MN_DRAW, 1)
    a_pill.getlex(MN_TEXTURE_CLS).getlocal(17).callproperty(MN_FROM_BITMAP_DATA, 1).coerce(MN_TEXTURE_CLS).setlocal(16)
    # scale9Grid = new Rectangle(32, 16, 64, 74) -> local 17
    a_pill.findpropstrict(MN_RECTANGLE).pushdbl_val(32.0).pushdbl_val(16.0).pushdbl_val(64.0).pushdbl_val(74.0).constructprop(MN_RECTANGLE, 4).coerce(MN_RECTANGLE).setlocal(17)
    # Layer order (each addChildAt(..., 0) pushes earlier layers forward):
    #   pill (frontmost), subtle border (middle), soft shadow (backmost)
    a_pill.getlocal(19).pushbyte(0).ifeq("hdr_pill_light")
    emit_pill_layer(a_pill, 16, 17, 18, 0.0, 0.0, 0.0, tint_rgb=0x181A1E, alpha_val=0.96)
    emit_pill_layer(a_pill, 16, 17, 18, -1.5, 3.0, 2.0, tint_rgb=0x32363E, alpha_val=0.85)
    emit_pill_layer(a_pill, 16, 17, 18, -5.0, 10.0, 6.0, tint_rgb=0x000000, alpha_val=0.38)
    a_pill.jump("hdr_pill_skip")
    a_pill.label("hdr_pill_light")
    emit_pill_layer(a_pill, 16, 17, 18, 0.0, 0.0, 0.0)
    emit_pill_layer(a_pill, 16, 17, 18, -1.5, 3.0, 2.0, tint_rgb=0x000000, alpha_val=0.08)
    emit_pill_layer(a_pill, 16, 17, 18, -5.0, 10.0, 6.0, tint_rgb=0x000000, alpha_val=0.14)
    a_pill.label("hdr_pill_skip")

    a_w = Asm(ctx)
    emit_safe_area_width(a_w)
    a_w.setlocal(14)
    a_w.getlocal(14).pushdbl_val(1200.0).iflt("hdr_w_done")
    a_w.getlocal(14).pushdbl_val(0.5).multiply().convert_d().setlocal(14)
    a_w.getlocal(14).pushdbl_val(1080.0).ifge("hdr_w_done")
    a_w.pushdbl_val(1080.0).setlocal(14)
    a_w.label("hdr_w_done")

    # Apply splices strictly from highest offset to lowest offset
    get_l14 = Asm(ctx).getlocal(14).build()
    code365 = rec["code"]
    code365 = splice_and_relocate(code365, 1614, len(pat_sw), get_l14)
    code365 = splice_and_relocate(code365, 1576, 0, a_pill.build())
    code365 = splice_and_relocate(code365, 1562, len(pat_sw), get_l14)
    code365 = splice_and_relocate(code365, 1543, len(pat_sw), get_l14)
    code365 = splice_and_relocate(code365, 1174, len(pat_sw), get_l14)
    code365 = splice_and_relocate(code365, 273, 0, a_w.build())
    rec["code"] = code365
    parse_instructions(rec["code"])
    rec["lc"] = max(rec["lc"], 20)
    rec["ms"] = max(rec["ms"], 12)

    # 33c. HudAttentionNotificationManagerView.run (#80316): align notification popup stack
    #      to the Dynamic Island left edge (right beneath the bell icon) and clip x < layer.x
    #      so slide-in/slide-out animations emerge cleanly from the island's left edge.
    MN_SPRITE = 6532
    MN_PARENT_LAYER = 28832
    MN_MASK = 28816
    MN_IN_BATTLE = 61369

    rec = ctx.body_by_mid[80316]
    pat_notif_x = (
        b"\x5e" + enc_u30(MN_LAYER) + b"\x66" + enc_u30(MN_LAYER) +
        b"\xd2\x66" + enc_u30(MN_X) + b"\x68" + enc_u30(MN_X)
    )
    off_notif = find_pattern(rec["code"], pat_notif_x, "HudAttentionNotificationManagerView.run layer.x")
    a_notif = Asm(ctx)
    a_notif.getlocal(2).getproperty(MN_WIDTH).convert_d().pushdbl_val(1200.0).iflt("notif_x_skip")
    # In battle there is no Dynamic Island header: keep notifications anchored at the far-left.
    a_notif.findproperty(MN_PEEK).getproperty(MN_PEEK).getproperty(MN_IN_BATTLE).emit(b"\x76").branch(0x11, "notif_x_skip")
    a_notif.getlocal(2).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply().convert_d().setlocal(14)
    a_notif.getlocal(14).pushdbl_val(1080.0).ifge("notif_x_wok")
    a_notif.pushdbl_val(1080.0).setlocal(14)
    a_notif.label("notif_x_wok")
    a_notif.findproperty(MN_LAYER).getproperty(MN_LAYER)
    a_notif.getlocal(2).getproperty(MN_X).convert_d()
    a_notif.getlocal(2).getproperty(MN_WIDTH).convert_d().getlocal(14).subtract().convert_d()
    a_notif.pushdbl_val(0.5).multiply().convert_d()
    a_notif.add().convert_d()
    a_notif.setproperty(MN_X)
    # Clean full-height rectangular clipQuad at x = layer.x - 2 so slide-in/out clips
    # neatly at the Dynamic Island's left edge without ever vertically cropping any card.
    a_notif.findpropstrict(MN_QUAD)
    a_notif.getlocal(2).getproperty(MN_WIDTH).convert_d()
    a_notif.findproperty(MN_LAYER).getproperty(MN_LAYER).getproperty(MN_X).convert_d()
    a_notif.getlocal(2).getproperty(MN_X).convert_d().subtract().subtract().pushdbl_val(2.0).add().convert_d()
    a_notif.getlocal(2).getproperty(MN_HEIGHT).convert_d()
    a_notif.pushint_val(0xFFFFFF)
    a_notif.constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(15)
    a_notif.getlocal(15).findproperty(MN_LAYER).getproperty(MN_LAYER).getproperty(MN_X).convert_d().pushdbl_val(2.0).subtract().convert_d().setproperty(MN_X)
    a_notif.getlocal(15).getlocal(2).getproperty(MN_Y).setproperty(MN_Y)
    # Keep clipQuad.visible = true! Starling's set_mask hides it via _hasVisibleArea = false,
    # whereas visible = false makes hitTestMask() return false and blocks ALL notification clicks.
    a_notif.findproperty(MN_PARENT_LAYER).getproperty(MN_PARENT_LAYER).getlocal(15).callpropvoid(MN_ADD_CHILD, 1)
    a_notif.findproperty(MN_LAYER).getproperty(MN_LAYER).getlocal(15).setproperty(MN_MASK)
    a_notif.label("notif_x_skip")
    rec["code"] = splice_and_relocate(rec["code"], off_notif + len(pat_notif_x), 0, a_notif.build())
    parse_instructions(rec["code"])
    rec["lc"] = max(rec["lc"], 16)
    rec["ms"] = max(rec["ms"], 11)

    # 33d. HudAttentionNotificationView.run (#80326): per-card rounded-left mask on this.layer
    #      (unparented local-space mask, r=11, y=10.4..111.8) + crisp 3.6px white rounded-left
    #      border frame aligned to the exact native card borders (y=12.2..110.0 center).
    MN_MANAGER = 41699
    MN_GET_MAX_RECT = 61364
    MN_OPEN_QUAD = 61394
    rec = ctx.body_by_mid[80326]
    assert rec["ec"] == 0 and rec["code"][-1:] == b"\x47", "HudAttentionNotificationView.run (#80326) signature mismatch"
    a_nv = Asm(ctx)
    a_nv.findproperty(MN_MANAGER).getproperty(MN_MANAGER).getproperty(MN_PEEK).callproperty(MN_GET_MAX_RECT, 0).getproperty(MN_WIDTH).convert_d().pushdbl_val(1200.0).iflt("nv_skip")
    # In battle notifications sit flush at the far-left screen edge: skip rounded-left mask & border.
    a_nv.findproperty(MN_MANAGER).getproperty(MN_MANAGER).getproperty(MN_PEEK).getproperty(MN_IN_BATTLE).emit(b"\x76").branch(0x11, "nv_skip")
    # 1) Unparented local-space rounded-left mask sprite on this.layer (r=11, y=10.4..111.8)
    a_nv.findpropstrict(MN_SPRITE).constructprop(MN_SPRITE, 0).coerce(MN_SPRITE).setlocal(7)
    a_nv.findpropstrict(MN_SHAPE).constructprop(MN_SHAPE, 0).coerce(MN_SHAPE).setlocal(8)
    a_nv.getlocal(8).getproperty(MN_GRAPHICS).setlocal(9)
    for _ox, _oy, _ow, _oh in ((11.0, 10.4, 21.0, 101.4), (0.0, 21.4, 11.0, 79.4)):
        a_nv.getlocal(9).pushint_val(0xFFFFFF).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
        a_nv.getlocal(9).pushdbl_val(_ox).pushdbl_val(_oy).pushdbl_val(_ow).pushdbl_val(_oh).callpropvoid(MN_DRAW_RECT, 4)
        a_nv.getlocal(9).callpropvoid(MN_END_FILL, 0)
    for _cy in (21.4, 100.8):
        a_nv.getlocal(9).pushint_val(0xFFFFFF).pushdbl_val(1.0).callpropvoid(MN_BEGIN_FILL, 2)
        a_nv.getlocal(9).pushdbl_val(11.0).pushdbl_val(_cy).pushdbl_val(11.0).callpropvoid(MN_DRAW_CIRCLE, 3)
        a_nv.getlocal(9).callpropvoid(MN_END_FILL, 0)
    a_nv.findpropstrict(MN_BITMAP_DATA).pushint_val(32).pushint_val(130).pushtrue().pushint_val(0).constructprop(MN_BITMAP_DATA, 4).coerce(MN_BITMAP_DATA).setlocal(10)
    a_nv.getlocal(10).getlocal(8).callpropvoid(MN_DRAW, 1)
    a_nv.getlex(MN_TEXTURE_CLS).getlocal(10).callproperty(MN_FROM_BITMAP_DATA, 1).coerce(MN_TEXTURE_CLS).setlocal(8)
    a_nv.findpropstrict(MN_IMAGE).getlocal(8).constructprop(MN_IMAGE, 1).coerce(MN_IMAGE).setlocal(8)
    a_nv.getlocal(7).getlocal(8).callpropvoid(MN_ADD_CHILD, 1)
    # Right unclipped Quad covering badges, expanded body, Trash, and Join buttons
    a_nv.findpropstrict(MN_QUAD).pushdbl_val(740.0).pushdbl_val(220.0).pushint_val(0xFFFFFF).constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(8)
    a_nv.getlocal(8).pushdbl_val(32.0).setproperty(MN_X)
    a_nv.getlocal(8).pushdbl_val(-40.0).setproperty(MN_Y)
    a_nv.getlocal(7).getlocal(8).callpropvoid(MN_ADD_CHILD, 1)
    a_nv.findproperty(MN_LAYER).getproperty(MN_LAYER).getlocal(7).setproperty(MN_MASK)
    # 2) Crisp 3.6px white rounded-left border frame aligned to y=12.2..110.0 center
    a_nv.findpropstrict(MN_SHAPE).constructprop(MN_SHAPE, 0).coerce(MN_SHAPE).setlocal(7)
    a_nv.getlocal(7).getproperty(MN_GRAPHICS).setlocal(8)
    a_nv.getlocal(8).pushdbl_val(3.6).pushint_val(0xFFFFFF).pushdbl_val(1.0).callpropvoid(MN_LINE_STYLE, 3)
    a_nv.getlocal(8).pushdbl_val(24.0).pushdbl_val(12.2).callpropvoid(MN_MOVE_TO, 2)
    a_nv.getlocal(8).pushdbl_val(11.0).pushdbl_val(12.2).callpropvoid(MN_LINE_TO, 2)
    for k in range(1, 9):
        ang = -1.5707963267948966 - (1.5707963267948966 * k / 8.0)
        a_nv.getlocal(8).pushdbl_val(11.0 + 9.2 * _math.cos(ang)).pushdbl_val(21.4 + 9.2 * _math.sin(ang)).callpropvoid(MN_LINE_TO, 2)
    a_nv.getlocal(8).pushdbl_val(1.8).pushdbl_val(100.8).callpropvoid(MN_LINE_TO, 2)
    for k in range(1, 9):
        ang = 3.141592653589793 - (1.5707963267948966 * k / 8.0)
        a_nv.getlocal(8).pushdbl_val(11.0 + 9.2 * _math.cos(ang)).pushdbl_val(100.8 + 9.2 * _math.sin(ang)).callpropvoid(MN_LINE_TO, 2)
    a_nv.getlocal(8).pushdbl_val(24.0).pushdbl_val(110.0).callpropvoid(MN_LINE_TO, 2)
    a_nv.findpropstrict(MN_BITMAP_DATA).pushint_val(26).pushint_val(130).pushtrue().pushint_val(0).constructprop(MN_BITMAP_DATA, 4).coerce(MN_BITMAP_DATA).setlocal(9)
    a_nv.getlocal(9).getlocal(7).callpropvoid(MN_DRAW, 1)
    a_nv.getlex(MN_TEXTURE_CLS).getlocal(9).callproperty(MN_FROM_BITMAP_DATA, 1).coerce(MN_TEXTURE_CLS).setlocal(7)
    a_nv.findpropstrict(MN_IMAGE).getlocal(7).constructprop(MN_IMAGE, 1).coerce(MN_IMAGE).setlocal(7)
    a_nv.getlocal(7).pushdbl_val(0.0).setproperty(MN_X)
    a_nv.getlocal(7).pushdbl_val(0.0).setproperty(MN_Y)
    a_nv.getlocal(7).pushfalse().setproperty(MN_TOUCHABLE)
    a_nv.getlocal(7).pushfalse().setproperty(MN_VISIBLE)
    a_nv.findproperty(MN_LAYER).getproperty(MN_LAYER).getlocal(7).callpropvoid(MN_ADD_CHILD, 1)
    a_nv.label("nv_skip")
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a_nv.build())
    parse_instructions(rec["code"])
    rec["lc"] = max(rec["lc"], 11)
    rec["ms"] = max(rec["ms"], 11)

    # 33e. HudAttentionNotificationView.draw (#80331): sync left-border Image visibility
    #      with openQuad.visible so brackets never linger when the bell is closed or empty.
    rec = ctx.body_by_mid[80331]
    assert rec["ec"] == 0 and rec["code"][-1:] == b"\x47", "HudAttentionNotificationView.draw (#80331) signature mismatch"
    a_nvd = Asm(ctx)
    a_nvd.findproperty(MN_OPEN_QUAD).getproperty(MN_OPEN_QUAD).pushnull().ifeq("nvd_done")
    a_nvd.findproperty(MN_LAYER).getproperty(MN_LAYER).getproperty(MN_NUM_CHILDREN).emit(b"\x73").setlocal(5)
    a_nvd.pushbyte(0).emit(b"\x73").setlocal(6)
    a_nvd.label("nvd_loop")
    a_nvd.emit(b"\x09")
    a_nvd.getlocal(6).getlocal(5).ifge("nvd_done")
    a_nvd.findproperty(MN_LAYER).getproperty(MN_LAYER).getlocal(6).callproperty(MN_GET_CHILD_AT, 1).setlocal(7)
    a_nvd.getlocal(7).getlex(MN_IMAGE).emit(b"\xb3")  # istypelate
    a_nvd.branch(0x12, "nvd_next")  # iffalse
    a_nvd.getlocal(7).findproperty(MN_OPEN_QUAD).getproperty(MN_OPEN_QUAD).getproperty(MN_VISIBLE).setproperty(MN_VISIBLE)
    a_nvd.label("nvd_next")
    a_nvd.getlocal(6).pushbyte(1).add().emit(b"\x73").setlocal(6)
    a_nvd.jump("nvd_loop")
    a_nvd.label("nvd_done")
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a_nvd.build())
    parse_instructions(rec["code"])
    rec["lc"] = max(rec["lc"], 8)
    rec["ms"] = max(rec["ms"], 6)

    # 34. HomeSwitcherView.run (#72361): extend the -15 deg diagonal character banner
    #     (backgroundDecoration, maskQuad, and separatorBorder) symmetrically along
    #     each element's own local X axis so neither end cuts off mid-screen next to
    #     the widescreen Dynamic Island.
    #     Note: separatorBorder may nest unrotated wrappers around the -15 deg bar
    #     (or bake -15 deg into a bitmap), so walk down to rotated nodes first;
    #     only scale nodes with |m.b| > 0.01 (never flatten an unrotated container!).
    #     If no rotated node exists, add a full-width -15 deg white Quad fallback.
    MN_TRANS_MATRIX = 4877
    MN_TRANSFORM_PT = 50942
    MN_POINT = 2984
    MN_MAT_B = 281
    MN_MASK_QUAD = 29900
    MN_SEP_BORDER = 57202
    MN_BG_DECO = 57203
    MN_DISP_CONTAINER = 4873
    MN_ARRAY = 6
    MN_PUSH = 61
    MN_LENGTH = 32
    MN_IDX = 14
    MN_PIVOT_X = 4856
    MN_PIVOT_Y = 4857
    MN_ROTATION = 6533

    def emit_extend_along_local_x(asm: Asm, obj_reg: int, scale_factor: float, pfx: str) -> None:
        # Locals: 3=bounds(Rect), 4=center(Point), 5=p0(Point), 6=p1(Point)
        asm.getlocal(obj_reg).pushnull().ifeq(pfx + "_done")
        asm.getlocal(obj_reg).getlocal(obj_reg).callproperty(MN_GET_BOUNDS, 1).coerce(MN_RECTANGLE).setlocal(3)
        asm.getlocal(3).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.0).iflt(pfx + "_done")
        asm.getlocal(3).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.0).ifeq(pfx + "_done")
        asm.findpropstrict(MN_POINT)
        asm.getlocal(3).getproperty(MN_X).convert_d()
        asm.getlocal(3).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply().add().convert_d()
        asm.getlocal(3).getproperty(MN_Y).convert_d()
        asm.getlocal(3).getproperty(MN_HEIGHT).convert_d().pushdbl_val(0.5).multiply().add().convert_d()
        asm.constructprop(MN_POINT, 2).coerce(MN_POINT).setlocal(4)
        asm.getlocal(obj_reg).getproperty(MN_TRANS_MATRIX).getlocal(4).callproperty(MN_TRANSFORM_PT, 1).coerce(MN_POINT).setlocal(5)
        asm.getlocal(obj_reg).getlocal(obj_reg).getproperty(MN_SCALEX).convert_d().pushdbl_val(scale_factor).multiply().convert_d().setproperty(MN_SCALEX)
        asm.getlocal(obj_reg).getproperty(MN_TRANS_MATRIX).getlocal(4).callproperty(MN_TRANSFORM_PT, 1).coerce(MN_POINT).setlocal(6)
        asm.getlocal(obj_reg).getlocal(obj_reg).getproperty(MN_X).convert_d()
        asm.getlocal(5).getproperty(MN_X).convert_d().getlocal(6).getproperty(MN_X).convert_d().subtract().add().convert_d()
        asm.setproperty(MN_X)
        asm.getlocal(obj_reg).getlocal(obj_reg).getproperty(MN_Y).convert_d()
        asm.getlocal(5).getproperty(MN_Y).convert_d().getlocal(6).getproperty(MN_Y).convert_d().subtract().add().convert_d()
        asm.setproperty(MN_Y)
        asm.label(pfx + "_done")

    rec = ctx.body_by_mid[72361]
    assert rec["ec"] == 0 and rec["code"][-1:] == b"\x47", "HomeSwitcherView.run (#72361) signature mismatch"
    a_hs = Asm(ctx)
    emit_safe_area_width(a_hs)
    a_hs.pushdbl_val(1200.0).iflt("hs_ext_skip")
    # Extend backgroundDecoration and maskQuad
    a_hs.findproperty(MN_BG_DECO).getproperty(MN_BG_DECO).setlocal(2)
    emit_extend_along_local_x(a_hs, 2, 4.0, "hs_deco")
    a_hs.findproperty(MN_MASK_QUAD).getproperty(MN_MASK_QUAD).setlocal(2)
    emit_extend_along_local_x(a_hs, 2, 4.0, "hs_mask")
    # Walk separatorBorder to find rotated (-15 deg) descendant(s) without flattening wrappers
    a_hs.findproperty(MN_SEP_BORDER).getproperty(MN_SEP_BORDER).setlocal(13)
    a_hs.getlocal(13).pushnull().ifeq("hs_ext_skip")
    a_hs.emit(b"\x56\x00").coerce(MN_ARRAY).setlocal(8)  # stack = []
    a_hs.getlocal(8).getlocal(13).callpropvoid(MN_PUSH, 1)
    a_hs.pushbyte(0).emit(b"\x73").setlocal(7)   # idx = 0
    a_hs.pushbyte(0).emit(b"\x73").setlocal(10)  # foundRotated = 0
    a_hs.label("hs_wl_loop")
    a_hs.emit(b"\x09")  # AVM2 label opcode for backward branch
    a_hs.getlocal(7).getlocal(8).getproperty(MN_LENGTH).emit(b"\x73").ifge("hs_wl_done")
    a_hs.getlocal(8).getlocal(7).getproperty(MN_IDX).setlocal(9)
    a_hs.getlocal(7).pushbyte(1).add().emit(b"\x73").setlocal(7)
    a_hs.getlocal(9).pushnull().ifeq("hs_wl_loop")
    a_hs.getlocal(9).getproperty(MN_TRANS_MATRIX).getproperty(MN_MAT_B).convert_d().pushdbl_val(0.01).ifgt("hs_wl_ext")
    a_hs.getlocal(9).getproperty(MN_TRANS_MATRIX).getproperty(MN_MAT_B).convert_d().pushdbl_val(-0.01).iflt("hs_wl_ext")
    # Unrotated node: if DisplayObjectContainer, enqueue all children
    a_hs.getlocal(9).getlex(MN_DISP_CONTAINER).emit(b"\xb3")  # istypelate
    a_hs.branch(0x12, "hs_wl_loop")  # iffalse
    a_hs.getlocal(9).getproperty(MN_NUM_CHILDREN).emit(b"\x73").setlocal(12)
    a_hs.pushbyte(0).emit(b"\x73").setlocal(11)
    a_hs.label("hs_ch_loop")
    a_hs.emit(b"\x09")  # AVM2 label opcode for backward branch
    a_hs.getlocal(11).getlocal(12).ifge("hs_wl_loop")
    a_hs.getlocal(8).getlocal(9).getlocal(11).callproperty(MN_GET_CHILD_AT, 1).callpropvoid(MN_PUSH, 1)
    a_hs.getlocal(11).pushbyte(1).add().emit(b"\x73").setlocal(11)
    a_hs.jump("hs_ch_loop")
    a_hs.label("hs_wl_ext")
    a_hs.pushbyte(1).emit(b"\x73").setlocal(10)  # foundRotated = 1
    a_hs.getlocal(9).setlocal(2)
    emit_extend_along_local_x(a_hs, 2, 4.0, "hs_sep_r")
    a_hs.jump("hs_wl_loop")
    a_hs.label("hs_wl_done")
    # Fallback: if the -15 deg white line is baked into a bitmap (no rotated node found),
    # add a crisp full-width -15 deg white Quad centered on separatorBorder.
    a_hs.getlocal(10).pushbyte(0).ifne("hs_ext_skip")
    a_hs.getlocal(13).getlocal(13).callproperty(MN_GET_BOUNDS, 1).coerce(MN_RECTANGLE).setlocal(3)
    a_hs.getlocal(3).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.0).ifeq("hs_ext_skip")
    a_hs.findpropstrict(MN_QUAD).pushdbl_val(5200.0).pushdbl_val(16.0).pushint_val(0xFFFFFF)
    a_hs.constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(2)
    a_hs.getlocal(2).pushdbl_val(2600.0).setproperty(MN_PIVOT_X)
    a_hs.getlocal(2).pushdbl_val(8.0).setproperty(MN_PIVOT_Y)
    a_hs.getlocal(2).getlocal(3).getproperty(MN_X).convert_d().getlocal(3).getproperty(MN_WIDTH).convert_d().pushdbl_val(0.5).multiply().add().convert_d().setproperty(MN_X)
    a_hs.getlocal(2).getlocal(3).getproperty(MN_Y).convert_d().getlocal(3).getproperty(MN_HEIGHT).convert_d().pushdbl_val(0.5).multiply().add().convert_d().setproperty(MN_Y)
    a_hs.getlocal(2).pushdbl_val(-0.2617993877991494).setproperty(MN_ROTATION)
    a_hs.getlocal(13).getlocal(2).pushbyte(0).callpropvoid(MN_ADD_CHILD_AT, 2)
    a_hs.label("hs_ext_skip")
    rec["code"] = splice_and_relocate(rec["code"], len(rec["code"]) - 1, 0, a_hs.build())
    parse_instructions(rec["code"])
    rec["lc"] = max(rec["lc"], 14)
    rec["ms"] = max(rec["ms"], 12)

    # Flipperpedia "Notes" card (#65881): a white sprite created in code, so tint it when dark.
    rec_nt = ctx.body_by_mid[65881]
    pat_nt = bytes.fromhex("80 e3 27 80 e3 27 d5")  # card = Image(getImage(".../colorffffff_round32"))
    pos_nt = find_pattern(rec_nt["code"], pat_nt, "#65881 notes card") + len(pat_nt)
    a_nt = Asm(ctx)
    a_nt.getlocal(1).pushthemed(0xFFFFFF, DARK_CARD).setproperty(139)  # color
    rec_nt["code"] = splice_and_relocate(rec_nt["code"], pos_nt, 0, a_nt.build())
    parse_instructions(rec_nt["code"])

    if any_beads:
        # Reflipped any-beads-* patches for Megaflipped: spend free beads (free first)
        # on paid-only draws, bundles, and special exchange / Start Dash ticket dialogs.
        # 1) any-beads-portal: getPaymentType (#18956): return 2 (paid only) -> return 1 (free first)
        rec_pt = ctx.body_by_mid[18956]
        pat_pt = bytes.fromhex("24 02 48")
        pos_pt = find_pattern(rec_pt["code"], pat_pt, "#18956 getPaymentType return 2")
        c_pt = bytearray(rec_pt["code"])
        c_pt[pos_pt + 1] = 0x01
        rec_pt["code"] = bytes(c_pt)
        parse_instructions(rec_pt["code"])

        # 2) any-beads-portal-dialog (#33059): VirtualMoney(free, 0, paid, paidCost, true)
        #    -> VirtualMoney(free, getCostOfFreeVirtualMoney(player, kind), paid, paidCost, false)
        rec_pd = ctx.body_by_mid[33059]
        pat_pd = bytes.fromhex("d2 46 c5 8b 01 00 73 24 00 d2 46 c4 8b 01 00 73 62 08 26 46 c7 e5 01 05")
        pos_pd = find_pattern(rec_pd["code"], pat_pd, "#33059 VirtualMoney(..., true)")
        c_pd = bytearray(rec_pd["code"])
        c_pd[pos_pd + 18] = 0x27  # pushtrue -> pushfalse
        repl_fc = bytes.fromhex("d1 d2 d3 46 c3 8b 01 02 73")
        rec_pd["code"] = splice_and_relocate(bytes(c_pd), pos_pd + 7, 2, repl_fc)
        parse_instructions(rec_pd["code"])
        rec_pd["ms"] = max(rec_pd["ms"] + 3, 11)

        # 3a) any-beads-bundles: getNumberByTradeCostKind (#21032): get_paidVirtualMoney -> get_virtualMoney
        rec_tck = ctx.body_by_mid[21032]
        pat_tck = bytes.fromhex("5e c4 8b 01 46 c4 8b 01 00")
        pos_tck = find_pattern(rec_tck["code"], pat_tck, "#21032 getNumberByTradeCostKind paid")
        c_tck = bytearray(rec_tck["code"])
        c_tck[pos_tck:pos_tck + len(pat_tck)] = bytes.fromhex("5e 9b 98 01 46 9b 98 01 00")
        rec_tck["code"] = bytes(c_tck)
        parse_instructions(rec_tck["code"])

        # 3b) any-beads-bundles: createMenuListData (#77747): BuySpecialPack row owned count
        rec_ml = ctx.body_by_mid[77747]
        pat_bsp = bytes.fromhex("66 bc d5 03")
        pos_bsp = find_pattern(rec_ml["code"], pat_bsp, "#77747 BuySpecialPack")
        pat_paid_call = bytes.fromhex("46 c4 8b 01 00")
        pos_paid_call = rec_ml["code"].find(pat_paid_call, pos_bsp)
        assert pos_paid_call != -1, "#77747 BuySpecialPack get_paidVirtualMoney not found"
        c_ml = bytearray(rec_ml["code"])
        c_ml[pos_paid_call:pos_paid_call + len(pat_paid_call)] = bytes.fromhex("46 9b 98 01 00")
        rec_ml["code"] = bytes(c_ml)
        parse_instructions(rec_ml["code"])

        # 3c) any-beads-bundles: bundle product <init> (#25446): isPaidOnly = true -> false
        rec_bp = ctx.body_by_mid[25446]
        pat_bp = bytes.fromhex("5e b6 86 01 26 68 b6 86 01")
        pos_bp = find_pattern(rec_bp["code"], pat_bp, "#25446 isPaidOnly = true")
        c_bp = bytearray(rec_bp["code"])
        c_bp[pos_bp + 4] = 0x27  # pushtrue -> pushfalse
        rec_bp["code"] = bytes(c_bp)
        parse_instructions(rec_bp["code"])

        # 4) any-beads-ticket (#62115): get_paidVirtualMoney -> get_virtualMoney
        rec_tk = ctx.body_by_mid[62115]
        pos_tk = find_pattern(rec_tk["code"], pat_paid_call, "#62115 get_paidVirtualMoney")
        c_tk = bytearray(rec_tk["code"])
        c_tk[pos_tk:pos_tk + len(pat_paid_call)] = bytes.fromhex("46 9b 98 01 00")
        rec_tk["code"] = bytes(c_tk)
        parse_instructions(rec_tk["code"])

        # 5) any-beads-ticket-dialog (#62108): title "paid" -> "possession", isPaidOnly = true -> false
        rec_td = ctx.body_by_mid[62108]
        pat_td_str = bytes.fromhex("2c ce f4 03")
        pos_td_str = find_pattern(rec_td["code"], pat_td_str, "#62108 pushstring paid")
        pat_td_flag = bytes.fromhex("26 62 05 66 d3 8d 03 46 c6 86 01 03")
        pos_td_flag = find_pattern(rec_td["code"], pat_td_flag, "#62108 isPaidOnly balance call")
        c_td = bytearray(rec_td["code"])
        c_td[pos_td_str:pos_td_str + 4] = bytes.fromhex("2c e8 aa 02")  # "possession"
        c_td[pos_td_flag] = 0x27  # pushtrue -> pushfalse
        rec_td["code"] = bytes(c_td)
        parse_instructions(rec_td["code"])

    # 37. Portal / Gacha feature banner polish:
    #     - GachaFeaturePageHolderView.draw (#70934): shift MovieContents animation
    #       (`local 5`) down by +382px in widescreen (safeArea.width > 1200) right after
    #       synchronize(), putting old animated portal banners right in the middle between
    #       the 3 portal tabs and the 5 character pedestals.
    #     - GachaFeaturePageHolderView.getSkillPreviewAssetDisplay (#70933): in widescreen
    #       (safeArea.width > 1200), add soft #F5F5F5 side fades and outer solid masks on
    #       both sides of the 1440px battle frame [0 .. 1440] in contentsLayer coordinates
    #       (NOT rect.x, which is shifted right by (safeArea.width - 1440) / 2).
    rec_gfd = ctx.body_by_mid[70934]
    pat_gfd_sync = bytes.fromhex("62 05 4f b4 28 00")
    pos_gfd_sync = find_pattern(rec_gfd["code"], pat_gfd_sync, "#70934 MovieContents synchronize()")
    a_gfd = Asm(ctx)
    a_gfd.findproperty(MN_SAFE_AREA).getproperty(MN_SAFE_AREA).getproperty(MN_WIDTH)
    a_gfd.convert_d().pushdbl_val(1200.0).iflt("gfd_skip")
    a_gfd.getlocal(5).pushdbl_val(382.0).initproperty(MN_Y)
    a_gfd.label("gfd_skip")
    rec_gfd["code"] = splice_and_relocate(rec_gfd["code"], pos_gfd_sync + len(pat_gfd_sync), 0, a_gfd.build())
    parse_instructions(rec_gfd["code"])
    rec_gfd["ms"] = max(rec_gfd["ms"], 6)

    rec_gsp = ctx.body_by_mid[70933]
    pat_gsp_act = bytes.fromhex("62 05 4f e6 83 03 00")
    pos_gsp_act = find_pattern(rec_gsp["code"], pat_gsp_act, "#70933 battleView.activateView()")
    a_gsp = Asm(ctx)
    fade_rgb = 0xF5F5F5
    fade_w = 180.0
    mask_pad = 2400.0
    # local 1 = contentsLayer, local 4 = rect (y/height used; horizontal frame is [0 .. 1440])
    # local 6 = q, local 7 = left_x, local 8 = right_x, local 9 = top_y, local 10 = full_h
    a_gsp.findproperty(MN_SAFE_AREA).getproperty(MN_SAFE_AREA).getproperty(MN_WIDTH)
    a_gsp.convert_d().pushdbl_val(1200.0).iflt("gsp_done")
    a_gsp.pushdbl_val(0.0).setlocal(7)
    a_gsp.pushdbl_val(1440.0).setlocal(8)
    a_gsp.getlocal(4).getproperty(MN_Y).convert_d().pushdbl_val(400.0).subtract().setlocal(9)
    a_gsp.getlocal(4).getproperty(MN_HEIGHT).convert_d().pushdbl_val(800.0).add().setlocal(10)

    def emit_gsp_quad(x_emit, w_val: float, a_left: float, a_right: float) -> None:
        a_gsp.findpropstrict(MN_QUAD).pushdbl_val(w_val).getlocal(10).pushint_val(fade_rgb)
        a_gsp.constructprop(MN_QUAD, 3).coerce(MN_QUAD).setlocal(6)
        a_gsp.getlocal(6); x_emit(a_gsp); a_gsp.initproperty(MN_X)
        a_gsp.getlocal(6).getlocal(9).initproperty(MN_Y)
        a_gsp.getlocal(6).pushfalse().initproperty(MN_TOUCHABLE)
        if a_left != 1.0 or a_right != 1.0:
            a_gsp.getlocal(6).pushbyte(0).pushdbl_val(a_left).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
            a_gsp.getlocal(6).pushbyte(1).pushdbl_val(a_right).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
            a_gsp.getlocal(6).pushbyte(2).pushdbl_val(a_left).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
            a_gsp.getlocal(6).pushbyte(3).pushdbl_val(a_right).callpropvoid(MN_SET_VERTEX_ALPHA, 2)
        a_gsp.getlocal(1).getlocal(6).callpropvoid(MN_ADD_CHILD, 1)

    # Left solid mask [left - mask_pad .. left + 2]
    emit_gsp_quad(lambda a: a.getlocal(7).pushdbl_val(mask_pad).subtract(), mask_pad + 2.0, 1.0, 1.0)
    # Left gradient fade [left .. left + fade_w] (1 -> 0)
    emit_gsp_quad(lambda a: a.getlocal(7), fade_w, 1.0, 0.0)
    # Right gradient fade [right - fade_w .. right] (0 -> 1)
    emit_gsp_quad(lambda a: a.getlocal(8).pushdbl_val(fade_w).subtract(), fade_w, 0.0, 1.0)
    # Right solid mask [right - 2 .. right + mask_pad]
    emit_gsp_quad(lambda a: a.getlocal(8).pushdbl_val(2.0).subtract(), mask_pad + 2.0, 1.0, 1.0)
    a_gsp.label("gsp_done")
    rec_gsp["code"] = splice_and_relocate(rec_gsp["code"], pos_gsp_act + len(pat_gsp_act), 0, a_gsp.build())
    parse_instructions(rec_gsp["code"])
    rec_gsp["lc"] = max(rec_gsp["lc"], 11)
    rec_gsp["ms"] = max(rec_gsp["ms"], 8)

    new_abc = ctx.rebuild()
    new_tag_body = abc_prefix + new_abc
    new_tag_hdr = struct.pack("<HI", (82 << 6) | 0x3F, len(new_tag_body))
    new_raw = bytearray(raw[:tag_start]) + new_tag_hdr + new_tag_body + raw[tag_end:]
    struct.pack_into("<I", new_raw, 4, len(new_raw))
    return bytes(new_raw)


def add_public_multinames(abc: bytes, names) -> tuple:
    """Append public QNames to an ABC constant pool; returns (new_abc, {name: multiname index})."""
    ctx = AbcContext(abc)
    r = Rdr(abc, ctx.strs_end)
    ns_count = r.u30()
    pub_ns = None
    for ni in range(1, ns_count):
        kind, nname = r.u8(), r.u30()
        if kind == 0x16 and ctx.strs[nname] == "" and pub_ns is None:
            pub_ns = ni
    for _ in range(max(0, r.u30() - 1)):
        for __ in range(r.u30()): r.u30()
    mns_start = r.p
    mn_count = r.u30()
    mns_body = r.p
    for _ in range(max(0, mn_count - 1)):
        k = r.u8()
        if k in (0x07, 0x0D, 0x09, 0x0E): r.u30(); r.u30()
        elif k in (0x0F, 0x10, 0x1B, 0x1C): r.u30()
        elif k == 0x1D:
            r.u30()
            for __ in range(r.u30()): r.u30()
    mns_end = r.p
    assert pub_ns is not None, "ABC has no public namespace"
    strs = ctx.strs[1:] + list(names)
    base_str = len(ctx.strs)
    strs_blob = enc_u30(len(strs) + 1) + b"".join(enc_u30(len(x.encode("utf-8"))) + x.encode("utf-8") for x in strs)
    tail = b"".join(b"\x07" + enc_u30(pub_ns) + enc_u30(base_str + i) for i in range(len(names)))
    out = (abc[:ctx.strs_start] + strs_blob + abc[ctx.strs_end:mns_start] +
           enc_u30(mn_count + len(names)) + abc[mns_body:mns_end] + tail + abc[mns_end:])
    return out, {n: mn_count + i for i, n in enumerate(names)}


# Dark mode palette (keep in sync with build_dark_mode_mod.py)
DARK_INK = 0xECEDF0
DARK_INK_SOFT = 0xB9BDC6
DARK_CARD = 0x202227
DARK_PAGE = 0x121316
DARK_STAGE = 0x0B0C0F


def patch_dark_mode_hooks(raw: bytearray) -> bytes:
    """Runtime dark mode hooks in the small per-class DoABC tags.

    Both read Object.__wfDark, published by KakaoGameSdk.getContextInstance (boot tag). The flag
    lives on the Object *class*; on Object.prototype it would leak into every for..in loop.
    - TextFormat color setters: dark neutral text -> light, and the white outline font
      behind item counts -> dark.
    - MeshStyle.set color: white icons/labels tinted with 0x444444 ink -> light; untextured
      near-white page backdrops and edge fades -> dark.
    """
    def text_patch(ctx, mn):
        MN_OBJ, dark = 21, mn["__wfDark"]
        for mid, reg, t1, t2 in ((10, 1, 2, 3), (3, 3, 6, 7), (29, 3, 6, 7)):
            rec = ctx.body_by_mid[mid]
            assert rec["code"][:2] == b"\xd0\x30", f"TextFormat #{mid} signature mismatch"
            a = Asm(ctx)
            a.getlex(MN_OBJ).getproperty(dark).branch(0x12, "skip")
            if mid == 10:
                # Outline fonts (".../item_thumbnail_font_border") are drawn behind the digits
                a.getlocal(1).pushint_val(0xFAFAFA).ifne("not_outline")
                a.getlocal(0).getproperty(mn["font"]).pushstr("scene/general/font/item_thumbnail_font_border").ifne("not_outline")
                a.pushint_val(DARK_CARD).emit(b"\x74").setlocal(1).jump("skip")
                a.label("not_outline")
            for shift, reg_out in ((16, t1), (8, t2)):
                a.getlocal(reg).pushbyte(shift).emit(b"\xA6").pushint_val(0xFF).emit(b"\xA8").setlocal(reg_out)
            def blue():
                a.getlocal(reg).pushint_val(0xFF).emit(b"\xA8")
            blue(); a.pushint_val(0x90).ifge("skip")
            a.getlocal(t1).pushint_val(0x90).ifge("skip")
            a.getlocal(t2).pushint_val(0x90).ifge("skip")
            blue(); a.getlocal(t2).subtract().pushbyte(36).ifge("skip")
            blue(); a.getlocal(t2).subtract().pushint_val(-36).branch(0x16, "skip")
            a.getlocal(t1).getlocal(t2).subtract().pushbyte(36).ifge("skip")
            a.getlocal(t1).getlocal(t2).subtract().pushint_val(-36).branch(0x16, "skip")
            a.getlocal(t2).pushbyte(0x58).ifge("mid")
            a.pushint_val(DARK_INK).emit(b"\x74").setlocal(reg).jump("skip")
            a.label("mid")
            a.pushint_val(DARK_INK_SOFT).emit(b"\x74").setlocal(reg)
            a.label("skip")
            rec["code"] = splice_and_relocate(rec["code"], 2, 0, a.build())
            rec["lc"] = max(rec["lc"], t2 + 1)
            rec["ms"] = max(rec["ms"], 8)

    def mesh_patch(ctx, mn):
        rec = ctx.body_by_mid[25]
        assert rec["code"][:9] == bytes.fromhex("d030 2400 d7 6013 6646"), "MeshStyle.set color signature mismatch"
        a = Asm(ctx)
        a.getlex(77).getproperty(mn["__wfDark"]).branch(0x12, "skip")
        a.getlocal(0).getproperty(11).pushnull().ifeq("solid")
        a.getlocal(1).pushint_val(0x444444).ifne("skip")
        a.pushint_val(DARK_INK).emit(b"\x74").setlocal(1).jump("skip")
        a.label("solid")  # untextured quads: page backdrops and edge fades
        for c in (0xFAFAFA, 0xF5F5F5, 0xEAEAEA, 0xE2E2E2):
            a.getlocal(1).pushint_val(c).ifeq("page")
        a.jump("skip")
        a.label("page")
        a.pushint_val(DARK_PAGE).emit(b"\x74").setlocal(1)
        a.label("skip")
        rec["code"] = splice_and_relocate(rec["code"], 2, 0, a.build())

    def stage_patch(ctx, mn):
        # The stage clears to white; it shows through dialog fades and blurred page edges.
        rec = ctx.body_by_mid[18]
        assert rec["code"] == bytes.fromhex("d030600948"), "Stage.get color signature mismatch"
        a = Asm(ctx)
        a.getlex(77).getproperty(mn["__wfDark"]).branch(0x12, "skip")
        a.pushint_val(DARK_STAGE).emit(b"\x74").returnvalue()
        a.label("skip")
        rec["code"] = splice_and_relocate(rec["code"], 2, 0, a.build())

    hooks = {
        "starling/display/Stage": (("__wfDark",), stage_patch),
        "starling/text/TextFormat": (("font", "__wfDark"), text_patch),
        "starling/styles/MeshStyle": (("__wfDark",), mesh_patch),
    }
    done = set()
    pos = 8 + (5 + (raw[8] >> 3) * 4 + 7) // 8 + 4
    while pos < len(raw):
        tag_start = pos
        th = struct.unpack_from("<H", raw, pos)[0]
        pos += 2
        tlen = th & 0x3F
        if tlen == 0x3F:
            tlen = struct.unpack_from("<I", raw, pos)[0]
            pos += 4
        if th >> 6 == 82:
            body = bytes(raw[pos:pos + tlen])
            nul = body.index(b"\x00", 4)
            name = body[4:nul].decode("utf-8", errors="replace")
            if name in hooks:
                names, fn = hooks[name]
                abc, mn = add_public_multinames(body[nul + 1:], names)
                ctx = AbcContext(abc)
                fn(ctx, mn)
                for rec in ctx.bodies:
                    parse_instructions(rec["code"])
                new_body = body[:nul + 1] + ctx.rebuild()
                new_tag = struct.pack("<HI", (82 << 6) | 0x3F, len(new_body)) + new_body
                raw[tag_start:pos + tlen] = new_tag
                pos = tag_start + len(new_tag)
                done.add(name)
                continue
        pos += tlen
    assert done == set(hooks), f"dark mode hook classes not found: {set(hooks) - done}"
    struct.pack_into("<I", raw, 4, len(raw))
    return bytes(raw)


def main() -> None:
    raw_args = sys.argv[1:]
    target_fps = 240
    any_beads = False
    pos_args = []
    i = 0
    while i < len(raw_args):
        if raw_args[i] == "--fps" and i + 1 < len(raw_args):
            target_fps = int(raw_args[i + 1])
            i += 2
        elif raw_args[i] == "--any-beads":
            any_beads = True
            i += 1
        else:
            pos_args.append(raw_args[i])
            i += 1
    if len(pos_args) != 2:
        sys.exit("usage: patch_swf_medium.py <src.swf> <dst.swf> [--fps <30..255>] [--any-beads]")
    if not (30 <= target_fps <= 255):
        sys.exit("ERROR: --fps must be between 30 and 255 (SWF 8.8 fixed-point limit)")
    src, dst = pos_args[0], pos_args[1]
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
    patched_raw = patch_widescreen_abc(raw, float(target_fps), any_beads=any_beads)
    patched_raw = patch_dark_mode_hooks(bytearray(patched_raw))
    out = patched_raw[:8] + zlib.compress(patched_raw[8:], level=6)
    assert struct.unpack_from("<I", out, 4)[0] == len(patched_raw)
    open(dst, "wb").write(out)
    extra = " + any-beads" if any_beads else ""
    print(f"Patched Medium + widescreen + BlurFilter + {target_fps} FPS unlock{extra}: {dst} ({len(out)} bytes, raw {len(patched_raw)} bytes)")


if __name__ == "__main__":
    main()
