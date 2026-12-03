#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Draws LoFM-1's shots on this computer (core/lf_scene.c, in strips as the FM-1 will) and writes, three times size:
#   build/stills/SHOT.gif       four seconds of each shot, the knobs where they start
#   build/stills/SHOT-worn.gif  the same with WOBBLE and DUST turned well up
#   build/stills/sheet.png      each shot at three settings of WOBBLE and DUST
#   build/stills/meters.png     what the picture shows of the hands: FILTER left (fog) and right (frost), keys held,
#                               the drums and bass out, the tape stopped
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/stills build/stills-tmp
cc -std=c99 -O2 -Wall -Wextra -ffp-contract=off -Ibase/include -Icore core/lf_scene.c port/host/stills.c -o build/lfstills
SHOTS="tree pond lot walk flakes window snowman sleigh night bleak"
i=0
for shot in $SHOTS; do
    bpm=72; [ $shot = pond ] && bpm=84
    for set in "plain 0.35 0.35 48" "worn 0.9 0.85 48" "clean 0.0 0.0 1"; do
        set -- $set
        d=build/stills-tmp/$shot-$1; rm -rf $d; mkdir -p $d
        build/lfstills $d $i $2 $3 ${SECTION:-2} $4 12 $bpm
    done
    i=$((i + 1))
done
n=0
for m in "0 0.3 0.3 -0.6 0 0 0" "1 0.3 0.3 -1 0 0 0" "2 0.3 0.3 0.5 0 0 0" "3 0.3 0.3 1 0 0 0" "0 0.3 0.3 0 0x0494 3 0" "1 0.3 0.3 0 0 3 1"; do
    set -- $m
    d=build/stills-tmp/meter-$n; rm -rf $d; mkdir -p $d
    build/lfstills $d $1 $2 $3 2 1 12 76 $4 $5 $6 $7
    n=$((n + 1))
done
SHOTS="$SHOTS" python3 - <<'PY'
from PIL import Image
import glob, os
shots = os.environ["SHOTS"].split()
big = lambda f: Image.open(f).resize((720, 720), Image.NEAREST)
sheet = Image.new("RGB", (730 * 3 + 10, 730 * len(shots) + 10), (20, 20, 24))
for r, shot in enumerate(shots):
    for kind, name in (("plain", shot), ("worn", shot + "-worn")):
        fr = [big(f) for f in sorted(glob.glob(f"build/stills-tmp/{shot}-{kind}/*.ppm"))]
        fr[0].save(f"build/stills/{name}.gif", save_all=True, append_images=fr[1:], duration=83, loop=0)
    for c, kind in enumerate(("clean", "plain", "worn")):
        sheet.paste(big(sorted(glob.glob(f"build/stills-tmp/{shot}-{kind}/*.ppm"))[0]), (10 + c * 730, 10 + r * 730))
sheet.save("build/stills/sheet.png")
meters = Image.new("RGB", (730 * 3 + 10, 730 * 2 + 10), (20, 20, 24))
for n in range(6):
    meters.paste(big(f"build/stills-tmp/meter-{n}/f0000.ppm"), (10 + (n % 3) * 730, 10 + (n // 3) * 730))
meters.save("build/stills/meters.png")
PY
rm -rf build/stills-tmp
ls build/stills
