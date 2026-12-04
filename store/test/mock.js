/* SPDX-License-Identifier: GPL-3.0-only */
/* An FM-1's crate as app/crate.c keeps it, for the store's tests: the same frames in, the same answers out.
   store/test/sync_test.js writes what passes between the page's code and this as a script for the simulator, so
   the firmware itself is asked the same and must answer the same. */
"use strict";
const C = require("../crate.js");
const un2 = (b, i) => b[i] << 7 | b[i + 1];
const un5 = (b, i) => ((b[i] << 28 | b[i + 1] << 21 | b[i + 2] << 14 | b[i + 3] << 7 | b[i + 4]) >>> 0);

class MockFM1 {
  constructor(opt = {}) {
    this.slot = Array.from({ length: C.SLOTS }, () => new Uint8Array(C.MAX).fill(0xFF));
    this.has = new Array(C.SLOTS).fill(null);       /* what a slot holds, as C.read gives it */
    this.open = false; this.seen = false; this.busy = opt.busy || 0;   /* busy: answers of 5 before the needle is up */
    this.writing = -1; this.next = 0; this.len = 0;
    this.who = opt.who === undefined ? { build: 0x89ABCDEF, name: "LO-FM DEV" } : opt.who;   /* null: a Lo-FM from before the question */
    this.log = [];                                  /* [{ out, in }]: every frame and its answer */
    this.drop = opt.drop || (() => false);          /* a frame the FM-1 never hears */
    this.wait = 0;
  }
  count() { return this.has.filter(Boolean).length; }
  names() { return this.has.filter(Boolean).map(r => r.name); }
  answer(cmd, ...body) { return Uint8Array.from([0xF0, 0x7D, 0x4C, 0x52, cmd, ...body.flat().map(b => b & 0x7F), 0xF7]); }
  ready() { if (this.open && this.busy > 0) { this.busy--; return false; } this.seen = this.open; return this.seen; }
  hear(f) {
    const p = f.subarray(1, f.length - 1), n = p.length, slot = n > 4 ? p[4] : 0xFF;
    if (n < 4 || p[0] !== 0x7D || p[1] !== 0x4C || p[2] !== 0x52) return null;
    switch (p[3]) {
    case 0x01: this.open = true; this.seen = false; this.writing = -1; return this.answer(0x41, 1, C.SLOTS);
    case 0x02: {
      if (slot >= C.SLOTS) return null;
      const r = this.has[slot];
      return r ? this.answer(0x42, slot, 1, r.crc >>> 28, r.crc >>> 21, r.crc >>> 14, r.crc >>> 7, r.crc, r.len >> 7, r.len, [...r.name].map(c => c.charCodeAt(0)))
               : this.answer(0x42, slot, 0);
    }
    case 0x03: {
      if (slot >= C.SLOTS || n < 12) return null;
      const len = un2(p, 5), crc = un5(p, 7);
      this.writing = -1;
      if (!this.ready()) return this.answer(0x43, slot, 5);
      if (len < 44 || len > C.MAX) return this.answer(0x43, slot, 3);
      if (this.has[slot] && this.has[slot].crc === crc && this.has[slot].len === len) return this.answer(0x43, slot, 2);
      this.has[slot] = null; this.slot[slot].fill(0xFF);
      this.writing = slot; this.next = 0; this.len = len;
      return this.answer(0x43, slot, 0);
    }
    case 0x04: {
      if (slot >= C.SLOTS || n < 8) return null;
      const off = un2(p, 5), raw = [];
      let top = 0;
      for (let i = 7; i < n && raw.length < 560; i++) {
        if ((i - 7) % 8 === 0) top = p[i]; else raw.push(p[i] | (top >> ((i - 7) % 8 - 1) & 1) << 7);
      }
      if (slot !== this.writing || off !== this.next || !raw.length || off + raw.length > this.len) { this.writing = -1; return this.answer(0x44, slot, 0x7F, 0x7F); }
      raw.forEach((b, i) => { this.slot[slot][off + i] &= b; });
      this.next += raw.length;
      return this.answer(0x44, slot, this.next >> 7, this.next);
    }
    case 0x05: {
      if (slot >= C.SLOTS) return null;
      let e = 9;
      if (slot === this.writing && this.next === this.len) {
        const r = C.read(this.slot[slot].subarray(0, this.len));
        e = r ? 0 : 3;
        this.has[slot] = r;
      } else this.has[slot] = null;
      this.writing = -1;
      return this.answer(0x45, slot, e ? 10 + e : 0);
    }
    case 0x06:
      if (slot >= C.SLOTS) return null;
      if (!this.ready()) return this.answer(0x46, slot, 5);
      this.has[slot] = null; this.slot[slot].fill(0, 0, 4);
      return this.answer(0x46, slot, 0);
    case 0x08: {
      const w = this.who;
      return w ? this.answer(0x48, 1, C.SLOTS, w.build >>> 28, w.build >>> 21, w.build >>> 14, w.build >>> 7, w.build, [...w.name].map(c => c.charCodeAt(0))) : null;
    }
    case 0x07: this.open = false; this.seen = false; this.writing = -1; return this.answer(0x47, this.count());
    }
    return null;
  }
  ask(f) {
    if (this.drop(f)) return Promise.reject(new C.StoreError("quiet", "The FM-1 did not answer."));
    const a = this.hear(f);
    this.log.push({ out: f, in: a });
    return a ? Promise.resolve(a) : Promise.reject(new C.StoreError("quiet", "The FM-1 did not answer."));
  }
}
module.exports = { MockFM1 };
