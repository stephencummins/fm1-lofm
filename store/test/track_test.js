/* SPDX-License-Identifier: GPL-3.0-only */
/* The page's track compiler (store/track.js) against the Python one (tools/track.py), record by record:
     node store/test/track_test.js tracks build/records
   Every track's text must come out as the very bytes of its record's file (the cover is taken from that file), and
   a few wrong tracks must be refused with the line that is wrong. */
"use strict";
const fs = require("fs"), path = require("path"), T = require("../track.js");
const [tracks, records] = process.argv.slice(2);
let bad = 0, n = 0;
const check = (ok, what) => { if (!ok) { bad++; console.log("FAIL " + what); } };

for (const f of fs.readdirSync(tracks).filter(f => f.endsWith(".txt")).sort()) {
  const stem = f.slice(0, -4), text = fs.readFileSync(path.join(tracks, f), "utf8");
  const file = path.join(records, stem + ".lfr");
  if (/^record\s/m.test(text) || !fs.existsSync(file)) continue;
  const want = new Uint8Array(fs.readFileSync(file)), at = want[40] | want[41] << 8;
  let got;
  try { got = T.make(text, !at ? null : want[6] === 2 ? want.subarray(at + 4, at + 4 + (want[at + 2] | want[at + 3] << 8)) : want.subarray(at, at + 3232)).rec; }
  catch (e) { check(false, `${f}: ${e.message}`); continue; }
  n++;
  check(got.length === want.length && got.every((b, i) => b === want[i]), `${f}: the page's record is not tools/track.py's`);
}
check(n >= 9, `only ${n} tracks compared`);

const ok = "name T\nbeat a\n  kick 5...............\nsection s\n  chords C\n";
const refuses = (text, re, what) => {
  try { T.make(text); check(false, what + ": taken"); }
  catch (e) { check(e instanceof T.Bad && re.test(e.message), `${what}: said '${e.message}'`); }
};
check(T.make(ok).bars === 1, "the smallest track is a record");
refuses(ok.replace("5...............", "5.............."), /kick .* must be 16/, "a short pattern");
refuses(ok.replace("chords C", "chords H7"), /'H7' is not a chord/, "a chord it does not know");
refuses(ok + "  tune C4:8\n", /tune, bar 1 is 8 steps long, not 16/, "a short bar of tune");
refuses(ok.replace("name T", "name " + "X".repeat(27)), /name is 27 letters long/, "a name too long for the screen");
refuses(ok.replace("name T", "name CAFÉ"), /cannot show/, "a letter the screen has not got");
refuses(ok + "record loops/x.adpcm 8\n", /recording/, "a recording");
refuses(ok + Array.from({ length: 12 }, (_, i) => `section s${i} like s\n`).join(""), /13 sections/, "thirteen sections");

if (bad) { console.log(`track_test: ${bad} failed`); process.exit(1); }
console.log(`track_test: the page makes the same ${n} records as tools/track.py`);
