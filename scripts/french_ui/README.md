# French UI mod

Builds `FrancaisUI.zip`, a launcher mod that brings back Kakao's official French interface (dropped in April 2022) on the
English client. **No game text or art is in this folder**: you supply the files, and the mod is generated from them.

## What it changes

- Interface text, tutorial text and loading tips.
- About 200 interface pictures. The English names are pointed at the French pictures still in the same sheet, so only the
  lookup table changes and dark mode keeps working.
- Five tutorial videos, the rank-up and max-bond banners, the reset-position button and the home "SUIVANT" tag.
- The title of the "Bases de W.F. avec Stella" page. No official French version of it is known; the official menu banner's
  lettering is enlarged onto it.

`FrancaisUI-6images-sombre.zip` holds six pictures that are French only in app 0.0.27. It is based on dark mode's sheet:
enable it only with dark mode on, below `DarkModeUI.zip` in the mod list.

Still English (no French source found): 32 newer pictures, the level-up banner, event and gacha banners, comic pages.

## Building

Needs Python 3 with Pillow and NumPy, Docker, and a local Starpoint server image (`STARPOINT_IMAGE`, default
`reflipped-local:test`) whose table reader `build.js` uses.

    ./build.sh <work dir> <game dir> <cdn/en dir> <0.0.27 bundle.zip>

`<game dir>` holds `bundle.zip` and `mods/DarkModeUI.zip`. The work dir needs:

| File | Content |
|---|---|
| `ui_string_fr.json` | recovered French strings: `{"key/0": {"fr": …, "en_then": …}}` |
| `build/installed_ui.bin`, `build/bundle_now.bin`, `build/bundle_60.bin` | `ui_string` tables from the current game data, the current bundle and the 0.0.60 bundle; run `inspect_tables.js` to make the `.json` files |
| `build/tut/` | made by `extract_tutorial.py` |
| `cdn_files_fr/sources.json`, `build/bundle_names.txt` | list of `_fr` files in the English CDN, and the bundle's file names; run `map_extra.js` to make `build/extra/` |

The two `.js` helpers run in the same container as `build.js`, with the work dir at `/w` and the CDN at `/cdn`.

## The launcher's French pack

    ./pack.py <out dir> FrancaisUI-6images-sombre.zip FrancaisUI.zip <story mod>.zip

makes `FrenchPack.zip` and `FrenchPack-Dark.zip`. The launcher turns the second on only together with dark mode and keeps it
last. The story mod (dialogue, names and banners recovered from recordings of the French version) is built outside this
repository. Release builds download both files from the `french-pack` release; upload them there when they change:

    gh release upload french-pack FrenchPack.zip FrenchPack-Dark.zip --clobber

The mod is a snapshot of asset version 2.1.146: rebuild it when a game data update changes `ui_string` or the sheets.
