#!/bin/sh
# the smooth covers' reader, against Pillow's and against spoiled files
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/pic
python3 - <<'P'
import glob, os
from PIL import Image
for f in sorted(glob.glob("tracks/covers/smooth/*.jpg")):
    im = Image.open(f).convert("RGB").resize((240, 240), Image.BILINEAR)
    open("build/pic/" + os.path.basename(f)[:-4] + ".rgb", "wb").write(im.tobytes())
P
cc -std=c99 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -Icore core/lf_pic.c tests/pic_test.c -o build/pic_test
set --
for f in tracks/covers/smooth/*.jpg; do set -- "$@" "$f" "build/pic/$(basename "$f" .jpg).rgb"; done
build/pic_test "$@"
