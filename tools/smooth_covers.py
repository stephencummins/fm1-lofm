#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Smooth covers:  smooth_covers.py STEM ...     (92-ferry-wake 33-tubewell)

tools/cover-art/STEM.jpg brought down to 200 x 200 and kept as tracks/covers/smooth/STEM.jpg, as good as its record has
room for (8192 bytes in all). tools/track.py puts it in the record instead of the 80 x 80 one; core/lf_pic.c unpacks it.
The files are in the repo, so that a record comes out the same whatever Pillow is here."""
import io, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import track
from PIL import Image

for stem in sys.argv[1:]:
    tr = track.build(os.path.join(track.ROOT, "tracks", stem + ".txt"))
    im = Image.open(os.path.join(track.ROOT, "tools", "cover-art", stem + ".jpg")).convert("RGB").resize((200, 200), Image.LANCZOS)
    for q in range(92, 9, -1):
        b = io.BytesIO()
        im.save(b, "JPEG", quality=q, optimize=True, subsampling=2)
        try:
            rec = track.pack(tr, b.getvalue())
        except track.Bad as e:
            if "is the most" not in str(e):
                sys.exit(f"smooth_covers.py: {e}")
            continue
        out = os.path.join(track.ROOT, "tracks", "covers", "smooth", stem + ".jpg")
        os.makedirs(os.path.dirname(out), exist_ok=True)
        open(out, "wb").write(b.getvalue())
        print(f"  {stem}: quality {q}, {len(b.getvalue())} bytes, the record {len(rec)}")
        break
    else:
        sys.exit(f"smooth_covers.py: {stem}: no room for it")
