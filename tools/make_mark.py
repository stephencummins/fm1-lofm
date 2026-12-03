# LoFM-1's mark: a pixel record with the needle down, 16 x 16. make.py OUT.svg [PREVIEW.png]
import sys, math
BG, VINYL, SHEEN, LABEL, LABEL_HI, CREAM, ARM = '#241a3d', '#0b0912', '#5b4d86', '#c0262d', '#ff5a5f', '#f6ead0', '#d9d2c4'
g = [[BG]*16 for _ in range(16)]
cx, cy, R = 7.0, 9.0, 6.4                               # the record, low and left: the arm comes in from the top right
for y in range(16):
    for x in range(16):
        d = math.hypot(x + 0.5 - cx, y + 0.5 - cy)
        if d <= R: g[y][x] = VINYL
        if d <= 2.3: g[y][x] = LABEL
for x, y in ((3, 5), (2, 6), (2, 7), (4, 4), (10, 12), (9, 13), (11, 11), (11, 10)): g[y][x] = SHEEN   # the light on the grooves
for x, y in ((6, 8), (7, 8)): g[y][x] = LABEL_HI                                    # the label's light half
g[9][7] = CREAM; g[9][6] = LABEL                                                    # the spindle
for x, y in ((14, 1), (13, 1), (14, 2), (13, 2)): g[y][x] = ARM                     # the arm's pivot
for x, y in ((13, 3), (12, 4), (12, 5), (11, 6)): g[y][x] = CREAM                   # the arm
for x, y in ((10, 7), (11, 7)): g[y][x] = LABEL_HI                                  # the head, on the record
out = ["<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16' shape-rendering='crispEdges'><rect width='16' height='16' fill='%s'/>" % BG]
cols = {}
for y in range(16):
    for x in range(16):
        if g[y][x] != BG: cols.setdefault(g[y][x], []).append(f"M{x} {y}h1v1H{x}z")
for c, d in cols.items(): out.append(f"<path fill='{c}' d='{''.join(d)}'/>")
out.append("</svg>")
open(sys.argv[1], 'w').write(''.join(out) + '\n')
if len(sys.argv) > 2:
    from PIL import Image
    im = Image.new('RGB', (16, 16))
    for y in range(16):
        for x in range(16): im.putpixel((x, y), tuple(int(g[y][x][i:i+2], 16) for i in (1, 3, 5)))
    sheet = Image.new('RGB', (16*24 + 32 + 64 + 16 + 3*20, 16*24 + 40), (255, 255, 255))
    sheet.paste((15, 13, 22), (16*24 + 40 + 64, 0, sheet.width, sheet.height))
    sheet.paste(im.resize((384, 384), Image.NEAREST), (20, 20))
    for i, (s, x) in enumerate(((64, 420), (32, 420), (16, 420))): sheet.paste(im.resize((s, s), Image.NEAREST), (x, 20 + i*80))
    for i, (s, x) in enumerate(((64, 520), (32, 520), (16, 520))): sheet.paste(im.resize((s, s), Image.NEAREST), (x, 20 + i*80))
    sheet.save(sys.argv[2])
