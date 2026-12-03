#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Dresses the browser emulator's page in LoFM-1's look, as Zodiac's tools/site.py does for Zodiac.

fm1-base's ./build.sh --web makes app/build/emu/; copy it into site/emu/ and run this on the copy:

    python3 tools/dress_emu.py site/emu/index.html

It gives the page the site's sheet, bar and nav, the wall of pictures down the sides, the holly colours, square mono
buttons, what the controls do in words, and the footer. Nothing in base/ is changed: only the copy named."""
import sys
from pathlib import Path

FONTS = ('<link rel="preconnect" href="https://fonts.googleapis.com">\n'
         '<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>\n'
         '<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Archivo:wght@400;500;600&family=IBM+Plex+Mono:wght@400;500&display=swap">')

DARK = "--ground: #0f0d16; --ink: #f3f1ee; --muted: #9a94a6; --rule: #2e2a38; --accent: #ff5a5f; --card: #18151f; --on-accent: #1a0406; --lwall: 0.26;"
CSS = """<style>
  /* LoFM-1's look over the emulator page's own (tools/dress_emu.py) */
  :root, :root[data-theme="light"] { --ground: #ffffff; --ink: #111110; --muted: #6e6a64; --rule: #d9d6d1; --accent: #b8232b; --card: #f6f5f3; --on-accent: #fff; --lwall: 0.18; }
  @media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) { %(dark)s } }
  :root[data-theme="dark"] { %(dark)s }
  body { font-family: "Archivo", "Helvetica Neue", Helvetica, Arial, sans-serif; padding: 0; -webkit-font-smoothing: antialiased; }
  a { color: inherit; text-decoration-color: var(--accent); text-underline-offset: 3px; }
  :focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; }
  .lwall { position: fixed; inset: 0 -96px; z-index: -1; pointer-events: none; overflow: hidden; display: grid;
    grid-template-columns: repeat(auto-fill, 96px); grid-auto-rows: 96px; justify-content: center;
    --m: linear-gradient(to right, #000 calc(50%% - 560px), transparent calc(50%% - 500px), transparent calc(50%% + 500px), #000 calc(50%% + 560px)); -webkit-mask-image: var(--m); mask-image: var(--m); }
  .lwall i { display: block; background: center / cover no-repeat; image-rendering: pixelated; opacity: var(--lwall); }
  .lsheet { position: relative; max-width: 960px; margin: 24px auto; border: 1px solid var(--rule); background: var(--ground); }
  @media (max-width: 1000px) { .lsheet { margin: 0; border-width: 0 0 1px; } }
  .lsheet main { max-width: none; padding: 16px; }
  header.lbar { display: flex; flex-wrap: wrap; align-items: center; gap: 8px 16px; padding: 12px 16px; margin: 0; max-width: none; border-bottom: 1px solid var(--rule); }
  .lbar img { width: 32px; height: 32px; flex: none; image-rendering: pixelated; }
  .lbar h1 { font: 600 19px/1.2 "Archivo", sans-serif; letter-spacing: -0.01em; margin: 0; }
  .lbar h1 a { display: inline-flex; align-items: center; gap: 16px; color: var(--ink); text-decoration: none; }
  .lbar .model, .lbar nav, .lhow .label { font: 12.5px/1.5 "IBM Plex Mono", ui-monospace, Menlo, monospace; letter-spacing: 0.045em; color: var(--muted); }
  .lbar .model { flex: 1 1 200px; }
  .lbar nav { display: flex; flex-wrap: wrap; gap: 4px 14px; margin: 0; }
  .lbar nav a, .lbar nav button { color: var(--muted); text-decoration: none; background: none; border: 0; padding: 0; font: inherit; letter-spacing: inherit; cursor: pointer; }
  .lbar nav a:hover, .lbar nav button:hover { color: var(--ink); }
  .bar button, .speak button { border-radius: 0; border-color: var(--ink); background: none; font: 500 13px/1 "IBM Plex Mono", ui-monospace, Menlo, monospace; letter-spacing: 0.045em; padding: 9px 14px; }
  .bar button:hover, .speak button:hover { border-color: var(--accent); }
  .start button { border-radius: 0; background: var(--accent); color: var(--on-accent); font: 500 15px/1 "IBM Plex Mono", ui-monospace, Menlo, monospace; letter-spacing: 0.045em; padding: 14px 22px; }
  .speak { border-radius: 0; background: none; padding: 14px 16px; }
  .speak summary h2 { font: 12.5px/1.55 "IBM Plex Mono", ui-monospace, Menlo, monospace; letter-spacing: 0.045em; color: var(--muted); font-weight: 400; text-transform: lowercase; }
  .speak input, .bar input { accent-color: var(--accent); }
  .lhow { padding: 18px 16px; border-top: 1px solid var(--rule); }
  .lhow h2 { font: 12.5px/1.55 "IBM Plex Mono", ui-monospace, Menlo, monospace; letter-spacing: 0.045em; color: var(--muted); font-weight: 400; margin: 0 0 12px; }
  .lhow p { margin: 0 0 12px; max-width: 64ch; }
  .lhow table { border-collapse: collapse; width: 100%%; max-width: 720px; font-size: 14.5px; }
  .lhow td { padding: 7px 14px 7px 0; border-top: 1px solid var(--rule); vertical-align: top; }
  .lhow td:first-child { font: 12.5px/1.6 "IBM Plex Mono", ui-monospace, Menlo, monospace; letter-spacing: 0.045em; color: var(--muted); white-space: nowrap; }
  .lfoot { padding: 18px 16px 22px; font-size: 13.5px; color: var(--muted); border-top: 1px solid var(--rule); } .lfoot p { margin: 0 0 6px; max-width: 80ch; }
</style>""" % {"dark": DARK}

BAR = ('<div class="lwall" id="lwall" aria-hidden="true"></div>\n<div class="lsheet">\n'
       '<header class="lbar"><h1><a href="../"><img src="../mark.svg" alt="">lofm-1</a></h1>'
       '<span class="model">in the browser · the same firmware the fm-1 runs · 0.1.0</span>'
       '<nav aria-label="LoFM-1"><button type="button" id="ltheme">theme</button><a href="../">home</a>'
       '<a href="../#records">packs</a><a href="../#controls">controls</a><a href="../install/">install</a>'
       '<a href="https://zodiac.stephen8n.com/">zodiac</a><a href="https://aisling.stephen8n.com/">aisling</a>'
       '<a href="https://stephen8n.com">stephen8n</a></nav></header>')

HOW = """<section class="lhow">
<h2>what the controls do</h2>
<p>Press <b>Switch on</b>, then PLAY/STOP puts the needle down. Left alone for twenty seconds, a record runs out at its end and the next goes on.</p>
<table>
<tr><td>PLAY/STOP</td><td>puts the needle down, and lifts it</td></tr>
<tr><td>PRESETS</td><td>chooses the record</td></tr>
<tr><td>KNOB1 FILTER</td><td>left of the middle muffles the record, right of it thins it</td></tr>
<tr><td>KNOB2 WOBBLE</td><td>how far the record's speed wanders</td></tr>
<tr><td>KNOB3 DUST</td><td>crackle and hiss, and a duller top</td></tr>
<tr><td>KNOB4 CHOP</td><td>the record cut up by itself, more and more as you turn it</td></tr>
<tr><td>the lower keys</td><td>sixteen slices of the last two bars: hold one to loop it, hold several to play them in turn</td></tr>
<tr><td>the upper keys</td><td>the moves: tape stop, half speed, backwards, stutter, no drums, no bass, keys alone, sleigh bells, skip, spin back</td></tr>
<tr><td>SAVE</td><td>keeps the four knobs for this record: they come back with it</td></tr>
<tr><td>ALGORITHM</td><td>turns through the tips on the screen</td></tr>
<tr><td>MASTER</td><td>the volume</td></tr>
</table>
</section>
<footer class="lfoot"><p>LoFM-1 is free software under the GNU General Public License, version 3. The emulator's page and panel are from fm1-base by Charles Vestal.</p>
<p>Not made by or connected with M-VAVE.</p></footer>
</div>
"""

JS = """<script>
(function () {
  var k = "lofm:theme", r = document.documentElement, t = null;
  try { t = localStorage.getItem(k); } catch (e) {}
  if (t) r.dataset.theme = t;
  document.getElementById("ltheme").addEventListener("click", function () {
    var dark = r.dataset.theme ? r.dataset.theme === "dark" : matchMedia("(prefers-color-scheme: dark)").matches;
    r.dataset.theme = dark ? "light" : "dark";
    try { localStorage.setItem(k, r.dataset.theme); } catch (e) {}
  });
  /* the wall: tiles of the eight shots down the sides, as on the front page (still here: the panel is the thing to watch) */
  var wall = document.getElementById("lwall"), S = ["bleak", "flakes", "snowman", "window", "pond", "sleigh", "walk", "night"], n = 0;
  function fill() {
    var want = (Math.ceil(innerWidth / 96) + 3) * (Math.ceil(innerHeight / 96) + 1);
    for (; n < want; n++) { var e = document.createElement("i"); e.style.backgroundImage = "url(../img/" + S[Math.random() * 8 | 0] + ".png)"; wall.appendChild(e); }
  }
  fill(); addEventListener("resize", fill);
})();
</script>"""


def main(path):
    p = Path(path)
    h = p.read_text(encoding="utf-8")
    head = "<header>\n  <h1>lofm</h1>\n</header>"
    if "lsheet" in h:
        raise SystemExit("already dressed: run it on a fresh copy of app/build/emu/index.html")
    if h.count("</head>") != 1 or h.count(head) != 1 or h.count("</main>") != 1:
        raise SystemExit("the emulator's page has changed shape: tools/dress_emu.py no longer fits it")
    h = h.replace("<title>lofm in the browser</title>", "<title>LoFM-1 in the browser</title>")
    h = h.replace("</head>", f'<link rel="icon" type="image/svg+xml" href="../mark.svg">\n{FONTS}\n{CSS}\n</head>')
    h = h.replace(head, BAR)
    h = h.replace("</main>", "</main>\n" + HOW + JS, 1)
    p.write_text(h, encoding="utf-8")
    print(f"dressed {p}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "site/emu/index.html")
