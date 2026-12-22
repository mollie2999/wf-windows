#!/bin/bash
# Builds FrancaisUI.zip and FrancaisUI-6images-sombre.zip in the work folder. See README.md for the inputs.
# Usage: build.sh <work dir> <game dir> <cdn/en dir> <0.0.27 bundle.zip>
set -euo pipefail
[ $# -eq 4 ] || { sed -n 2,3p "$0"; exit 1; }
here=$(cd "$(dirname "$0")" && pwd); work=$(realpath "$1"); game=$(realpath "$2"); cdn=$(realpath "$3"); old=$(realpath "$4")
image=${STARPOINT_IMAGE:-reflipped-local:test}
cd "$work"; out=build/atlas_fr; rm -rf "$out"
python3 "$here/atlas_fr.py" "$game/bundle.zip" "$out"
python3 "$here/gacha_layout_fr.py" "$game/bundle.zip" "$out" "$cdn" >/dev/null
python3 "$here/more_fr.py" "$game/bundle.zip" "$out" "$cdn" "$old" "$game/mods/DarkModeUI.zip"
python3 "$here/stella_fr.py" "$game/bundle.zip" "$out" "$cdn"
docker run --rm --network none -v "$work":/w -v "$here":/s:ro -v "$cdn/..":/cdn:ro --entrypoint node "$image" /s/build.js
