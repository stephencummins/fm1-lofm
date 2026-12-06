/* SPDX-License-Identifier: GPL-3.0-only */
/* The style reader (store/sty.js):  node store/test/sty_test.js
   Small style files are made here, note by note, as a Yamaha keyboard writes them (a MIDI file with its sections
   named by markers, then CASM), and what the reader makes of each is checked: the beat, the swing, the tempo, and
   that its text is a record (store/track.js) the crate's own reader takes (store/crate.js). */
"use strict";
const Y = require("../sty.js"), T = require("../track.js"), C = require("../crate.js");
let bad = 0;
const check = (ok, what) => { if (!ok) { bad++; console.log("FAIL " + what); } };

const vlq = n => { const o = [n & 127]; while (n > 127) { n >>= 7; o.unshift(128 | n & 127); } return o; };
const chunk = (id, d) => [...Buffer.from(id), d.length >>> 24, d.length >> 16 & 255, d.length >> 8 & 255, d.length & 255, ...d];
const meta = (kind, d) => [0xFF, kind, ...vlq(d.length), ...d];
const TPQ = 480;
/* sections: [[name, bars, [[tick, channel (0..15), note, velocity]]]]; opt: bpm, sig [n, d as a power of two], bassRoot, progs { ch: n } */
function style(sections, opt = {}) {
  const sig = opt.sig || [4, 2], bar = TPQ * 4 * sig[0] / (1 << sig[1]);
  const ev = [[0, 0, meta(0x58, [sig[0], sig[1], 24, 8])], [0, 0, meta(0x51, [0, 1, 2].map(i => Math.round(60e6 / (opt.bpm || 100)) >> (16 - 8 * i) & 255))],
              [0, 0, meta(0x06, [...Buffer.from("SFF1")])], [0, 0, meta(0x06, [...Buffer.from("SInt")])]];
  for (const [ch, p] of Object.entries(opt.progs || {})) ev.push([0, 1, [0xC0 | ch, p]]);
  let at = bar;
  for (const [name, bars, notes] of sections) {
    ev.push([at, 1, meta(0x06, [...Buffer.from(name)])]);
    for (const [tick, ch, note, vel] of notes) { ev.push([at + tick, 2, [0x90 | ch, note, vel]]); ev.push([at + tick + 60, 0, [0x80 | ch, note, 0]]); }
    at += bars * bar;
  }
  ev.push([at, 9, meta(0x2F, [])]);
  ev.sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const trk = [];
  let now = 0;
  for (const [tick, , d] of ev) { trk.push(...vlq(tick - now), ...d); now = tick; }
  const ctab = ch => chunk("Ctab", [ch, ...Buffer.from("Part    "), ch, 0, 0x0F, 0xFF, 7, 255, 255, 255, 255, ch === 10 ? opt.bassRoot || 0 : 0, 2, 0, 2, 6, 0, 127, 3, 0]);
  const casm = chunk("CASM", chunk("CSEG", [...chunk("Sdec", [...Buffer.from(sections.map(s => s[0]).join(","))]), ...[8, 9, 10, 11, 12, 13, 14, 15].flatMap(ctab)]));
  return Uint8Array.from([...chunk("MThd", [0, 0, 0, 1, TPQ >> 8, TPQ & 255]), ...chunk("MTrk", trk), ...casm]);
}
const S = TPQ / 4;                                        /* a sixteenth */
const record = r => { const m = T.make(r.text); return C.read(m.rec) && m; };

/* a straight rock bar: kick, snare, hats; a bass on the root, its fifth and its octave; chords on one and the and of two */
const rock = [[0, 9, 36, 127], [8 * S, 9, 36, 100], [4 * S, 9, 38, 110], [12 * S, 9, 38, 110], [12 * S, 9, 37, 60],
              ...[0, 2, 4, 6, 8, 10, 12].map(s => [s * S, 9, 42, 70]), [14 * S, 9, 46, 80], [0, 9, 49, 100], [6 * S, 9, 45, 90],
              [0, 10, 36, 100], [4 * S, 10, 43, 100], [8 * S, 10, 48, 100], [14 * S, 10, 35, 100], [10 * S, 10, 40, 100],
              [0, 11, 60, 90], [0, 11, 64, 90], [6 * S, 11, 60, 50]];
