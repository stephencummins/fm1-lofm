/* Lo-FM's covers, moving on a page as they move on the FM-1's screen: the lights and the weather of core/lf_scene.c,
   read from the record's own file (core/lf_rec.h: the "FX" block after the cover). Drawn on a clear 240 x 240 canvas
   that lies over the cover's picture: a light is its colour's cells lifted towards white or black, the weather is
   where the time puts it. No page in here. Needs crate.js (LofmCrate.read). */
(function (root) {
  "use strict";
  var W = 240, RAIN = [0xa8, 0xc4, 0xe0], PALE = [0xf2, 0xe8, 0xc8], SMOKE = [0xa4, 0x9c, 0xb4], MOTE = [0xff, 0xf0, 0xc0], WHITE = [255, 255, 255];
  function hash(x) { x >>>= 0; x ^= x >>> 16; x = Math.imul(x, 0x7feb352d) >>> 0; x ^= x >>> 15; x = Math.imul(x, 0x846ca68b) >>> 0; x ^= x >>> 16; return x >>> 0; }
  function hf(x) { return (hash(x) >>> 8) / 16777216; }
  function sn(turns) { return Math.sin(2 * Math.PI * turns); }
  function mul(k, add) { return (Math.imul(k, 2654435761) + add) >>> 0; }

  /* what moves on a record's cover; null: nothing does (or it is no record, or has no cover) */
  function read(rec) {
    var r = root.LofmCrate.read(rec);
    if (!r || !r.cover) return null;
    var o = r.cover, f = o + 3232;
    if (f + 4 > rec.length || rec[f] !== 0x46 || rec[f + 1] !== 0x58 || rec[f + 2] > 5 || rec[f + 3] > 4 || f + 4 + 2 * rec[f + 3] > rec.length) return null;
    var idx = new Uint8Array(6400), kind = new Uint8Array(16), i, k, lit = [];
    for (i = 0; i < 6400; i++) { var b = rec[o + 32 + (i >> 1)]; idx[i] = i & 1 ? b & 15 : b >> 4; }
    for (k = 0; k < rec[f + 3]; k++) kind[rec[f + 4 + 2 * k] & 15] = rec[f + 5 + 2 * k];
    for (i = 0; i < 6400; i++) {
      var c = idx[i], how = kind[c];
      if (!how) continue;
      if (how === 2) {                                           // a twinkle: only a dot by itself
        var x = i % 80, y = (i - x) / 80;
        if ((x > 0 && idx[i - 1] === c) || (x < 79 && idx[i + 1] === c) || (y > 0 && idx[i - 80] === c) || (y < 79 && idx[i + 80] === c)) continue;
      }
      lit.push(i);
    }
    if (!rec[f + 2] && !lit.length) return null;
    return { weather: rec[f + 2], idx: idx, kind: kind, lit: lit, bpm: r.bpm, beats: r.steps === 12 ? 2 : r.steps === 20 ? 5 : 4 };
  }

  /* one picture of it at time t (seconds) and beat, into the 2d context of a 240 x 240 canvas */
  function draw(ctx, F, t, beat, dust) {
    var im = ctx.createImageData(W, W), px = im.data;
    function dab(x, y, col, n) {                                 // towards col by n sixteenths, over what is there
      if (n <= 0 || x < 0 || x >= W || y < 0 || y >= W) return;
      var p = 4 * (y * W + x), a1 = (n > 16 ? 16 : n) / 16, a0 = px[p + 3] / 255, a = a1 + a0 * (1 - a1);
      for (var q = 0; q < 3; q++) px[p + q] = (col[q] * a1 + px[p + q] * a0 * (1 - a1)) / a;
      px[p + 3] = 255 * a;
    }
    var into = beat - Math.floor(beat), on = (1 - into) * (1 - into), amt = new Float32Array(16), i, k;
    for (i = 0; i < 16; i++) {
      if (F.kind[i] === 1) { var a = hf(i * 977 + Math.floor(t * 9)), b = hf(i * 131 + Math.floor(t * 2.3)); amt[i] = a < 0.09 ? -0.14 - 0.2 * b : 0.07 * sn(t * 0.7 + i * 0.3); }
      else if (F.kind[i] === 3) amt[i] = -0.14 + 0.55 * 0.7 * on;
      else if (F.kind[i] === 4) amt[i] = 0.3 * sn(t * 0.16 + i * 0.21);
    }
    for (k = 0; k < F.lit.length; k++) {
      var cell = F.lit[k], c = F.idx[cell], v = amt[c];
      if (F.kind[c] === 2) {
        var h = hash(Math.imul(cell, 2654435761)), s = sn(t / (1.6 + 3 * (h >>> 24) / 256) + (h & 255) / 256);
        v = s > 0.5 ? s - 0.5 : s < -0.2 ? 0.9 * (s + 0.2) : 0;
      }
      var n = Math.trunc(v * 16);
      if (!n) continue;
      var x0 = 3 * (cell % 80), y0 = 3 * Math.floor(cell / 80), col = n > 0 ? 255 : 0, al = 255 * Math.min(Math.abs(n), 16) / 16;
      for (var q = 0; q < 9; q++) { var p = 4 * ((y0 + (q / 3 | 0)) * W + x0 + q % 3); px[p] = px[p + 1] = px[p + 2] = col; px[p + 3] = al; }
    }
    var much = 0.45 + 1.6 * dust, cnt, hh, at, turn, x, y, r, dy, dx, w;
    if (F.weather === 1) {
      for (k = 0, cnt = Math.trunc(26 * much); k < cnt; k++) {
        hh = hash(mul(k, 17)); at = t * (150 + (hh >>> 9 & 127)) + (hh >>> 20 & 255) * 1.2;
        var len = 9 + (hh >>> 17 & 7); turn = Math.trunc(at / 285); var head = Math.trunc(at - 285 * turn) - 15;
        x = hash(Math.imul(k, 7919) + turn) % 290 - 10;
        for (y = head - len; y <= head; y++) dab(x - (y >> 3), y, RAIN, y > head - 3 ? 9 : 5);
      }
    } else if (F.weather === 2) {
      for (k = 0, cnt = Math.trunc(22 * much); k < cnt; k++) {
        hh = hash(mul(k, 29)); at = t * (14 + (hh >>> 9 & 31) * 0.8) + (hh >>> 20 & 255);
        turn = Math.trunc(at / 250); y = Math.trunc(at - 250 * turn) - 5; var big = (hh >>> 5 & 3) === 0;
        x = hash(Math.imul(k, 7919) + turn) % 240 + Math.trunc(6 * sn(t * 0.13 + k * 0.37));
        for (var f = 0; f < (big ? 9 : 4); f++) dab(x + f % (big ? 3 : 2), y + (f / (big ? 3 : 2) | 0), WHITE, big ? 13 : 10);
      }
    } else if (F.weather === 3) {
      for (k = 0, cnt = Math.trunc(12 * much); k < cnt; k++) {
        hh = hash(mul(k, 43)); at = t * (18 + (hh >>> 9 & 31) * 0.9) + (hh >>> 20 & 255);
        turn = Math.trunc(at / 256); y = 248 - Math.trunc(at - 256 * turn); r = 2 + (hh >>> 5 & 1);
        x = hash(Math.imul(k, 7919) + turn) % 240 + Math.trunc(3 * sn(t * 0.4 + k * 0.61));
        for (dy = -r; dy <= r; dy++) {
          w = Math.trunc(Math.sqrt(r * r - dy * dy) + 0.5);
          if (dy === -r || dy === r) for (dx = -w; dx <= w; dx++) dab(x + dx, y + dy, PALE, 8);
          else { dab(x - w, y + dy, PALE, 8); dab(x + w, y + dy, PALE, 8); }
        }
        dab(x - 1, y - 1, WHITE, 12);
      }
    } else if (F.weather === 4) {
      for (k = 0, cnt = 4 + Math.trunc(3 * much); k < cnt; k++) {
        hh = hash(mul(k, 59)); at = t * (7 + (hh >>> 9 & 7)) + (hh >>> 20 & 255) * 1.3; turn = Math.trunc(at / 300);
        var up = at - 300 * turn, rr = 12 + up * 0.06, fade = up < 40 ? up / 40 : up > 200 ? (300 - up) / 100 : 1, ri = Math.trunc(rr);
        y = 262 - Math.trunc(up);
        x = hash(Math.imul(k, 7919) + turn) % 240 + Math.trunc(14 * sn(t * 0.05 + k * 0.41));
        for (dy = -ri; dy <= ri; dy++) for (dx = -ri; dx <= ri; dx++) {
          var d = (dx * dx + dy * dy) / (rr * rr);
          if (d < 1) dab(x + dx, y + dy, SMOKE, Math.trunc(5 * fade * (1 - d) * (1 - d)));
        }
      }
    } else if (F.weather === 5) {
      for (k = 0, cnt = Math.trunc(9 * much); k < cnt; k++) {
        hh = hash(mul(k, 71));
        var lit = sn(t * (0.11 + (hh >>> 9 & 15) * 0.01) + (hh >>> 14 & 255) / 256);
        if (lit <= 0) continue;
        x = hh % 200 + 20 + Math.trunc(26 * sn(t * 0.031 + (hh >>> 22 & 255) / 256));
        y = (hh >>> 8) % 170 + 30 + Math.trunc(18 * sn(t * 0.043 + k * 0.29));
        var m = Math.trunc(13 * lit), m3 = Math.trunc(m / 3);
        dab(x, y, MOTE, m); dab(x + 1, y, MOTE, m); dab(x, y + 1, MOTE, m); dab(x + 1, y + 1, MOTE, m);
        dab(x - 1, y, MOTE, m3); dab(x + 2, y + 1, MOTE, m3); dab(x, y - 1, MOTE, m3); dab(x + 1, y + 2, MOTE, m3);
      }
    }
    ctx.putImageData(im, 0, 0);
  }
  var api = { read: read, draw: draw };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.LofmAlive = api;
})(typeof self !== "undefined" ? self : this);
