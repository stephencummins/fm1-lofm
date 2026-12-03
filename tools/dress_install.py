#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Dresses the web installer's page in LoFM-1's look, as Zodiac's tools/site.py does for Zodiac.

fm1-base's tools/make_site.py makes install/ and firmware/ from a release package; copy both into site/ and run this
on the copy:

    python3 tools/dress_install.py site/install/index.html 0.1.0

Nothing in base/ is changed: only the copy named."""
import re
import sys
from pathlib import Path

FONTS = ('<link rel="preconnect" href="https://fonts.googleapis.com">\n'
         '<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>\n'
         '<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Archivo:wght@400;500;600&family=IBM+Plex+Mono:wght@400;500&display=swap">')

DARK = "--bg: #0f0d16; --fg: #f3f1ee; --dim: #9a94a6; --accent: #ff5a5f; --on-accent: #1a0406; --bad: #ff8a73;"
CSS = """<style>
  /* LoFM-1's look over the installer's own (tools/dress_install.py) */
  :root, :root[data-theme="light"] { --bg: #ffffff; --fg: #111110; --dim: #6e6a64; --accent: #b8232b; --on-accent: #fff; --bad: #a3271b; }
  @media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) { %(dark)s } }
  :root[data-theme="dark"] { %(dark)s }
  body { font-family: "Archivo", "Helvetica Neue", Helvetica, Arial, sans-serif; }
  .lbar { max-width: 520px; margin: 0 auto; padding: 16px 16px 0; display: flex; align-items: center; gap: 10px; }
  .lbar img { width: 32px; height: 32px; image-rendering: pixelated; } .lbar a { display: inline-flex; align-items: center; gap: 10px; font-weight: 600; font-size: 19px; color: var(--fg); text-decoration: none; }
  .lbar span { font: 12.5px/1.5 "IBM Plex Mono", ui-monospace, Menlo, monospace; letter-spacing: 0.045em; color: var(--dim); }
  .lrow { max-width: 520px; margin: 14px auto 0; padding: 0 16px; display: grid; grid-template-columns: repeat(8, 1fr); gap: 4px; }
  .lrow img { width: 100%%; height: auto; image-rendering: pixelated; display: block; }
  main { padding-top: 24px !important; }
  h1 { font-weight: 600; letter-spacing: -0.02em; }
  button { border-radius: 0 !important; font-family: "IBM Plex Mono", ui-monospace, Menlo, monospace !important; font-size: 13.5px !important; letter-spacing: 0.045em; padding: 12px 18px !important; }
  .lang { padding: 4px 0 !important; }
</style>
<script>try { var t = localStorage.getItem("lofm:theme"); if (t) document.documentElement.dataset.theme = t; } catch (e) {}</script>""" % {"dark": DARK}

SHOTS = ["bleak", "flakes", "snowman", "window", "pond", "sleigh", "walk", "night"]


def main(path, version):
    p = Path(path)
    h = p.read_text(encoding="utf-8")
    if "lbar" in h:
        raise SystemExit("already dressed: run it on a fresh copy of make_site.py's install/index.html")
    if h.count("</head>") != 1 or h.count("<body>") != 1:
        raise SystemExit("the installer's page has changed shape: tools/dress_install.py no longer fits it")
    # the base writes the build's name ("lofm") into its sentences: there it is the firmware's, LoFM-1
    h = re.sub(r'(?<![\w/.\-=>])lofm(?![\w.\-/:"])', "LoFM-1", h)
    row = "".join(f'<img src="../img/{n}.png" alt="">' for n in SHOTS)
    h = h.replace("</head>", f'<link rel="icon" type="image/svg+xml" href="../mark.svg">\n{FONTS}\n{CSS}\n</head>')
    h = h.replace("<body>", f'<body>\n<div class="lbar"><a href="../"><img src="../mark.svg" alt="">lofm-1</a>'
                            f'<span>install · {version}</span></div>\n<div class="lrow" aria-hidden="true">{row}</div>')
    p.write_text(h, encoding="utf-8")
    print(f"dressed {p}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
