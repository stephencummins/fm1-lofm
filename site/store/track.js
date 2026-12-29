/* SPDX-License-Identifier: GPL-3.0-only */
/* A track's text made into a record's file, in the page: tools/track.py again, and it must give the same bytes
   (store/test/track_test.js holds it to that, record by record). The format is in tracks/README.md. No page in
   here: the record maker (make.html) and the tests both use it. A track that is a recording cannot be made here. */
(function (root) {
  "use strict";
  const PC = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
  const QUALITY = {
    "": [0, 4, 7], "m": [0, 3, 7], "6": [0, 4, 7, 9], "m6": [0, 3, 7, 9], "69": [4, 7, 9, 2],
    "maj7": [0, 4, 7, 11], "m7": [0, 3, 7, 10], "7": [0, 4, 7, 10], "maj9": [4, 7, 11, 2], "m9": [3, 7, 10, 2],
    "9": [4, 7, 10, 2], "13": [10, 2, 4, 9], "7b9": [4, 7, 10, 1], "7#9": [4, 7, 10, 3], "7#5": [10, 4, 8], "dim": [0, 3, 6],
    "dim7": [0, 3, 6, 9], "m7b5": [0, 3, 6, 10], "sus4": [0, 5, 7], "sus2": [0, 2, 7], "7sus4": [0, 5, 7, 10],
    "add9": [0, 4, 7, 2],
  };
  const WEATHER = ["none", "rain", "snow", "bubbles", "smoke", "motes"], LIGHTS = ["flicker", "twinkle", "pulse", "glow"];   /* core/lf_scene.h */
  const SHOTS = ["tree", "pond", "lot", "walk", "flakes", "window", "snowman", "sleigh", "night", "bleak", "cover"];
  const KITS = ["sticks", "brushes", "darbuka", "dhol", "congas"];   // (darbuka, dhol, harmonium, tumbi: Lo-FM 0.5; koto, shamisen, kokyu, congas: 0.6)
  const KEYS = ["piano", "ep", "organ", "guitar", "vibes", "strings", "celesta", "harmonium", "koto"];
  const BASS = ["pluck", "upright"];
  const LEAD = ["keys", "trumpet", "vibes", "sax", "tumbi", "koto", "shamisen", "kokyu"];
  const PARTS = { keys: 1, bass: 2, drums: 4, tune: 8, bells: 16, arp: 32, all: 63, none: 0 };
  const PATTERN = { kick: "123456789", snare: "123456789rs", hat: "123456789oRr", foot: "123456789",
                    shaker: "123456789", sleigh: "123456789", comp: "123456789n", bass: "R5oan" };
  const LINES = ["kick", "snare", "hat", "foot", "shaker", "sleigh", "comp", "bass"];
  const MAX = 8192, SECS = 12, BEATS = 6, NAME = 26, COVER = 3232;

  class Bad extends Error {}
  const words = s => s.split(/\s+/).filter(Boolean);

  function pcOf(name) {
    const m = /^([A-G])([#b]?)$/.exec(name);
    if (!m) throw new Bad(`'${name}' is not a note name`);
    return (PC[m[1]] + { "": 0, "#": 1, "b": -1 }[m[2]] + 12) % 12;
  }

  /* -> [the bass's note, the keys' notes]: the keys' notes stacked upward from `low`, in the turn of the chord that
     sits nearest the middle of the keys' range */
  function chord(sym, low) {
    const m = /^([A-G][#b]?)([^/]*)(?:\/([A-G][#b]?))?$/.exec(sym);
    if (!m || !Object.prototype.hasOwnProperty.call(QUALITY, m[2]))
      throw new Bad(`'${sym}' is not a chord this knows (it knows: ${Object.keys(QUALITY).map(q => q || "major").join(" ")})`);
    const rootPc = pcOf(m[1]), tones = QUALITY[m[2]];
    let best = null;
    for (let turn = 0; turn < tones.length; turn++) {
      const ns = [];
      let at = low;
      for (const t of tones.slice(turn).concat(tones.slice(0, turn))) {
        const n = at + ((((rootPc + t - at) % 12) + 12) % 12);
        ns.push(n);
        at = n + 1;
      }
      const score = Math.abs((ns[0] + ns[ns.length - 1]) / 2 - (low + 6));
      if (best === null || score < best[0]) best = [score, ns];
    }
    const b = m[3] ? pcOf(m[3]) : rootPc;
    return [33 + ((((b - 33) % 12) + 12) % 12), best[1]];
  }

  /* 'A4:6 Bb4:2 -:8 | ...' -> [[at, note, len, vel]], and how many bars */
  function notes(text, steps, what) {
    const out = [], bars = text.split("|");
    if (bars.length && !bars[bars.length - 1].trim()) bars.pop();
    let base = 0;
    bars.forEach((b, bi) => {
      let at = 0;
      for (const tok of words(b)) {
        const m = /^(?:([A-G][#b]?)(-?\d)|-):(\d+)(?:@([1-9]))?$/.exec(tok);
        if (!m) throw new Bad(`${what}, bar ${bi + 1}: '${tok}' is not NOTE:STEPS (as A4:6, Bb4:2@7, or -:4 for a rest)`);
        const ln = parseInt(m[3], 10);
        if (m[1]) {
          const n = pcOf(m[1]) + 12 * (parseInt(m[2], 10) + 1);
          if (!(n >= 21 && n <= 108) || !(ln >= 1 && ln <= 255)) throw new Bad(`${what}, bar ${bi + 1}: '${tok}' is out of range`);
          out.push([base + at, n, ln, parseInt(m[4] || "6", 10)]);
        }
        at += ln;
      }
      if (at === 0 || at % steps) throw new Bad(`${what}, bar ${bi + 1} is ${at} steps long, not ${steps}` + (at < steps ? "" : ` or a multiple of ${steps}`));
      base += at;
    });
    return [out, base / steps];
  }

  const whole = s => { if (!/^[+-]?\d+$/.test(s)) throw new Bad(`'${s}' is not a whole number`); return parseInt(s, 10); };
  const number = s => { const v = Number(s); if (s === "" || !isFinite(v)) throw new Bad(`'${s}' is not a number`); return v; };

  function parse(text) {
    const t = { name: null, credit: "", bar: 16, tempo: 76.0, swing: 58.0, kit: "sticks", keys: "piano", voice: 52, loop: null,
                swing8: 0, record: null, shot: "tree", drums: 0.0, bass: "pluck", lead: "keys", weather: "none", lights: [], beats: new Map(), sections: [] };
    let cur = null;
    text.split(/\r?\n/).forEach((raw, i) => {
      const line = /^\s*#/.test(raw) ? "" : (raw + "\n").replace(/\s#\s.*\n?$/, "").replace(/\s+$/, "");
      if (!line.trim()) return;
      try {
        const body = line.trim(), sp = body.indexOf(" ");
        const key = sp < 0 ? body : body.slice(0, sp), rest = sp < 0 ? "" : body.slice(sp + 1).trim();
        if (!/^\s/.test(line)) {
          cur = null;
          if (["name", "credit", "kit", "keys", "loop", "shot", "bass", "lead", "weather"].includes(key)) t[key] = rest;
          else if (key === "light") {                       /* "light FFD26A flicker": a colour of the cover, and how it changes */
            const w = rest.split(/\s+/);
            if (w.length !== 2 || !/^[0-9A-Fa-f]{6}$/.test(w[0]) || !LIGHTS.includes(w[1]))
              throw new Bad("light is a colour of the cover (six figures, as FFD26A), then " + LIGHTS.slice(0, -1).join(", ") + " or " + LIGHTS[LIGHTS.length - 1]);
            t.lights.push([w[0].toUpperCase(), w[1]]);
          }
          else if (key === "bar" || key === "voice") t[key] = whole(rest);
          else if (key === "tempo" || key === "drums") t[key] = number(rest);
          else if (key === "record") throw new Bad("a track that is a recording cannot be made into a record here");
          else if (key === "swing") {
            const w = words(rest);
            t.swing = number(w[0] === undefined ? "" : w[0]);
            if (w.length > 1) {
              if (w[1] !== "eighths" && w[1] !== "sixteenths") throw new Bad("swing is a number, then 'eighths' or 'sixteenths' if you say which");
              t.swing8 = w[1] === "eighths" ? 1 : 0;
            }
          } else if (key === "beat") { cur = { _kind: "beat" }; t.beats.set(rest, cur); }
          else if (key === "section") {
            const w = words(rest);
            if (!w.length) throw new Bad("a section needs a name");
            cur = { _kind: "section", name: w[0], beat: null, parts: 63, chords: "", tune: "", bells: "", arp: "" };
            let k = 1;
            while (k < w.length) {
              if (w[k] === "like") {
                const src = t.sections.find(s => s.name === w[k + 1]);
                if (!src) throw new Bad(`section '${w[k + 1]}' is not written yet`);
                for (const f of ["beat", "parts", "chords", "tune", "bells", "arp"]) cur[f] = src[f];
                k += 2;
              } else if (w[k] === "beat") {
                if (w[k + 1] === undefined) throw new Bad("'beat' with no name after it");
                cur.beat = w[k + 1]; k += 2;
              } else if (w[k] === "parts") {
                cur.parts = 0; k++;
                while (k < w.length && Object.prototype.hasOwnProperty.call(PARTS, w[k])) cur.parts |= PARTS[w[k++]];
              } else throw new Bad(`'${w[k]}' is not 'like', 'beat' or 'parts'`);
            }
            t.sections.push(cur);
          } else throw new Bad(`'${key}' is not a setting, 'beat' or 'section'`);
        } else if (cur === null) throw new Bad("an indented line outside a beat or a section");
        else if (cur._kind === "beat") {
          if (!Object.prototype.hasOwnProperty.call(PATTERN, key)) throw new Bad(`'${key}' is not a beat's line (${LINES.join(" ")})`);
          cur[key] = rest;
        } else {
          if (!["chords", "tune", "bells", "arp"].includes(key)) throw new Bad(`'${key}' is not a section's line (chords, tune, bells, arp)`);
          if (!cur["_own_" + key]) { cur[key] = ""; cur["_own_" + key] = 1; }      /* a copied section's line is replaced, not added to */
          cur[key] += (cur[key].trim() && !cur[key].replace(/\s+$/, "").endsWith("|") ? " | " : " ") + rest;   /* a new line is a new bar */
        }
      } catch (e) {
        if (!(e instanceof Bad)) throw e;
        const b = new Bad(`line ${i + 1}: ${e.message}`); b.line = i + 1; throw b;
      }
    });
    return t;
  }

  /* -> { t, beats (their names, in order), secs: [{ s, bars, ch, tune, bell, arp }], loop } or throws Bad */
  function build(text) {
    const t = parse(text), steps = t.bar;
    if (!t.name) throw new Bad("no name");
    if (steps !== 12 && steps !== 16 && steps !== 20) throw new Bad("bar must be 16 (four beats), 12 (two beats of three) or 20 (five beats)");
    if (!KITS.includes(t.kit) || !KEYS.includes(t.keys)) throw new Bad("kit is " + KITS.join(", ") + "; keys is " + KEYS.join(", "));
    if (!BASS.includes(t.bass) || !LEAD.includes(t.lead)) throw new Bad("bass is " + BASS.join(" or ") + "; lead is " + LEAD.join(", "));
    if (!(t.drums >= -24.0 && t.drums <= 6.0)) throw new Bad("drums is how loud the drums are, in dB: -24 to 6 (0 if left out)");
    if (!WEATHER.includes(t.weather)) throw new Bad("weather is one of: " + WEATHER.join(", "));
    if (t.lights.length > 4) throw new Bad("a cover has four lights at most");
    if (!SHOTS.includes(t.shot)) throw new Bad("shot is one of: " + SHOTS.join(", "));
    if (!(t.tempo >= 40 && t.tempo <= 200) || !(t.swing >= 50 && t.swing <= 70)) throw new Bad("tempo is 40..200, swing 50..70");
    if (t.swing8 && steps === 12) throw new Bad("the eighths swing only in a bar of 16 or 20");
    if (!t.beats.size || !t.sections.length) throw new Bad("a track needs a beat and a section");
    const beats = Array.from(t.beats.keys());
    for (const [name, b] of t.beats)
      for (const k of Object.keys(PATTERN)) {
        if (b[k] === undefined) b[k] = ".".repeat(steps);
        const p = b[k], ok = PATTERN[k] + ".";
        if (p.length !== steps || Array.from(p).some(c => !ok.includes(c))) throw new Bad(`beat ${name}: ${k} '${p}' must be ${steps} of '${PATTERN[k]}' or '.'`);
      }
    const secs = [];
    for (const s of t.sections) {
      const what = `section ${s.name}`;
      if (s.beat === null) s.beat = beats[0];
      if (!t.beats.has(s.beat)) throw new Bad(`${what}: no beat called '${s.beat}'`);
      const ch = [], bars = s.chords.split("|").map(words);
      let last = null;
      if (bars.length && !bars[bars.length - 1].length) bars.pop();
      bars.forEach((b, bi) => {
        if (b.length !== 1 && b.length !== 2) throw new Bad(`${what}, bar ${bi + 1}: one chord or two, not ${b.length}`);
        for (const sym of (b.length === 2 ? b : [b[0], b[0]])) {
          if (sym === "%") { if (last === null) throw new Bad(`${what}: '%' with no chord before it`); }
          else last = chord(sym, t.voice);
          ch.push(last);
        }
      });
      if (!(bars.length >= 1 && bars.length <= 64)) throw new Bad(`${what}: ${bars.length} bars of chords (1..64)`);
      const [tune, tb] = notes(s.tune, steps, what + " tune"), [bell, bb] = notes(s.bells, steps, what + " bells"), [arp, ab] = notes(s.arp, steps, what + " arp");
      if (Math.max(tb, bb, ab) > bars.length) throw new Bad(`${what}: ${Math.max(tb, bb, ab)} bars of notes over ${bars.length} bars of chords`);
      secs.push({ s, bars: bars.length, ch, tune, bell, arp });
    }
    let loop = 0;
    if (t.loop) {
      loop = t.sections.findIndex(s => s.name === t.loop);
      if (loop < 0) throw new Bad(`loop: no section called '${t.loop}'`);
    }
    return { t, beats, secs, loop };
  }

  let table;
  function crc32(b) {
    if (!table) {
      table = new Uint32Array(256);
      for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; table[n] = c >>> 0; }
    }
    let c = 0xFFFFFFFF;
    for (let i = 0; i < b.length; i++) c = table[(c ^ b[i]) & 255] ^ (c >>> 8);
    return (c ^ 0xFFFFFFFF) >>> 0;
  }

  /* a built track as a record's file (core/lf_rec.h); cover: its 3232 bytes as the record keeps them, or nothing.
     Refuses what an FM-1 would refuse (core/lf_rec.c), so a record made here is one that plays. */
  /* what moves on a cover, as the record keeps it after the cover (core/lf_rec.h); nothing if nothing does */
  function fxOf(t, cover) {
    if (!cover || (t.weather === "none" && !t.lights.length)) return [];
    const used = new Set();
    for (let i = 32; i < cover.length; i++) { used.add(cover[i] >> 4); used.add(cover[i] & 15); }
    const idx = Array.from(used).sort((a, b) => a - b), pal = i => cover[2 * i] | cover[2 * i + 1] << 8;
    const out = [0x46, 0x58, WEATHER.indexOf(t.weather), t.lights.length];
    for (const [hexa, how] of t.lights) {
      const r = parseInt(hexa.slice(0, 2), 16), g = parseInt(hexa.slice(2, 4), 16), b = parseInt(hexa.slice(4, 6), 16);
      const v = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3, at = idx.find(i => pal(i) === v);
      if (at === undefined) {
        const h2 = x => x.toString(16).toUpperCase().padStart(2, "0");
        const have = idx.map(i => h2(Math.floor((pal(i) >> 11) * 255 / 31)) + h2(Math.floor((pal(i) >> 5 & 63) * 255 / 63)) + h2(Math.floor((pal(i) & 31) * 255 / 31))).join(" ");
        throw new Bad(`${t.name}: light ${hexa}: the cover has no such colour (it has: ${have})`);
      }
      out.push(at, LIGHTS.indexOf(how) + 1);
    }
    return out;
  }

  function pack(built, cover) {
    const { t, beats, secs, loop } = built, steps = t.bar, body = new Array(44).fill(0);
    const ascii = (s, what, lo, hi) => {
      if (s.length < lo || s.length > hi) throw new Bad(`the ${what} is ${s.length} letters long: ${lo ? lo + " to " : "up to "}${hi}`);
      return Array.from(s).map(c => { const v = c.charCodeAt(0); if (v < 0x20 || v > 0x7E) throw new Bad(`the ${what} has '${c}' in it, which the FM-1's screen cannot show`); return v; }).concat([0]);
    };
    if (secs.length > SECS) throw new Bad(`${secs.length} sections: a record holds ${SECS}`);
    if (beats.length > BEATS) throw new Bad(`${beats.length} beats: a record holds ${BEATS}`);
    const smooth = !!cover && cover[0] === 0xFF && cover[1] === 0xD8;       /* a JPEG: a smooth cover */
    if (cover && !smooth && cover.length !== COVER) throw new Bad("that cover is not a record's cover");
    const put = (b, even) => { if (even && body.length & 1) body.push(0); const at = body.length; for (const x of b) body.push(x); return at; };
    const u16 = v => [v & 255, v >> 8 & 255];
    const name = put(ascii(t.name, "name", 1, NAME)), credit = put(ascii(t.credit, "credit", 0, 2 * NAME));
    const pats = new Map();
    const pat = x => { if (!pats.has(x)) pats.set(x, put(ascii(x, "pattern", steps, steps))); return pats.get(x); };
    const btab = [];
    for (const b of beats) for (const k of LINES) btab.push(...u16(pat(t.beats.get(b)[k])));
    const stab = [];
    for (const { s, bars, ch, tune, bell, arp } of secs) {
      const c = put(ch.flatMap(([r, ns]) => [r].concat(ns.concat([0, 0, 0, 0]).slice(0, 4))));
      const where = [];
      for (const arr of [tune, bell, arp]) {
        if (arr.length > 2048) throw new Bad(`section ${s.name}: ${arr.length} notes in a line (2048 at most)`);
        where.push(arr.length ? put(arr.flatMap(([a, n, l, v]) => [...u16(a), n, l, v, 0]), true) : 0, arr.length);
      }
      stab.push(bars, beats.indexOf(s.beat), s.parts, 0, ...u16(c), ...where.flatMap(u16), 0, 0);
    }
    const bAt = put(btab, true), sAt = put(stab, true), cAt = cover ? put(smooth ? [0x4A, 0x50, ...u16(cover.length), ...cover] : cover, true) : 0;
    if (smooth && t.lights.length) throw new Bad("lights need the 16 colours, and this cover is a smooth one");
    put(smooth ? (t.weather === "none" ? [] : [0x46, 0x58, WEATHER.indexOf(t.weather), 0]) : fxOf(t, cover), smooth && t.weather !== "none");                                               /* straight after the cover */
    if (t.shot === "cover" && !cover) throw new Bad("shot cover, and no cover");
    if (body.length > MAX) throw new Bad(`${body.length} bytes as a record: ${MAX} is the most`);
    const out = Uint8Array.from(body), v = new DataView(out.buffer);
    out.set([steps, KITS.indexOf(t.kit), KEYS.indexOf(t.keys), secs.length, loop, t.swing8, beats.length, SHOTS.indexOf(t.shot)], 12);
    v.setFloat32(20, parseFloat(t.tempo.toFixed(4)), true);            /* the same figures the Python has */
    v.setFloat32(24, parseFloat((t.swing / 100).toFixed(3)), true);
    v.setFloat32(28, parseFloat(Math.pow(10, t.drums / 20).toFixed(4)), true);
    [name, credit, bAt, sAt, cAt].forEach((x, i) => v.setUint16(32 + 2 * i, x, true));
    out[42] = BASS.indexOf(t.bass); out[43] = LEAD.indexOf(t.lead);
    out.set([0x4C, 0x46, 0x52, 0x31], 0);
    v.setUint16(4, out.length, true); v.setUint16(6, smooth ? 2 : 1, true);
    v.setUint32(8, crc32(out.subarray(12)), true);
    return out;
  }

  /* the text made into a record, and what to say of it: { rec, name, bars, secs (once through), sections, loop } */
  function make(text, cover) {
    const b = build(text), rec = pack(b, cover), bars = b.secs.reduce((n, s) => n + s.bars, 0);
    return { rec, name: b.t.name, bars, secs: bars * (b.t.bar === 16 ? 4 : b.t.bar === 20 ? 5 : 2) * 60 / b.t.tempo, sections: b.secs.length, loop: b.secs[b.loop].s.name,
             new_sounds: KEYS.indexOf(b.t.keys) > 3 || b.t.bass !== "pluck" || b.t.lead !== "keys" || b.t.bar === 20 || KITS.indexOf(b.t.kit) > 1 };
  }

  const api = { Bad, QUALITY, KEYS, BASS, LEAD, KITS, PATTERN, LINES, MAX, SECS, BEATS, NAME, chord, parse, build, pack, make };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.LofmTrack = api;
})(typeof self !== "undefined" ? self : this);
