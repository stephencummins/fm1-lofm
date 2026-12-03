#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Draws LoFM-1's shots on this computer (core/lf_scene.c, in strips as the FM-1 will) and writes, three times size:
#   build/stills/SHOT.gif       four seconds of each shot, the knobs where they start
#   build/stills/SHOT-worn.gif  the same with WOBBLE and DUST turned well up
#   build/stills/sheet.png      each shot at three settings of WOBBLE and DUST
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/stills build/stills-tmp
cc -std=c99 -O2 -Wall -Wextra -ffp-contract=off -Ibase/include -Icore core/lf_scene.c port/host/stills.c -o build/lfstills
i=0
for shot in tree pond; do
    bpm=72; [ $shot = pond ] && bpm=84
    for set in "plain 0.35 0.35 48" "worn 0.9 0.85 48" "clean 0.0 0.0 1"; do
        set -- $set
        d=build/stills-tmp/$shot-$1; rm -rf $d; mkdir -p $d
        build/lfstills $d $i $2 $3 2 $4 12 $bpm
    done
    i=$((i + 1))
done
python3 - <<'PY'
from PIL import Image
import glob
big = lambda f: Image.open(f).resize((720, 720), Image.NEAREST)
sheet = Image.new("RGB", (720 * 3 + 40, 720 * 2 + 30), (20, 20, 24))
for r, shot in enumerate(("tree", "pond")):
    for kind, name in (("plain", shot), ("worn", shot + "-worn")):
        fr = [big(f) for f in sorted(glob.glob(f"build/stills-tmp/{shot}-{kind}/*.ppm"))]
        fr[0].save(f"build/stills/{name}.gif", save_all=True, append_images=fr[1:], duration=83, loop=0)
    for c, kind in enumerate(("clean", "plain", "worn")):
        sheet.paste(big(sorted(glob.glob(f"build/stills-tmp/{shot}-{kind}/*.ppm"))[0]), (10 + c * 730, 10 + r * 730))
sheet.save("build/stills/sheet.png")
PY
rm -rf build/stills-tmp
ls -la build/stills
