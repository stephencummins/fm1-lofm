/* SPDX-License-Identifier: GPL-3.0-only */
/* The store's code against an FM-1's crate:  node store/test/sync_test.js RECORDS_DIR OUT.txt
   1. its frames are tools/crate.py's, byte for byte (that tool's are the ones the simulator's store test sends);
   2. it fills, reorders, trims and empties a crate (store/test/mock.js), and survives an FM-1 that goes quiet;
   3. everything that passed between them is written as a script for the simulator (OUT.txt), where the firmware
      itself must give the answers the mock gave. */
"use strict";
const fs = require("fs"), path = require("path"), { execFileSync } = require("child_process");
const C = require("../crate.js"), { MockFM1 } = require("./mock.js");
const [dir, out] = process.argv.slice(2);
const hex = b => [...b].map(x => x.toString(16).toUpperCase().padStart(2, "0")).join(" ");
let bad = 0;
const check = (ok, what) => { if (!ok) { bad++; console.log("FAIL " + what); } };
const rec = {};
for (const f of fs.readdirSync(dir).filter(f => f.endsWith(".lfr")).sort()) rec[f.slice(0, 2)] = new Uint8Array(fs.readFileSync(path.join(dir, f)));
const fnv = s => { let h = 2166136261; for (const c of s) h = Math.imul(h ^ c.charCodeAt(0), 16777619) >>> 0; return h & 0x7FFFFFFF; };

