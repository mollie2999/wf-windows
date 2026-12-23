#!/usr/bin/env python3
"""Merges the French mods into the two zips the launcher's French switch uses.
Usage: pack.py <out dir> <dark six pictures zip> <mod.zip>...   (the mods must not share files)"""
import os, sys, zipfile
out, dark, mods = sys.argv[1], sys.argv[2], sys.argv[3:]
os.makedirs(out, exist_ok=True)
for name, srcs in (("FrenchPack.zip", mods), ("FrenchPack-Dark.zip", [dark])):
    seen = set()
    with zipfile.ZipFile(os.path.join(out, name), "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for src in srcs:
            with zipfile.ZipFile(src) as s:
                for n in s.namelist():
                    if n in seen: sys.exit(f"{n} is in two mods")
                    seen.add(n)
                    z.writestr(zipfile.ZipInfo(n, (2026, 1, 1, 0, 0, 0)), s.read(n), zipfile.ZIP_DEFLATED)
    print(name, len(seen), "files", os.path.getsize(os.path.join(out, name)))
