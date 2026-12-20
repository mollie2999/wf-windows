#!/usr/bin/env python3
"""Download World Flipper EN Android CDN archives from the public Google Drive folder."""
import argparse
import html as html_lib
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

DEFAULT_DRIVE_URL = "https://drive.google.com/drive/folders/1PgGPYsh5q2cBZ2wZpCAZD6SWE0PTKARq"
PROFILES = {
    "android_medium": [
        "entities",
        "archive-common-full",
        "archive-common-diff",
        "archive-medium-full",
        "archive-medium-diff",
        "archive-android_medium-full",
        "archive-android_medium-diff",
    ],
    "all": None,  # download every subfolder inside en/
}
USER_AGENT = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) wf-windows-setup"


def extract_folder_id(url_or_id: str) -> str:
    s = url_or_id.strip()
    m = re.search(r"/folders/([A-Za-z0-9_-]{10,})", s)
    if m:
        return m.group(1)
    m = re.search(r"[?&]id=([A-Za-z0-9_-]{10,})", s)
    if m:
        return m.group(1)
    if re.fullmatch(r"[A-Za-z0-9_-]{10,}", s):
        return s
    raise ValueError(f"Could not extract Google Drive folder ID from: {url_or_id}")


def list_drive_folder(folder_id: str) -> list[tuple[str, str, bool]]:
    """Return [(file_or_folder_id, title, is_folder), ...] from embeddedfolderview."""
    url = f"https://drive.google.com/embeddedfolderview?id={folder_id}#list"
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=30) as resp:
        body = resp.read().decode("utf-8", "replace")

    entries: list[tuple[str, str, bool]] = []
    # Match each flip-entry block cleanly.
    for m in re.finditer(
        r'<div class="flip-entry"[^>]*id="entry-([A-Za-z0-9_-]+)"[^>]*>(.*?)<div class="flip-entry-title">([^<]+)</div>',
        body,
        re.S,
    ):
        eid, inner, raw_title = m.group(1), m.group(2), m.group(3)
        title = html_lib.unescape(raw_title.strip())
        is_folder = "/drive/folders/" in inner
        entries.append((eid, title, is_folder))
    return entries


def open_drive_download(file_id: str):
    """Open a Google Drive file download stream, handling interstitial confirm forms if returned."""
    url = f"https://drive.usercontent.google.com/download?id={file_id}&export=download&confirm=t"
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    resp = urllib.request.urlopen(req, timeout=60)
    ctype = (resp.headers.get("Content-Type") or "").lower()
    if "text/html" in ctype:
        page = resp.read().decode("utf-8", "replace")
        resp.close()
        action_m = re.search(r'<form[^>]+id="download-form"[^>]+action="([^"]+)"', page)
        if action_m:
            action = html_lib.unescape(action_m.group(1))
            params = dict(re.findall(r'<input[^>]+type="hidden"[^>]+name="([^"]+)"[^>]+value="([^"]*)"', page))
            full_url = f"{action}?{urllib.parse.urlencode(params)}"
            req2 = urllib.request.Request(full_url, headers={"User-Agent": USER_AGENT})
            return urllib.request.urlopen(req2, timeout=60)
        raise RuntimeError(
            f"Google Drive returned an HTML page instead of file {file_id} (quota or access limit)."
        )
    return resp


def download_file(file_id: str, dest: Path, retries: int = 3) -> int:
    dest.parent.mkdir(parents=True, exist_ok=True)
    part = dest.with_suffix(dest.suffix + ".part")

    for attempt in range(1, retries + 1):
        try:
            with open_drive_download(file_id) as resp:
                expected_str = resp.headers.get("Content-Length")
                expected = int(expected_str) if expected_str and expected_str.isdigit() else None
                if dest.is_file() and expected is not None and dest.stat().st_size == expected:
                    return expected
                if dest.is_file() and expected is None and dest.stat().st_size > 0:
                    return dest.stat().st_size

                written = 0
                with open(part, "wb") as out:
                    while True:
                        chunk = resp.read(256 * 1024)
                        if not chunk:
                            break
                        out.write(chunk)
                        written += len(chunk)
                part.replace(dest)
                return written
        except (urllib.error.URLError, TimeoutError, ConnectionError, RuntimeError) as exc:
            part.unlink(missing_ok=True)
            if attempt >= retries:
                raise
            wait = 2 * attempt
            print(f"  retry {attempt}/{retries} after error ({exc}); waiting {wait}s...", file=sys.stderr)
            time.sleep(wait)
    return 0


