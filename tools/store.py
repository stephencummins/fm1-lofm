#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The record store's files:  store.py OUT     (OUT/store/, to stand beside the site's pages)

From store/shelves.txt (the packs and their records), build/records (tools/track.py) and tracks/covers:
  index.html, crate.js, alive.js   the page (store/); alive.js moves the front cover
  make.html, track.js, sty.js   the record maker's page
  gnome.js               the site's look on both pages: the wall of pictures and the holly
  records.json           the packs (name, slug for the page's #pack-SLUG, the day it came out) and each record's
                         name, credit, tempo, length, size and sum
  rec/NAME.lfr           the record's file, as it goes onto an FM-1
  cover/NAME.png         its cover, 480 across (a 240 master doubled pixel for pixel; a larger one brought down)
  audio/NAME.mp3         forty seconds of it, as the FM-1 plays it (build/lfwav; needs ffmpeg)"""
import json, os, re, shutil, struct, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import track
from PIL import Image

ROOT = track.ROOT
SIDE, SECONDS = 480, 40


def shelves():
    packs = []
    for raw in open(os.path.join(ROOT, "store", "shelves.txt")):
        line = raw.split("#")[0].strip()
        if not line:
            continue
        key, _, rest = line.partition(" ")
        if key == "pack":
            packs.append({"name": rest.strip(), "slug": re.sub(r"[^a-z0-9]+", "-", rest.strip().lower()).strip("-"), "about": "", "records": []})
        elif key == "added":
            if not re.fullmatch(r"\d{4}-\d\d-\d\d", rest.strip()):
                sys.exit(f"store.py: added {rest.strip()}: a day is written 2026-12-07")
            packs[-1]["added"] = rest.strip()
        elif key == "about":
            packs[-1]["about"] = rest.strip()
        else:
            packs[-1]["records"].append(line)
    return packs


def main(out):
    out = os.path.join(out, "store")
    for d in ("rec", "cover", "audio"):
        os.makedirs(os.path.join(out, d), exist_ok=True)
    for f in ("index.html", "crate.js", "alive.js", "make.html", "track.js", "sty.js", "gnome.js"):
        shutil.copy(os.path.join(ROOT, "store", f), os.path.join(out, f))
    subprocess.run(["cc", "-std=c99", "-O2", "-ffp-contract=off", "-Ibase/include", "core/lofm.c", "core/lf_smp.c", "core/lf_samples.c",
                    "build/lf_all_tracks.c", "port/host/render.c", "-lm", "-o", "build/lfwav"], cwd=ROOT, check=True)
    number = {l.split("\t")[1]: l.split("\t")[0] for l in subprocess.run([os.path.join(ROOT, "build", "lfwav"), "--list"], capture_output=True, text=True, check=True).stdout.splitlines()}
    packs, seen = shelves(), set()
    for p in packs:
        recs = []
        for stem in p["records"]:
            if stem in seen:
                sys.exit(f"store.py: {stem} stands in two packs")
            seen.add(stem)
            t, _beats, secs, _loop = track.build(os.path.join(ROOT, "tracks", stem + ".txt"))
            rec = open(os.path.join(ROOT, "build", "records", stem + ".lfr"), "rb").read()
            open(os.path.join(out, "rec", stem + ".lfr"), "wb").write(rec)
            im = Image.open(os.path.join(ROOT, "tracks", "covers", stem + ".png")).convert("RGB")
            side = min(im.size)
            im = im.crop(((im.width - side) // 2, (im.height - side) // 2, (im.width + side) // 2, (im.height + side) // 2))
            im.resize((SIDE, SIDE), Image.NEAREST if side * 2 <= SIDE else Image.LANCZOS).save(os.path.join(out, "cover", stem + ".png"), optimize=True)
            crc = struct.unpack("<I", rec[8:12])[0]
            mp3, mark = os.path.join(out, "audio", stem + ".mp3"), os.path.join(ROOT, "build", "store-audio", f"{stem}-{crc:08x}")
            if not (os.path.exists(mp3) and os.path.exists(mark)):         # the sound again only when the record has changed
                os.makedirs(os.path.dirname(mark), exist_ok=True)
                wav = mark + ".wav"
                subprocess.run([os.path.join(ROOT, "build", "lfwav"), wav, number[t["name"]], "1", "0"], check=True, capture_output=True)
                subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", wav, "-t", str(SECONDS), "-af", f"afade=t=out:st={SECONDS - 3}:d=3",
                                "-map_metadata", "-1", "-b:a", "112k", mp3], check=True)
                os.remove(wav)
                open(mark, "w").close()
            bars = sum(s[1] for s in secs)
            recs.append({"id": stem, "name": t["name"], "credit": t["credit"], "bpm": round(t["tempo"]), "time": {16: "4/4", 12: "6/8", 20: "5/4"}[t["bar"]],
                         "keys": t["keys"], "kit": t["kit"], "bass": t["bass"], "lead": t["lead"], "secs": round(bars * track.BEATS[t["bar"]] * 60 / t["tempo"]),
                         "size": len(rec), "crc": crc, "sharp": side * 2 <= SIDE})
        p["records"] = recs
    json.dump({"slots": 32, "packs": packs}, open(os.path.join(out, "records.json"), "w"), indent=1)
    print(f"store: {sum(len(p['records']) for p in packs)} records in {len(packs)} pack(s) -> {out}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
