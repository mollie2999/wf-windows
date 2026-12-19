#!/usr/bin/env python3
"""Patch World Flipper 0.0.81 SWF:
1. ScreenSizeSection.get_imageScale() always returns ImageScale.Medium (1.0x),
   matching Starpoint CDN's medium_upload assets regardless of window height.
2. ScreenSizeSection getNativeScreenSize() (#30497) no longer swaps width/height
   when width > height, so widescreen/borderless fullscreen centers cleanly at
   full height instead of cropping 1080x1920 at (0,0).
3. Story portrait offset (#78338 setCharacterPosition) and message balloon
   offsetX (#78456) are forced to 0.0 so characters and dialogue balloons stay
   centered inside the 9:16 play column instead of drifting off-screen in
   widescreen/fullscreen.
"""
import struct
import sys
import zlib

SIG_SCALE = bytes.fromhex(
    "d0 30 5e c7 d5 01 66 c7 d5 01 2f a2 01 0c 0b 00 00 "
    "60 f4 3e 66 b0 6a 48 10 07 00 00 60 f4 3e 66 af 6a 48"
)
OFF_SCALE = 24243365

SIG_NOSWAP = bytes.fromhex("d1 d2 af 12 09 00 00 d2 74 d7 d1 74 d6 d3 74 d5")
OFF_NOSWAP = 24243814

# screenSize.orientX / screenSize.scale in #78338 (27 bytes -> pushbyte 0; convert_d; nop...)
SIG_STORY_CHAR = bytes.fromhex(
    "5e c8 b8 01 66 c8 b8 01 66 84 d4 01 75 5e c8 b8 01 66 c8 b8 01 66 fd 25 75 a3 75"
)
OFF_STORY_CHAR = 30797372

# screenSize.orientX / screenSize.scale; initproperty offsetX in #78456 (26+3 bytes)
SIG_STORY_BALLOON = bytes.fromhex(
    "5e c8 b8 01 66 c8 b8 01 66 84 d4 01 75 5e c8 b8 01 66 c8 b8 01 66 fd 25 75 a3 68 fd 32"
)
OFF_STORY_BALLOON = 30805269

def main() -> None:
    if len(sys.argv) != 3:
        sys.exit("usage: patch_swf_medium.py <src.swf> <dst.swf>")
    src, dst = sys.argv[1], sys.argv[2]
    data = open(src, "rb").read()
    assert data[:3] == b"CWS", "Expected CWS-compressed SWF"
    raw = bytearray(data[:8] + zlib.decompress(data[8:]))

    assert bytes(raw[OFF_SCALE:OFF_SCALE + len(SIG_SCALE)]) == SIG_SCALE, "get_imageScale signature mismatch"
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

    out = bytes(raw[:8]) + zlib.compress(bytes(raw[8:]), level=6)
    assert struct.unpack_from("<I", out, 4)[0] == len(raw)
    open(dst, "wb").write(out)
    print(f"Patched Medium + widescreen no-swap + story centering: {dst} ({len(out)} bytes)")

if __name__ == "__main__":
    main()