def format_bytes(n: int) -> str:
    if n >= 1024**3:
        return f"{n / 1024**3:.2f} GiB"
    if n >= 1024**2:
        return f"{n / 1024**2:.1f} MiB"
    if n >= 1024:
        return f"{n / 1024:.1f} KiB"
    return f"{n} B"


def main() -> int:
    parser = argparse.ArgumentParser(description="Download World Flipper EN Android CDN from Google Drive.")
    parser.add_argument("--url", default=DEFAULT_DRIVE_URL, help="Google Drive folder URL or ID")
    parser.add_argument("--dest", required=True, type=Path, help="Destination .cdn root directory (files saved under <dest>/en/...)")
    parser.add_argument("--profile", choices=sorted(PROFILES.keys()), default="android_medium", help="Which archive sets to download")
    parser.add_argument("--list-only", action="store_true", help="List matching subfolders and file counts without downloading")
    args = parser.parse_args()

    try:
        root_id = extract_folder_id(args.url)
        print(f"[cdn] Listing Google Drive folder {root_id}...")
        root_entries = list_drive_folder(root_id)
        if not root_entries:
            raise RuntimeError("No entries found in Google Drive folder (is the link public?).")

        # Follow 'en' subfolder automatically if present at root.
        en_entry = next((e for e in root_entries if e[2] and e[1].lower() == "en"), None)
        if en_entry:
            lang_id, lang_name = en_entry[0], en_entry[1]
            print(f"[cdn] Entering subfolder '{lang_name}' ({lang_id})...")
            subfolders = [e for e in list_drive_folder(lang_id) if e[2]]
            base_out = args.dest / lang_name
        else:
            subfolders = [e for e in root_entries if e[2]]
            base_out = args.dest

        allowed = PROFILES[args.profile]
        selected = [sf for sf in subfolders if allowed is None or sf[1] in allowed]
        if not selected:
            raise RuntimeError("No matching CDN archive subfolders found.")

        plan: list[tuple[str, str, Path]] = []
        for sf_id, sf_name, _ in sorted(selected, key=lambda x: x[1]):
            files = [
                e for e in list_drive_folder(sf_id)
                if not e[2] and not e[1].lower().startswith("s_asset-")
            ]
            print(f"[cdn]   {sf_name}: {len(files)} file(s)")
            for fid, fname, _ in files:
                plan.append((fid, f"{sf_name}/{fname}", base_out / sf_name / fname))

        print(f"[cdn] Total files queued ({args.profile}): {len(plan)}")
        if args.list_only:
            return 0

        total_bytes = 0
        for idx, (fid, rel, dest_path) in enumerate(plan, 1):
            if dest_path.is_file() and dest_path.stat().st_size > 0:
                sz = dest_path.stat().st_size
                total_bytes += sz
                print(f"[cdn] [{idx}/{len(plan)}] SKIP (exists, {format_bytes(sz)}): {rel}")
                continue
            print(f"[cdn] [{idx}/{len(plan)}] Downloading {rel}...")
            sz = download_file(fid, dest_path)
            total_bytes += sz
            print(f"[cdn] [{idx}/{len(plan)}] OK ({format_bytes(sz)}): {rel}")

        print(f"[cdn] Done! Downloaded/verified {len(plan)} file(s) ({format_bytes(total_bytes)}) into {base_out}")
        return 0
    except KeyboardInterrupt:
        print("\n[cdn] Cancelled by user.", file=sys.stderr)
        return 130
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