(async () => {
  /* 1 */
  for (const k of Object.keys(rec)) {
    const want = execFileSync("python3", [path.join(__dirname, "../../tools/crate.py"), "frames", "9", path.join(dir, fs.readdirSync(dir).find(f => f.startsWith(k)))]).toString().trim().split("\n");
    const mine = [C.frames.begin(9, rec[k])];
    for (let off = 0; off < rec[k].length; off += C.CHUNK) mine.push(C.frames.data(9, rec[k], off));
    mine.push(C.frames.end(9));
    check(mine.length === want.length && mine.every((f, i) => hex(f) === want[i]), `record ${k}: the page's frames are not the tool's`);
    const r = C.read(rec[k]);
    check(r && r.name.length && (r.cover ? C.cover(rec[k]).length === 25600 : C.cover(rec[k]) === null) && (r.pic ? C.picture(rec[k])[0] === 0xFF : C.picture(rec[k]) === null), `record ${k}: read, and its cover if it has one`);
  }
  const torn = rec["01"].slice(); torn[200] ^= 1;
  check(C.read(torn) === null && C.read(rec["01"].subarray(0, 300)) === null, "a wrong file is read as a record");

  /* the record maker's way: one record more, the others left alone; one of the same name replaced where it stands */
  {
    const fm2 = new MockFM1(), T = require("../track.js");
    await C.put(fm2, [rec["01"], rec["05"]]);
    const mine = text => T.make(`name MINE\nbeat a\n  kick ${text}\nsection s\n  chords C\n`).rec;
    let r = await C.add(fm2, mine("5..............."));
    check(r.slot === 2 && !r.replaced && fm2.names().join() === "IN THE BLEAK MIDWINTER,SLOW BELLS,MINE", "a made record goes in the first empty slot: " + fm2.names());
    const first = fm2.has[2].crc;
    r = await C.add(fm2, mine("5.......5......."));
    check(r.slot === 2 && r.replaced && fm2.count() === 3 && fm2.has[2].crc !== first, "made again, it takes its own place");
    check(!fm2.open, "the crate is closed after");
    const full = new MockFM1();
    await C.put(full, Array.from({ length: 32 }, (_, i) => T.make(`name R${i}\nbeat a\n  kick 5...............\nsection s\n  chords C\n`).rec));
    let why = "";
    try { await C.add(full, mine("5...............")); } catch (e) { why = e.why; }
    check(why === "full" && full.count() === 32 && !full.open, "a full crate is left as it is: " + why);
  }

  /* 2, kept for 3 */
  const fm = new MockFM1(), steps = [];
  const names = l => l.map(k => C.read(rec[k]).name);
  const sync = async (list, mark) => {
    const from = fm.log.length;
    const n = await C.put(fm, list.map(k => rec[k]));
    check(n === list.length && fm.names().join() === names(list).join(), `${mark}: the crate holds ${fm.names().join()}`);
    steps.push({ mark, from, to: fm.log.length, list });
  };
  await sync(["08", "90", "02"], "three records into an empty crate");
  const before = fm.log.length;
  await sync(["08", "90", "02"], "the same three again");
  check(fm.log.slice(before).every(x => x.out[4] !== 0x04), "records there already were sent again");
  await sync(["90", "08", "01", "91", "03"], "reordered, and two more");
  await sync(["90"], "all but one taken off");
  await sync([], "the crate emptied");
  const d = await C.dir(fm);
  check(d.length === 32 && d.every(x => x === null), "an empty crate's slots read as empty");

  /* an FM-1 with its needle still down says 5 for a while; one that goes quiet mid-record is closed, and tried again */
  const slow = new MockFM1({ busy: 3 });
  check(await C.put(slow, [rec["05"], rec["06"]]) === 2, "a busy FM-1 was not waited for");
  let heard = 0;
  const deaf = new MockFM1({ drop: f => f[4] === 0x04 && ++heard === 3 });
  let err = null;
  try { await C.put(deaf, [rec["08"], rec["01"]]); } catch (e) { err = e; }
  check(err && err.why === "quiet" && !deaf.open && deaf.count() === 0, "a transfer cut short left a record, or the store open");
  check(await C.put(deaf, [rec["08"], rec["01"]]) === 2 && deaf.names().join() === names(["08", "01"]).join(), "the second try after a cut");
  err = null;
  try { await C.put(new MockFM1(), new Array(33).fill(rec["90"])); } catch (e) { err = e; }
  check(err && err.why === "many", "33 records were not refused");
  err = null;
  try { await C.put({ ask: () => Promise.reject(new C.StoreError("quiet", "")) }, [rec["90"]]); } catch (e) { err = e; }
  check(err && err.why === "quiet", "an FM-1 with no answer");
  const d2 = await C.dir(deaf);
  check(d2[0].name === "O HOLY NIGHT" && d2[0].crc === C.read(rec["08"]).crc && d2[0].len === rec["08"].length && d2[2] === null, "what the slots hold, read back");

  /* which firmware: asked without opening the store; an older Lo-FM's silence is not an error */
  const asked = new MockFM1(), w = await C.who(asked);
  check(w && w.version === 1 && w.slots === 32 && w.build === "89ABCDEF" && w.name === "LO-FM DEV" && !asked.open, "which firmware: " + JSON.stringify(w));
  check((await C.who(new MockFM1({ who: { build: 0x1F, name: "LO-FM 0.2.0" } }))).build === "0000001F", "a small build number, written in full");
  check(await C.who(new MockFM1({ who: null })) === null, "a Lo-FM from before the question");

  /* 3 */
  const o = ["# The record store's own code and the crate, in the simulator. Made by store/test/sync_test.js: do not edit.",
             "# Every frame the page's code sent to its model of an FM-1, and each answer that model gave: the firmware must give the same.",
             "wait 600", "expect records 0"];
  for (const s of steps) {
    o.push("# " + s.mark);
    for (const x of fm.log.slice(s.from, s.to)) {
      const cmd = x.out[4];
      o.push("sysex_out", "sysex " + hex(x.out), "wait " + (cmd === 0x03 ? 60 : cmd === 0x01 || cmd === 0x07 ? 30 : 12), "expect_sysex " + hex(x.in));
    }
    o.push(`expect records ${s.list.length}`, `expect tracks ${s.list.length || 1}`);
    names(s.list).forEach((n, i) => { o.push(`expect name ${fnv(n)}`, "turn PRESET 1", "wait 400"); });
    if (s.list.length) o.push(`expect name ${fnv(names(s.list)[0])}`);
  }
  o.push("tap PLAY", "wait 5000", "expect playing 1", "expect bar >0");
  fs.writeFileSync(out, o.join("\n") + "\n");
  console.log(bad ? `store: ${bad} FAILED` : `store: the page's frames are the tool's for ${Object.keys(rec).length} records; fills, reorders, trims, empties, waits and recovers`);
  process.exit(bad ? 1 : 0);
})();
