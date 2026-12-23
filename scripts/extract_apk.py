#!/usr/bin/env python3
"""Validate and extract required assets + icons from a World Flipper 0.0.81.81 APK."""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import zipfile
import zlib
from pathlib import Path

SWF_ENTRY = "assets/worldflipper_android_release.swf"
BUNDLE_ENTRY = "assets/bundle.zip"
BUNDLE_SHA1_ENTRY = "assets/bundle.zip.sha1"
ICON_CANDIDATES = [
    "res/mipmap-xxxhdpi-v4/icon.png",
    "res/mipmap-xxhdpi-v4/icon.png",
    "res/mipmap-xhdpi-v4/icon.png",
    "res/drawable-xxxhdpi-v4/icon.png",
]
ICON_SIZES = [16, 32, 48, 128, 256]

# Exact signature from patch_swf_medium.py for World Flipper Global 0.0.81.81
EXPECTED_SIG_SCALE = bytes.fromhex(
    "d0 30 5e c7 d5 01 66 c7 d5 01 2f a2 01 0c 0b 00 00 "
    "60 f4 3e 66 b0 6a 48 10 07 00 00 60 f4 3e 66 af 6a 48"
)
EXPECTED_OFF_SCALE = 24243365

REQUIRED_ANEs = [
    ("pinball.assetDownload", "default"),
    ("com.sesisoft.KakaoGameSdk", "default"),
    ("com.sesisoft.gxshield", "default"),
    ("pinball.checkapp", "default"),
    ("pinball.ane.getbuild", "default"),
    ("pinball.screen", "default"),
    ("pinball.vibration", "default"),
    ("com.sesisoft.PushService", "default"),
    ("com.sesisoft.SingularSdk", "default"),
    ("com.distriqt.GameServices", "default"),
    ("com.distriqt.InAppBilling", "Android-ARM64"),
    ("com.distriqt.Core", "default"),
    ("com.distriqt.Battery", "Android-ARM64"),
    ("com.distriqt.Application", "default"),
    ("com.digitalstrawberry.ane.share", "Android-ARM64"),
]


def pack_pngs_into_ico(png_by_size: dict[int, bytes], out_ico: Path) -> None:
    """Write a standard multi-size PNG-in-ICO file (Vista+ compatible, stdlib only)."""
    sizes = sorted(png_by_size.keys())
    header = struct.pack("<HHH", 0, 1, len(sizes))
    offset = 6 + 16 * len(sizes)
    entries = bytearray()
    payload = bytearray()
    for sz in sizes:
        data = png_by_size[sz]
        dim = 0 if sz >= 256 else sz
        entries += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        payload += data
        offset += len(data)
    out_ico.write_bytes(header + bytes(entries) + bytes(payload))


def generate_icons(src_png: Path, icons_dir: Path) -> None:
    icons_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src_png, icons_dir / "icon.png")

    # Try Pillow first
    try:
        from PIL import Image  # type: ignore

        with Image.open(src_png) as img:
            rgba = img.convert("RGBA")
            png_map: dict[int, bytes] = {}
            for sz in ICON_SIZES:
                out_png = icons_dir / f"icon_{sz}.png"
                resized = rgba.resize((sz, sz), Image.Resampling.LANCZOS)
                resized.save(out_png, format="PNG")
                png_map[sz] = out_png.read_bytes()
        pack_pngs_into_ico(png_map, icons_dir / "worldflipper.ico")
        print(f"[icons] Generated {len(ICON_SIZES)} PNGs + worldflipper.ico via Pillow.")
        return
    except ImportError:
        pass

    # Fallback: ImageMagick (magick / convert)
    magick_cmd = shutil.which("magick") or shutil.which("convert")
    if magick_cmd:
        png_map = {}
        for sz in ICON_SIZES:
            out_png = icons_dir / f"icon_{sz}.png"
            subprocess.run(
                [magick_cmd, str(src_png), "-resize", f"{sz}x{sz}", str(out_png)],
                check=True,
            )
            png_map[sz] = out_png.read_bytes()
        pack_pngs_into_ico(png_map, icons_dir / "worldflipper.ico")
        print(f"[icons] Generated {len(ICON_SIZES)} PNGs + worldflipper.ico via {Path(magick_cmd).name}.")
        return

    # Final fallback: copy original PNG + wrap it into a single-entry ICO
    raw_png = src_png.read_bytes()
    for sz in ICON_SIZES:
        (icons_dir / f"icon_{sz}.png").write_bytes(raw_png)
    pack_pngs_into_ico({256: raw_png}, icons_dir / "worldflipper.ico")
    print(
        "[icons] WARNING: neither Pillow nor ImageMagick found; copied unresized icon.png "
        "and packed single-entry worldflipper.ico.",
        file=sys.stderr,
    )


