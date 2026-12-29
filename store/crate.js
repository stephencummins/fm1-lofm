/* SPDX-License-Identifier: GPL-3.0-only */
/* Lo-FM's record store, the page's side of the crate (app/crate.c; tools/crate.py is its reference): a record's file
   read, its cover drawn, and the SysEx frames that put records in an FM-1's 32 slots. No page in here: the store's
   page and the tests (store/test) both use it. */
(function (root) {
  "use strict";
  const HEAD = [0xF0, 0x7D, 0x4C, 0x52], CHUNK = 448, SLOTS = 32, MAX = 8192;
  const n2 = v => [v >> 7 & 0x7F, v & 0x7F];
  const n5 = v => [v >>> 28 & 0x7F, v >>> 21 & 0x7F, v >>> 14 & 0x7F, v >>> 7 & 0x7F, v & 0x7F];
  const un2 = (b, i) => b[i] << 7 | b[i + 1];
  const un5 = (b, i) => ((b[i] << 28 | b[i + 1] << 21 | b[i + 2] << 14 | b[i + 3] << 7 | b[i + 4]) >>> 0);
  const frame = (cmd, ...body) => Uint8Array.from([...HEAD, cmd, ...body.flat(), 0xF7]);

  /* eight bytes for every seven: the first of each eight holds the others' top bits */
  function eightForSeven(raw) {
    const out = [];
    for (let i = 0; i < raw.length; i += 7) {
      const g = raw.subarray(i, i + 7);
      let top = 0;
      g.forEach((b, k) => { top |= (b >> 7) << k; });
      out.push(top);
      g.forEach(b => out.push(b & 0x7F));
    }
    return out;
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

  /* what a record's file says of itself (core/lf_rec.h); null: not a record's file */
  function read(rec) {
    if (!(rec instanceof Uint8Array) || rec.length < 44 || rec.length > MAX) return null;
    const v = new DataView(rec.buffer, rec.byteOffset, rec.byteLength);
    if (v.getUint32(0, true) !== 0x3152464C || v.getUint16(4, true) !== rec.length || (v.getUint16(6, true) !== 1 && v.getUint16(6, true) !== 2)) return null;
    const crc = v.getUint32(8, true);
    if (crc32(rec.subarray(12)) !== crc) return null;
    const str = at => { let s = ""; for (let i = at; i < rec.length && rec[i]; i++) s += String.fromCharCode(rec[i]); return s; };
    const cover = v.getUint16(40, true);
    let pic = 0, picLen = 0;                                       // version 2: a smooth cover, a JPEG of 200 x 200
    if (v.getUint16(6, true) === 2) {
      if (cover < 44 || cover + 4 > rec.length || rec[cover] !== 0x4A || rec[cover + 1] !== 0x50) return null;
      pic = cover + 4; picLen = v.getUint16(cover + 2, true);
      if (pic + picLen > rec.length) return null;
    }
    return { len: rec.length, crc, steps: rec[12], kit: rec[13], keys: rec[14], bpm: v.getFloat32(20, true),
             bass: rec[42], lead: rec[43],
             name: str(v.getUint16(32, true)), credit: str(v.getUint16(34, true)), cover: !pic && cover && cover + 3232 <= rec.length ? cover : 0, pic, picLen };
  }

  /* the cover as the FM-1's screen shows it: 80 x 80, as RGBA bytes; null: the record has none, or a smooth one (picture) */
  function cover(rec) {
    const r = read(rec);
    if (!r || !r.cover) return null;
    const px = new Uint8ClampedArray(80 * 80 * 4), o = r.cover;
    for (let i = 0; i < 6400; i++) {
      const b = rec[o + 32 + (i >> 1)], k = i & 1 ? b & 15 : b >> 4, c = rec[o + 2 * k] | rec[o + 2 * k + 1] << 8;
      px[4 * i] = (c >> 11) * 255 / 31; px[4 * i + 1] = (c >> 5 & 63) * 255 / 63; px[4 * i + 2] = (c & 31) * 255 / 31; px[4 * i + 3] = 255;
    }
    return px;
  }

  /* a smooth cover: the JPEG's bytes; null: the record has none */
  function picture(rec) {
    const r = read(rec);
    return r && r.pic ? rec.subarray(r.pic, r.pic + r.picLen) : null;
  }

  const frames = {
    open: () => frame(0x01),
    dir: slot => frame(0x02, slot),
    begin: (slot, rec) => frame(0x03, slot, n2(rec.length), n5(read(rec).crc)),
    data: (slot, rec, off) => frame(0x04, slot, n2(off), eightForSeven(rec.subarray(off, off + CHUNK))),
    end: slot => frame(0x05, slot),
    clear: slot => frame(0x06, slot),
    close: () => frame(0x07),
    who: () => frame(0x08),
  };

  class StoreError extends Error { constructor(why, text) { super(text); this.why = why; } }
  const pause = ms => new Promise(r => setTimeout(r, ms));

  /* link.ask(frame, ms) sends a frame and gives the FM-1's answer, a whole frame (F0 .. F7), or throws */
  async function ask(link, f, cmd, ms) {
    const a = await link.ask(f, ms || 1500);
    if (!a || a.length < 6 || a[1] !== 0x7D || a[2] !== 0x4C || a[3] !== 0x52 || a[4] !== cmd)
      throw new StoreError("answer", "The FM-1 answered with something else.");
    return a.subarray(5, a.length - 1);
  }
  /* a write that waits its turn: the FM-1 says 5 until the needle is up */
  async function when(link, f, cmd, ms) {
    for (let n = 0; ; n++) {
      const a = await ask(link, f, cmd, ms);
      if (a[1] !== 5) return a;
      if (n >= 40) throw new StoreError("busy", "The FM-1 did not lift its needle.");
      await pause(link.wait === undefined ? 50 : link.wait);
    }
  }

  /* which firmware the FM-1 runs: { version, slots, build, name }, build as the eight hex digits the build prints
     (00000000: it has none); null from a Lo-FM older than the question, which says nothing. The store is not opened. */
  async function who(link, ms) {
    let a;
    try { a = await ask(link, frames.who(), 0x48, ms || 400); }
    catch (e) { if (e instanceof StoreError && e.why === "quiet") return null; throw e; }
    if (a.length < 7) throw new StoreError("answer", "The FM-1 answered with something else.");
    return { version: a[0], slots: a[1], build: un5(a, 2).toString(16).toUpperCase().padStart(8, "0"), name: String.fromCharCode(...a.subarray(7)) };
  }

  /* what each slot holds: [{ slot, crc, len, name } | null] */
  async function dir(link, slots) {
    const out = [];
    for (let s = 0; s < (slots || SLOTS); s++) {
      const a = await ask(link, frames.dir(s), 0x42);
      out.push(a[1] ? { slot: s, crc: un5(a, 2), len: un2(a, 7), name: String.fromCharCode(...a.subarray(9)) } : null);
    }
    return out;
  }

  /* the FM-1's crate made to hold `wanted` (records' files, in playing order) and nothing else.
     said({ slot, of, sent, total, did }) after each step; gives how many the FM-1 counts when it closes. */
  async function put(link, wanted, said) {
    const say = said || (() => {});
    if (wanted.length > SLOTS) throw new StoreError("many", `An FM-1 holds ${SLOTS} records.`);
    wanted.forEach(r => { if (!read(r)) throw new StoreError("file", "That is not a record's file."); });
    let a;
    try { a = await ask(link, frames.open(), 0x41); }
    catch (e) { throw e instanceof StoreError && e.why !== "answer" ? e : new StoreError("old", "This FM-1 did not answer as a Lo-FM that takes records."); }
    const slots = a[1], total = wanted.reduce((n, r) => n + r.length, 0);
    let sent = 0, failed;
    try {
      if (wanted.length > slots) throw new StoreError("many", `This FM-1 holds ${slots} records.`);
      for (let s = 0; s < slots; s++) {
        const rec = wanted[s];
        if (!rec) {                                           /* past the last record: an empty slot */
          const d = await ask(link, frames.dir(s), 0x42);
          if (d[1]) {
            const c = await when(link, frames.clear(s), 0x46);
            if (c[1]) throw new StoreError("flash", `Slot ${s + 1} would not empty.`);
            say({ slot: s, of: wanted.length, sent, total, did: "emptied" });
          }
          continue;
        }
        const b = await when(link, frames.begin(s, rec), 0x43, 3000);
        if (b[1] === 2) { sent += rec.length; say({ slot: s, of: wanted.length, sent, total, did: "there already" }); continue; }
        if (b[1]) throw new StoreError("flash", `Slot ${s + 1} would not take a record (${b[1]}).`);
        for (let off = 0; off < rec.length; off += CHUNK) {
          const d = await ask(link, frames.data(s, rec, off), 0x44);
          const next = Math.min(off + CHUNK, rec.length);
          if (un2(d, 1) !== next) throw new StoreError("turn", `Slot ${s + 1}: the FM-1 lost its place.`);
          say({ slot: s, of: wanted.length, sent: sent + next, total, did: "sending" });
        }
        const e = await ask(link, frames.end(s), 0x45);
        if (e[1]) throw new StoreError("refused", `Slot ${s + 1}: the FM-1 refused the record (${e[1]}).`);
        sent += rec.length;
        say({ slot: s, of: wanted.length, sent, total, did: "on" });
      }
    } catch (e) { failed = e; }
    let n = -1;
    try { n = (await ask(link, frames.close(), 0x47))[0]; } catch (e) { failed = failed || e; }   /* always closed: the needle is the player's again */
    if (failed) throw failed;
    if (n !== wanted.length) throw new StoreError("count", `The FM-1 counts ${n} records, not ${wanted.length}.`);
    return n;
  }

  /* one record more in the FM-1's crate, the others left as they are (the record maker's way; the store's is put):
     it takes the place of a record of the same name, or else the first empty slot. Gives { slot, replaced }. */
  async function add(link, rec, said) {
    const say = said || (() => {}), me = read(rec);
    if (!me) throw new StoreError("file", "That is not a record's file.");
    let a;
    try { a = await ask(link, frames.open(), 0x41); }
    catch (e) { throw e instanceof StoreError && e.why !== "answer" ? e : new StoreError("old", "This FM-1 did not answer as a Lo-FM that takes records."); }
    let failed, slot = -1, replaced = false, held = 0;
    try {
      const d = await dir(link, a[1]);
      held = d.filter(Boolean).length;
      slot = d.findIndex(x => x && x.name === me.name);
      replaced = slot >= 0;
      if (slot < 0) slot = d.findIndex(x => !x);
      if (slot < 0) throw new StoreError("full", `The FM-1's ${a[1]} slots are all taken. Take a record off in the record store first.`);
      const b = await when(link, frames.begin(slot, rec), 0x43, 3000);
      if (b[1] && b[1] !== 2) throw new StoreError("flash", `Slot ${slot + 1} would not take a record (${b[1]}).`);
      if (!b[1]) {
        for (let off = 0; off < rec.length; off += CHUNK) {
          const x = await ask(link, frames.data(slot, rec, off), 0x44);
          const next = Math.min(off + CHUNK, rec.length);
          if (un2(x, 1) !== next) throw new StoreError("turn", `Slot ${slot + 1}: the FM-1 lost its place.`);
          say({ slot, sent: next, total: rec.length });
        }
        const e = await ask(link, frames.end(slot), 0x45);
        if (e[1]) throw new StoreError("refused", `The FM-1 refused the record (${e[1]}). If it uses the vibraphone, strings, celesta, upright bass, trumpet or saxophone, or is in five, the FM-1 needs a newer Lo-FM; the darbuka, dhol, harmonium or tumbi need Lo-FM 0.5, and the koto, shamisen, kokyu or congas 0.6.`);
      }
    } catch (e) { failed = e; }
    let n = -1;
    try { n = (await ask(link, frames.close(), 0x47))[0]; } catch (e) { failed = failed || e; }
    if (failed) throw failed;
    if (n !== held + (replaced ? 0 : 1)) throw new StoreError("count", `The FM-1 counts ${n} records, not ${held + (replaced ? 0 : 1)}.`);
    return { slot, replaced };
  }

  /* a Web MIDI port pair as a link */
  function midiLink(input, output) {
    let waiting = null;
    input.onmidimessage = m => {
      const d = m.data;
      if (waiting && d[0] === 0xF0 && d[1] === 0x7D && d[2] === 0x4C && d[3] === 0x52) { const w = waiting; waiting = null; clearTimeout(w.t); w.ok(d); }
    };
    return { ask: (f, ms) => new Promise((ok, no) => {
      waiting = { ok, t: setTimeout(() => { waiting = null; no(new StoreError("quiet", "The FM-1 did not answer.")); }, ms) };
      try { output.send(f); } catch (e) { clearTimeout(waiting.t); waiting = null; no(new StoreError("send", "The frame could not be sent.")); }
    }) };
  }

  const api = { SLOTS, CHUNK, MAX, crc32, read, cover, picture, eightForSeven, frames, who, dir, put, add, midiLink, StoreError };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.LofmCrate = api;
})(typeof self !== "undefined" ? self : this);
