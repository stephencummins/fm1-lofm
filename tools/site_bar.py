#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Lo-FM's bar, written once for every page of the site (its look is site/bar.css):

    python3 tools/site_bar.py            puts it into the pages that are kept by hand or made elsewhere
                                         (site/index.html, and store/index.html and store/make.html of the firmware's
                                         repo, given as a second argument: python3 tools/site_bar.py ../lofm)

tools/dress_emu.py and tools/dress_install.py call bar() for the emulator's and the installer's pages. A page's bar
stands between the two marks <!--LOFM-BAR--> and <!--/LOFM-BAR-->."""
import re
import sys
from pathlib import Path

OPEN, CLOSE = "<!--LOFM-BAR-->", "<!--/LOFM-BAR-->"
KIT = [("https://aisling.stephen8n.com/", "AISLING", "AISLING: Irish ambient for the FM-1 that plays itself"),
       (None, "LO-FM", "Lo-FM: a lofi record player for the FM-1"),
       ("https://zodiac.stephen8n.com/", "ZODIAC", "Zodiac: twelve signs that play themselves"),
       ("https://drover.stephen8n.com/", "DROVER", "DROVER: a generative sequencer for VIBE FM")]
PAGES = [("store", "store/", "Record store"), ("make", "store/make.html", "make a record"), ("emu", "emu/", "emulator"),
         ("install", "install/", "install"), ("controls", "#controls", "controls")]


def bar(root, current, strip, theme="theme", h1=False):
    """root: the way to the site's top ("" or "../"); current: a key of PAGES, or None on the front page;
    strip: the words under the bar; theme: the id of the theme button, or None for none; h1: the name is the page's."""
    home = root or "./"
    name = '<span class="name">LO-FM</span>'
    kit = "".join(f'<a href="{h or home}" title="{what}"' + ("" if h else ' aria-current="page"' if current is None else ' aria-current="true"') + f">{label}</a>"
                  for h, label, what in KIT)
    pages = "".join(f'<a{" class=\"shop\"" if key == "store" else ""} href="{root}{h}"' + (' aria-current="page"' if key == current else "") + f">{label}</a>"
                    for key, h, label in PAGES)
    if theme:
        pages += f'<button type="button" id="{theme}">theme</button>'
    return (f'{OPEN}\n<header class="sitebar">\n'
            f'<a class="home" href="{home}"' + (' aria-current="page"' if current is None else "") + f'><img src="{root}mark.svg" alt="">'
            + (f"<h1>{name}</h1>" if h1 else name) + '<span class="by">by CU_STE</span></a>\n'
            f'<nav class="kit" aria-label="Firmwares by CU_STE">{kit}</nav>\n'
            f'<nav class="pages" aria-label="Lo-FM\'s pages">{pages}</nav>\n'
            f'</header>\n<div class="sitestrip"><span>{strip}</span><span>by CU_STE · <a href="https://www.stephen8n.com">www.stephen8n.com</a></span></div>\n{CLOSE}')


def links(root):
    return f'<link rel="stylesheet" href="{root}fonts/fonts.css">\n<link rel="stylesheet" href="{root}bar.css">'


def put(path, root, current, strip, **kw):
    p = Path(path)
    h = p.read_text(encoding="utf-8")
    if h.count(OPEN) != 1 or h.count(CLOSE) != 1:
        raise SystemExit(f"{p}: no place for the bar ({OPEN} ... {CLOSE})")
    h = re.sub(re.escape(OPEN) + r".*?" + re.escape(CLOSE), lambda _: bar(root, current, strip, **kw), h, flags=re.S)
    p.write_text(h, encoding="utf-8")
    print(f"bar: {p}")


if __name__ == "__main__":
    here = Path(__file__).resolve().parent.parent
    put(here / "site/index.html", "", None, "lo-fm · a lofi record player for M-VAVE's FM-1")
    if len(sys.argv) > 1:
        put(Path(sys.argv[1]) / "store/index.html", "../", "store", "lo-fm · the record store")
        put(Path(sys.argv[1]) / "store/make.html", "../", "make", "lo-fm · the record maker")