def validate_swf_version(swf_bytes: bytes) -> None:
    if swf_bytes[:3] != b"CWS":
        raise ValueError("Expected CWS-compressed SWF inside APK.")
    raw = bytearray(swf_bytes[:8] + zlib.decompress(swf_bytes[8:]))
    sig = bytes(raw[EXPECTED_OFF_SCALE:EXPECTED_OFF_SCALE + len(EXPECTED_SIG_SCALE)])
    if sig != EXPECTED_SIG_SCALE:
        raise ValueError(
            "SWF version mismatch: this APK does not appear to be World Flipper Global 0.0.81.81.\n"
            "Please supply the unmodified com.kakaogames.wdfp 0.0.81.81 APK."
        )


def validate_apk_path(apk_path: Path) -> None:
    if not apk_path.is_file():
        raise FileNotFoundError(f"APK file not found: {apk_path}")
    suffix = apk_path.suffix.lower()
    if suffix in {".xapk", ".apks", ".apkm"}:
        raise ValueError(
            f"Split archive ({suffix}) is not supported directly.\n"
            "Unzip it first and pass the base com.kakaogames.wdfp-0.0.81.81.apk file."
        )


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate and extract World Flipper APK assets.")
    parser.add_argument("--apk", required=True, type=Path, help="Path to com.kakaogames.wdfp-0.0.81.81.apk")
    parser.add_argument("--extract-dir", type=Path, help="Destination directory for extracted APK files")
    parser.add_argument("--icons-dir", type=Path, help="Destination directory for generated icons")
    parser.add_argument("--validate-only", action="store_true", help="Only validate APK contents without extracting")
    args = parser.parse_args()

    try:
        validate_apk_path(args.apk)
        with zipfile.ZipFile(args.apk, "r") as zf:
            names = set(zf.namelist())
            missing = []
            for req in (SWF_ENTRY, BUNDLE_ENTRY, BUNDLE_SHA1_ENTRY):
                if req not in names:
                    missing.append(req)
            ext_entries = []
            for ane_id, plat in REQUIRED_ANEs:
                entry = f"assets/META-INF/AIR/extensions/{ane_id}/META-INF/ANE/{plat}/library.swf"
                if entry not in names:
                    missing.append(entry)
                else:
                    ext_entries.append(entry)
            if missing:
                msg = "APK is missing required entries:\n  - " + "\n  - ".join(missing)
                raise ValueError(msg)

            icon_entry = next((e for e in ICON_CANDIDATES if e in names), None)
            if not icon_entry:
                print("[apk] WARNING: launcher icon.png not found in APK.", file=sys.stderr)

            print("[apk] Checking SWF signature (expecting 0.0.81.81)...")
            swf_bytes = zf.read(SWF_ENTRY)
            validate_swf_version(swf_bytes)
            print("[apk] APK validation OK (all 15 ANEs, bundle.zip, and 0.0.81.81 SWF verified).")

            if args.validate_only:
                return 0

            if not args.extract_dir:
                raise ValueError("--extract-dir is required unless --validate-only is specified.")

            extract_dir: Path = args.extract_dir
            extract_dir.mkdir(parents=True, exist_ok=True)

            print(f"[apk] Extracting SWF and {len(ext_entries)} ANE library.swf files to {extract_dir}...")
            for entry in [SWF_ENTRY, *ext_entries]:
                dest = extract_dir / entry
                dest.parent.mkdir(parents=True, exist_ok=True)
                with zf.open(entry) as src, open(dest, "wb") as dst:
                    shutil.copyfileobj(src, dst)

            if args.icons_dir and icon_entry:
                tmp_icon = extract_dir / "_icon_src.png"
                with zf.open(icon_entry) as src, open(tmp_icon, "wb") as dst:
                    shutil.copyfileobj(src, dst)
                generate_icons(tmp_icon, args.icons_dir)
                tmp_icon.unlink(missing_ok=True)
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