let r = Y.read(style([["Intro A", 1, rock], ["Main A", 1, rock], ["Fill In AA", 1, [[0, 9, 36, 127]]], ["Ending A", 1, rock]], { bpm: 120, progs: { 11: 4, 10: 32, 9: 40 } }), "My 8-Beat.S123.sty");
check(r.beats.length === 1, "one bar, one beat");
check(r.beats[0].kick.join("") === "9.......7.......", "the kick: " + r.beats[0].kick.join(""));
check(r.beats[0].snare.join("") === "....8.......8...", "the snare, over a rim click on the same step: " + r.beats[0].snare.join(""));
check(r.beats[0].hat.join("") === "5.5.5.5.5.5.5.o.", "the hats, and the open one: " + r.beats[0].hat.join(""));
check(r.beats[0].bass.join("") === "R...5...o.R...a.", "the bass: root, fifth, octave, a third as the root, a leading note: " + r.beats[0].bass.join(""));
check(r.beats[0].comp.join("") === "6.....4.........", "where the chords fall: " + r.beats[0].comp.join(""));
check(r.tempo === 120 && r.swing === 0.5 && r.steps === 16, "120, straight, in four");
check(r.keys === "ep" && r.bass === "upright" && r.kit === "brushes", "an electric piano, an upright bass and brushes, from the style's voices");
check(r.name === "MY 8-BEAT", "the name is the file's: " + r.name);
check(r.said.some(s => /Toms, crashes/.test(s)), "it says the tom and the crash were left out");
let m = record(r);
check(m && m.bars === 4 && /section a beat b1 parts keys bass drums\n  chords Cmaj7 \| Am7 \| Dm7 \| G7/.test(r.text), "its text is a record: four bars of starter chords");
check(!/Intro|Fill|Ending/.test(r.text.replace(/^#.*$/gm, "")), "the intro, the fill and the ending do not cross");

/* a shuffle: the off-beat eighths a triplet late */
const late = TPQ * 2 / 3;
const shuffle = [0, 1, 2, 3].flatMap(b => [[b * TPQ, 9, 51, 80], [b * TPQ + late, 9, 51, 50]]).concat([[0, 9, 36, 100], [TPQ, 9, 38, 100], [3 * TPQ, 9, 38, 100], [0, 10, 36, 100]]);
r = Y.read(style([["Main A", 2, shuffle.concat(shuffle.map(n => [n[0] + 4 * TPQ, n[1], n[2], n[3]]))]], { bpm: 132 }), "shuffle.sty");
check(r.swing === 0.66 && r.eighths === 1, `a shuffle swings its eighths (${r.swing}, ${r.eighths})`);
check(r.beats.length === 1 && r.beats[0].hat.join("") === "R.R.R.R.R.R.R.R.", "the ride on every eighth, two bars alike kept once: " + (r.beats[0] && r.beats[0].hat.join("")));
check(/swing   66 eighths/.test(r.text) && /it has no chord part/i.test(r.said.join(" ")) && r.beats[0].comp[0] === "n", "no chord part: the keys play each new chord");
check(record(r), "the shuffle is a record");

/* two Mains, the second of two different bars; a bass written on G; a waltz */
const waltz = k => [[0, 9, 36, 100], [TPQ, 9, 42, 60 + k], [2 * TPQ, 9, 42, 60], [0, 10, 43, 100], [2 * TPQ, 10, 50, 100]];
r = Y.read(style([["Main A", 1, waltz(0)], ["Main B", 2, waltz(0).concat(waltz(0).map(n => [n[0] + 3 * TPQ, n[1], n[2], n[3]]), [[3 * TPQ + TPQ / 2, 9, 38, 90]])]], { bpm: 150, sig: [3, 2], bassRoot: 7 }), "waltz.sty");
check(r.steps === 12 && r.tempo === 100 && /3\/4/.test(r.said.join(" ")), "a waltz is a bar of twelve at two thirds the tempo, and it says so");
check(r.beats.length === 2 && r.beats[0].bass.join("") === "R.......5...", "a bass written on G is read from G: " + r.beats[0].bass.join(""));
check(/section a beat b1[^]*section b1 beat b1[^]*section b2 beat b2/.test(r.text), "Main B's two bars are two sections, the first on Main A's beat");
check(record(r), "the waltz is a record");

/* more bars than beats: eight different ones */
const many = Array.from({ length: 8 }, (_, i) => [[i * 4 * TPQ, 9, 36, 100], [i * 4 * TPQ + (i + 1) * S, 9, 38, 100]]).flat();
r = Y.read(style([["Main A", 8, many]]), "many.sty");
check(r.beats.length === 6 && /more different bars/.test(r.said.join(" ")) && record(r), "eight different bars are squeezed into six beats, and it says so");

/* what is not a style */
const refuses = (bytes, re, what) => { try { Y.read(bytes, "x.sty"); check(false, what + ": taken"); } catch (e) { check(e instanceof Y.Bad && re.test(e.message), `${what}: said '${e.message}'`); } };
refuses(Uint8Array.from(Buffer.from("\\ProvidesPackage{mystyle}[2020/01/01]\n")), /not a style file/, "a LaTeX .sty");
refuses(style([["Intro A", 1, rock]]), /No Main section/, "a file with no Main");
refuses(style([["Main A", 1, rock]], { sig: [5, 2] }), /5\/4/, "five in a bar");
refuses(style([["Main A", 1, [[0, 2, 60, 90]]]]), /no rhythm, bass or chords/, "a Main with nothing on the style's parts");
{ /* a piano alone: no chord parts, so its phrase part is the keys (Yamaha's Serenade is such a style) */
  const r = Y.read(style([["Main A", 1, [[0, 14, 60, 90]]]]), "x.sty");
  check(/^\s+comp\s+\S*[1-9a-z]/m.test(r.text) && !/no chord part/.test(r.said.join(" ")), "a Main with only a phrase part: its phrase is not the keys");
}
refuses(style([["Main A", 1, rock]]).subarray(0, 60), /cut short|No Main/, "a file cut short");

{ /* as real styles are: the parts on channels of the file's choosing, named by its table, and a part held twice
     (once for major chords, once for minor) of which only the major one is the beat */
  const chunk = (id, body) => [...Buffer.from(id), body.length >>> 24, body.length >>> 16 & 255, body.length >>> 8 & 255, body.length & 255, ...body];
  const tab = (src, dest, mute) => chunk("Ctb2", [src, ...Buffer.from("Part    "), dest, 0, 0x0F, 0xFF, ...mute, 0, 2, ...new Array(27).fill(0)]);
  const MAJ = [3, 255, 248, 0, 255], MIN = [0, 0, 7, 255, 0], ALL = [7, 255, 255, 255, 255];
  const plain = style([["Main A", 1, [[0, 9, 36, 100], [0, 12, 36, 90], [2 * TPQ, 12, 43, 90], [0, 0, 60, 80], [TPQ, 1, 60, 80]]]]);
  const cut = Buffer.from(plain).indexOf("CASM");
  const real = Uint8Array.from([...plain.subarray(0, cut), ...chunk("CASM", chunk("CSEG", [...chunk("Sdec", [...Buffer.from("Main A")]),
    ...tab(9, 9, ALL), ...tab(12, 10, MAJ), ...tab(0, 11, MAJ), ...tab(1, 11, MIN)]))]);
  const r = Y.read(real, "x.sty"), line = l => (r.text.match(new RegExp("^\\s+" + l + "\\s+(\\S+)", "m")) || [])[1] || "";
  check(/^R.......5/.test(line("bass")), `a bass on another channel is the bass: '${line("bass")}'`);
  check(/^[1-9a-z]\.{15}$/.test(line("comp")), `the minor twin of the chords is left out: '${line("comp")}'`);
}

if (bad) { console.log(`sty_test: ${bad} failed`); process.exit(1); }
console.log("sty_test: a style's beat, swing and tempo are read, and its text is a record");
