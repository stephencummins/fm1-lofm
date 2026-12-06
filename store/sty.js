/* SPDX-License-Identifier: GPL-3.0-only */
/* A Yamaha arranger style file (.sty) read for its beat, and written out as a Lo-FM track's text (tracks/README.md)
   for the record maker. A style is a band that follows the chord held; a record is a finished tune. So only the beat
   crosses: each Main's drums, its bass line and where its chords fall become the record's beats, over starter chords
   that are there to be replaced. The style's own voices, its fills, intros and endings, and any part Lo-FM has no
   player for (toms, cymbal crashes, pads, phrases) are left behind.

   The file is a MIDI file (its sections named by markers: "Main A" ...) and then a CASM section saying how each
   channel follows the chord. Yamaha does not publish the layout; this reads what styles are known to hold: the
   rhythm on channels 9 and 10, the bass on 11, the chords on 12 and 13, all written on C major 7 unless CASM says
   another root. No page in here: the record maker (make.html) and the tests both use it. */
(function (root) {
  "use strict";
  class Bad extends Error {}

  /* General MIDI and XG drum notes -> a beat's line */
  const KICK = [33, 35, 36], SNARE = [38, 39, 40], RIM = [37], HAT = [42], FOOT = [44], OPEN = [46], RIDE = [51, 53, 59],
        SHAKER = [54, 69, 70, 82], SLEIGH = [83];
  const STARTER = ["Cmaj7", "Am7", "Dm7", "G7"];
  const level = v => String(Math.max(1, Math.min(9, Math.round(v / 127 * 9))));

  function midi(b) {
    const str = (at, n) => String.fromCharCode(...b.subarray(at, at + n));
    const u32 = at => (b[at] << 24 | b[at + 1] << 16 | b[at + 2] << 8 | b[at + 3]) >>> 0;
    if (b.length < 22 || str(0, 4) !== "MThd" || u32(4) < 6) throw new Bad("That is not a style file: it does not begin as a MIDI file does.");
    const division = b[12] << 8 | b[13];
    if (division & 0x8000 || !division) throw new Bad("That file keeps its time in a way a style does not.");
    const m = { tpq: division, tempo: 0, sig: null, marks: [], name: "", notes: [], prog: {}, bank: {}, end: 0, roots: {} };
    let at = 8 + u32(4);
    while (at + 8 <= b.length && str(at, 4) === "MTrk") {
      const stop = Math.min(b.length, at + 8 + u32(at + 4));
      let p = at + 8, tick = 0, status = 0;
      const held = {};
      const vlq = () => { let v = 0, c; do { if (p >= stop) throw new Bad("The file is cut short."); c = b[p++]; v = v * 128 + (c & 0x7F); } while (c & 0x80); return v; };
      while (p < stop) {
        tick += vlq();
        let s = b[p];
        if (s === 0xFF) {
          const kind = b[p + 1]; p += 2;
          const n = vlq();
          if (kind === 0x51 && n === 3 && !m.tempo) m.tempo = 60e6 / (b[p] << 16 | b[p + 1] << 8 | b[p + 2]);
          else if (kind === 0x58 && n >= 2 && !m.sig) m.sig = [b[p], 1 << b[p + 1]];
          else if (kind === 0x06) m.marks.push({ tick, text: str(p, n).trim() });
          else if (kind === 0x03 && !m.name) m.name = str(p, n).trim();
          p += n;
        } else if (s === 0xF0 || s === 0xF7) { p++; p += vlq(); }
        else {
          if (s & 0x80) { status = s; p++; } else s = status;
          if (!(s & 0x80)) throw new Bad("The file's notes cannot be read.");
          const ch = s & 15, kind = s & 0xF0, d1 = b[p], d2 = b[p + 1];
          p += kind === 0xC0 || kind === 0xD0 ? 1 : 2;
          const key = ch * 128 + d1;
          if (kind === 0x90 && d2) { held[key] = { tick, ch, note: d1, vel: d2, len: 0 }; m.notes.push(held[key]); }
          else if (kind === 0x80 || kind === 0x90) { if (held[key]) { held[key].len = tick - held[key].tick; delete held[key]; } }
          else if (kind === 0xC0 && !(ch in m.prog)) m.prog[ch] = d1;
          else if (kind === 0xB0 && d1 === 0 && !(ch in m.bank)) m.bank[ch] = d2;
        }
        m.end = Math.max(m.end, tick);
      }
      at = stop;
    }
    /* CASM: for each group of sections, which recorded channel plays as which part of the band (a style keeps its bass
       on any channel it likes, and says here that it is the bass), the root it is written on (C if the file does not
       say), and whether it sounds under a major chord: a style often holds a part twice, once for major and once for
       minor chords, and only one of them is its beat */
    m.segs = [];
    const casm = (from, to, seg) => {
      for (let q = from; q + 8 <= to;) {
        const id = str(q, 4), n = u32(q + 4), body = q + 8;
        if (id === "CASM") casm(body, Math.min(to, body + n), null);
        else if (id === "CSEG") { const g = { secs: null, tabs: [] }; m.segs.push(g); casm(body, Math.min(to, body + n), g); }
        else if (id === "Sdec" && seg) seg.secs = str(body, n).split(",").map(x => x.trim().toLowerCase());
        else if ((id === "Ctab" || id === "Ctb2") && seg && n >= 20 && b[body] < 16 && b[body + 9] < 16) {
          const mute = [13, 14, 15, 16, 17].map(i => b[body + i]);
          seg.tabs.push({ src: b[body], dest: b[body + 9], root: b[body + 18] < 12 ? b[body + 18] : 0, major: !mute.some(x => x) || !!(mute[4] & 1) });
        }
        q = body + n;
      }
    };
    casm(at, b.length, null);
    return m;
  }

  /* where each step of a bar starts, in ticks: the steps go in pairs, the first the longer (as core/lofm.c) */
  function grid(steps, step, swing, eighths) {
    const out = [];
    let at = 0;
    for (let s = 0; s < steps; s++) {
      out.push(at);
      const late = eighths ? s & 2 : s & 1;
      at += 2 * step * (late ? 1 - swing : swing);
    }
    out.push(steps * step);
    return out;
  }
  const nearest = (g, t) => { let k = 0; for (let i = 1; i < g.length; i++) if (Math.abs(g[i] - t) < Math.abs(g[k] - t)) k = i; return k; };

  /* bytes, and the file's name -> { text (a track), name, said: [what was done, in sentences] } */
  function read(bytes, fileName) {
    const m = midi(bytes), said = [];
    const mains = m.marks.map((k, i) => ({ name: k.text, from: k.tick, to: i + 1 < m.marks.length ? m.marks[i + 1].tick : m.end }))
      .filter(k => /^Main [A-D]$/i.test(k.name)).slice(0, 4);
    if (!mains.length) throw new Bad("No Main section in that file: it does not look like a Yamaha style.");
    const sig = m.sig || [4, 4], time = sig[0] + "/" + sig[1];
    const steps = time === "4/4" ? 16 : time === "3/4" || time === "6/8" ? 12 : 0;
    if (!steps) throw new Bad("That style is in " + time + ". Lo-FM plays in 4/4, 3/4 and 6/8.");
    const step = m.tpq / 4, bar = steps * step;
    let tempo = (m.tempo || 100) * (steps === 12 ? 2 / 3 : 1);            /* in a bar of 12 Lo-FM counts dotted quarters */
    if (tempo < 40 || tempo > 200) { said.push("Its tempo is outside what Lo-FM plays, so it is set to the nearest it can."); tempo = Math.max(40, Math.min(200, tempo)); }
    if (time === "3/4") said.push("It is in 3/4: Lo-FM counts that bar as 6/8, so the accents fall as two, not three.");

    const inMain = n => mains.some(k => n.tick >= k.from && n.tick < k.to);
    /* each Main's notes onto the band's own channels, as the file's table says (a file without one is on them already) */
    { const prog = {};
      for (const k of mains) {
        const seg = m.segs.find(g => g.tabs.length && (!g.secs || g.secs.includes(k.name.toLowerCase())));
        if (!seg) { for (const c in m.prog) if (!(c in prog)) prog[c] = m.prog[c]; continue; }
        const by = {};
        for (const t of seg.tabs) { by[t.src] = t; if (t.major) { m.roots[t.dest] = t.root; if (!(t.dest in prog) && t.src in m.prog) prog[t.dest] = m.prog[t.src]; } }
        for (const n of m.notes) if (n.tick >= k.from && n.tick < k.to) { const t = by[n.ch]; n.ch = t && t.major ? t.dest : -1; }
      }
      m.prog = prog; }
    /* the chords are the two chord parts; a style without them (a piano alone, say) plays them on its pad and phrases */
    const chordCh = m.notes.some(n => (n.ch === 11 || n.ch === 12) && inMain(n)) ? [11, 12] : [13, 14, 15];
    const band = n => n.ch === 8 || n.ch === 9 ? "drums" : n.ch === 10 ? "bass" : chordCh.includes(n.ch) ? "keys" : "";
    const used = m.notes.filter(n => band(n) && inMain(n));
    if (!used.length) throw new Bad("That style's Main sections have no rhythm, bass or chords in them.");

    /* the swing: whichever way of dividing the beat puts the notes nearest its steps */
    let best = { swing: 0.5, eighths: 0, err: Infinity }, straight = Infinity;
    const tries = steps === 16 ? [[0.5, 0], [0.58, 0], [0.62, 0], [0.66, 0], [0.58, 1], [0.62, 1], [0.66, 1]] : [[0.5, 0]];
    for (const [swing, eighths] of tries) {
      const g = grid(steps, step, swing, eighths);
      let err = 0;
      for (const n of used) { const k = mains.find(x => n.tick >= x.from && n.tick < x.to), t = (n.tick - k.from) % bar; err += Math.abs(g[nearest(g, t)] - t); }
      if (swing === 0.5) straight = err;
      if (err < best.err && (swing === 0.5 || err < straight * 0.8)) best = { swing, eighths, err };   /* straight unless swung is clearly nearer */
    }
    const g = grid(steps, step, best.swing, best.eighths);

    /* each bar of each Main, as a beat's eight lines */
    const bars = [];
    let lost = 0;
    for (const k of mains) {
      const count = Math.max(1, Math.min(8, Math.round((k.to - k.from) / bar)));
      const here = m.notes.filter(n => n.tick >= k.from && n.tick < k.to);
      const bassRoot = m.roots[10] || 0;
      const lowRoot = Math.min(...here.filter(n => n.ch === 10 && (n.note - bassRoot + 120) % 12 === 0).map(n => n.note), 999);
      for (let i = 0; i < count; i++) {
        const p = {};
        for (const l of ["kick", "snare", "hat", "foot", "shaker", "sleigh", "comp", "bass"]) p[l] = new Array(steps).fill(".");
        const set = (l, s, c, over) => { if (p[l][s] === "." || over(p[l][s])) p[l][s] = c; };
        const louder = c => was => was >= "1" && was <= "9" && c > was;
        for (const n of here) {
          const rel = n.tick - k.from - i * bar;
          if (rel < -step / 2 || rel >= bar) continue;
          let s = nearest(g, Math.max(0, rel));
          if (s === steps) { if (i + 1 < count) continue; s = 0; }     /* just before the bar line: the next bar's first step (the last bar's comes round) */
          else if (rel < 0) continue;
          const c = level(n.vel), what = band(n);
          if (what === "drums") {
            if (KICK.includes(n.note)) set("kick", s, c, louder(c));
            else if (SNARE.includes(n.note)) set("snare", s, c, was => was === "r" || louder(c)(was));
            else if (RIM.includes(n.note)) set("snare", s, "r", () => false);
            else if (OPEN.includes(n.note)) set("hat", s, "o", () => true);
            else if (RIDE.includes(n.note)) set("hat", s, "R", was => was !== "o");
            else if (HAT.includes(n.note)) set("hat", s, c, louder(c));
            else if (FOOT.includes(n.note)) set("foot", s, c, louder(c));
            else if (SHAKER.includes(n.note)) set("shaker", s, c, louder(c));
            else if (SLEIGH.includes(n.note)) set("sleigh", s, c, louder(c));
            else lost++;
          } else if (what === "bass") {
            const deg = (n.note - bassRoot + 120) % 12;
            /* the root, its octave or its fifth; any other note leads to the next chord at the bar's end, and is the root before that */
            set("bass", s, deg === 0 ? (n.note >= lowRoot + 12 ? "o" : "R") : deg === 7 ? "5" : s >= steps - 4 ? "a" : "R", () => false);
          } else if (what === "keys") set("comp", s, c, louder(c));
        }
        bars.push({ main: k.name, key: Object.keys(p).map(l => p[l].join("")).join("|"), p });
      }
    }
    if (lost) said.push("Toms, crashes and other percussion Lo-FM has no player for were left out.");

    /* six beats at most: a bar past that takes the beat most like it */
    const beats = [];
    let squeezed = false;
    for (const b of bars) {
      let i = beats.findIndex(x => x.key === b.key);
      if (i < 0 && beats.length < 6) { beats.push(b); i = beats.length - 1; }
      if (i < 0) {
        squeezed = true;
        const far = x => Array.from(x.key).reduce((n, c, j) => n + (c !== b.key[j]), 0);
        i = beats.reduce((k, x, j) => far(x) < far(beats[k]) ? j : k, 0);
      }
      b.beat = i;
    }
    if (squeezed) said.push("It has more different bars than a record's six beats: the rest take the beat most like them.");

    /* a section for each run of bars on one beat, twelve at most; a Main of one beat is given four bars to hold a turn of chords */
    const sections = [];
    for (const k of mains) {
      const mine = bars.filter(b => b.main === k.name);
      let runs = [];
      for (const b of mine) { const last = runs[runs.length - 1]; if (last && last.beat === b.beat) last.bars++; else runs.push({ beat: b.beat, bars: 1 }); }
      if (runs.length === 1 && runs[0].bars < 4) runs[0].bars = 4;
      let at = 0;
      runs.forEach((r, i) => {
        if (sections.length >= 12) { squeezed = true; return; }
        const chords = Array.from({ length: r.bars }, (_, j) => STARTER[(at + j) % STARTER.length]).join(" | ");
        at += r.bars;
        sections.push({ name: k.name.slice(-1).toLowerCase() + (runs.length > 1 ? i + 1 : ""), beat: r.beat, chords });
      });
    }

    const any = l => beats.some(b => b.p[l].some(c => c !== "."));
    const drums = ["kick", "snare", "hat", "foot", "shaker", "sleigh"].some(any);
    if (!any("comp")) { beats.forEach(b => { b.p.comp[0] = "n"; }); said.push("It has no chord part of its own, so the keys play each new chord once."); }
    const prog = chordCh.map(c => m.prog[c]).find(v => v !== undefined);
    const keys = prog === undefined ? "piano" : prog <= 3 ? "piano" : prog <= 7 ? "ep" : prog === 11 ? "vibes" : prog >= 16 && prog <= 23 ? "organ"
      : prog >= 24 && prog <= 31 ? "guitar" : prog >= 48 && prog <= 51 ? "strings" : "piano";
    const bass = m.prog[10] === 32 ? "upright" : "pluck";
    const kit = (m.prog[9] === 40 || m.prog[8] === 40) ? "brushes" : "sticks";
    let name = String(fileName || m.name || "STYLE").replace(/^.*[\\/]/, "").replace(/\..*$/, "").toUpperCase().replace(/[^A-Z0-9 '&-]+/g, " ").replace(/\s+/g, " ").trim().slice(0, 26).trim() || "STYLE";

    const parts = ["keys"].concat(any("bass") ? ["bass"] : [], drums ? ["drums"] : []).join(" ");
    const o = [
      "# The beat of a style file: " + mains.map(k => k.name).join(", ") + ".",
      "# The chords below are only a start. Write your own, and a tune over them (see \"How a track is written\").",
      "name    " + name,
      "credit  The beat from a style file",
      "bar     " + steps,
      "tempo   " + String(Math.round(tempo * 10) / 10),
      "swing   " + Math.round(best.swing * 100) + (best.eighths ? " eighths" : ""),
      "kit     " + kit,
      "keys    " + keys,
    ];
    if (bass !== "pluck") o.push("bass    " + bass);
    o.push("loop    " + sections[0].name, "");
    beats.forEach((b, i) => {
      o.push("beat b" + (i + 1));
      for (const l of ["kick", "snare", "hat", "foot", "shaker", "sleigh", "comp", "bass"]) if (b.p[l].some(c => c !== ".")) o.push("  " + l.padEnd(6) + " " + b.p[l].join(""));
      if (!Object.keys(b.p).some(l => b.p[l].some(c => c !== "."))) o.push("  kick   " + ".".repeat(steps));
      o.push("");
    });
    for (const s of sections) o.push("section " + s.name + " beat b" + (s.beat + 1) + " parts " + parts, "  chords " + s.chords, "");
    said.unshift("Read " + mains.map(k => k.name).join(", ") + " at " + Math.round(tempo) + " bpm in " + (steps === 16 ? "4/4" : "6/8") +
      (best.swing > 0.5 ? ", with the " + (best.eighths ? "eighths" : "sixteenths") + " swung" : "") + ": " + beats.length + (beats.length === 1 ? " beat" : " beats") + ".");
    said.push("Its intros, fills and endings, its own sounds and its way of following a held chord do not cross: a record is a finished tune.");
    return { text: o.join("\n"), name, said, beats: beats.map(b => b.p), swing: best.swing, eighths: best.eighths, tempo, steps, keys, bass, kit };
  }

  const api = { Bad, read, midi };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.LofmSty = api;
})(typeof self !== "undefined" ? self : this);
