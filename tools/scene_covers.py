"""Covers for the three traditions packs: TURF SMOKE (the pub), TULIP GLASS (the tea house) and MUSTARD FIELD (the
rooftop). Each record's picture (tools/cover-art/STEM.jpg) was drawn new in the style of its SESH room, with the room's
picture on sesh.stephen8n.com as the style reference: evoking the room, not copied from it. No people, no faces.
This brings each one down to the FM-1's own 80 x 80 in sixteen colours, saved at 240 pixels.
Run: python3 tools/scene_covers.py [sheet.png]"""
import os
import sys

from PIL import Image, ImageEnhance

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "cover-art")
OUT = os.path.join(HERE, "..", "tracks", "covers")

STEMS = ("10-soft-day", "11-half-door", "12-currach", "13-bog-cotton", "14-slow-reel", "15-long-evening",
         "20-ferry-wake", "21-lodos", "22-tulip-glass", "23-backgammon", "24-gull-roof", "25-last-ferry",
         "30-rooftop", "31-kite-string", "32-mustard-field", "33-tubewell", "34-monsoon", "35-moonrise")


def cover(stem):
    im = Image.open(os.path.join(ART, stem + ".jpg")).convert("RGB").resize((80, 80), Image.LANCZOS)
    im = ImageEnhance.Contrast(im).enhance(1.12)
    return im.quantize(16, method=Image.MEDIANCUT, kmeans=8, dither=Image.NONE).convert("RGB")


def main():
    sheet = Image.new("RGB", (6 * 250 - 10, 3 * 250 - 10), (0x18, 0x18, 0x18))
    for i, stem in enumerate(STEMS):
        big = cover(stem).resize((240, 240), Image.NEAREST)
        big.save(os.path.join(OUT, stem + ".png"))
        sheet.paste(big, ((i % 6) * 250, (i // 6) * 250))
    if len(sys.argv) > 1:
        sheet.save(sys.argv[1])


if __name__ == "__main__":
    main()
