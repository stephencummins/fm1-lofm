#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A cover for each record that has none in tracks/covers: its own shot, drawn clean on this computer at the screen's
# own 240 x 240. That file is the cover's master: the record store shows it large, and tools/track.py brings it down
# to the 80 x 80 in 16 colours a record carries for the FM-1's screen. A cover drawn by hand, put there under the
# track's name (square, 240 or more across), is never written over.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/covers tracks/covers
cc -std=c99 -O2 -Wall -Wextra -ffp-contract=off -Ibase/include -Icore core/lf_scene.c port/host/stills.c -o build/lfstills
SHOTS="tree pond lot walk flakes window snowman sleigh night bleak"
for f in tracks/*.txt; do
    stem=$(basename "$f" .txt)
    [ -f "tracks/covers/$stem.png" ] && continue
    shot=$(awk '$1 == "shot" { print $2 }' "$f"); [ -n "$shot" ] || shot=tree
    i=0; n=-1; for s in $SHOTS; do [ "$s" = "$shot" ] && n=$i; i=$((i + 1)); done
    [ $n -ge 0 ] || continue
    d=build/covers/$stem; rm -rf "$d"; mkdir -p "$d"
    build/lfstills "$d" $n 0 0 3 1 12 72
    python3 - "$d" "tracks/covers/$stem.png" <<'PY'
import glob, sys
from PIL import Image
im = Image.open(sorted(glob.glob(sys.argv[1] + "/*.ppm"))[0]).convert("RGB")
im.save(sys.argv[2])
PY
    echo "  cover: tracks/covers/$stem.png (its shot, $shot)"
done
