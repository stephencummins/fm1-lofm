/* SPDX-License-Identifier: GPL-3.0-only */
/* The store's page in a real browser, with a model FM-1 (mock.js) behind a made-up Web MIDI:
     NODE_PATH=$(npm root -g) node store/test/page_test.js http://127.0.0.1:8765/store/ SHOTS_DIR
   Flicks through the crate by key, button, click and drag; fills the list; puts it on the FM-1; reorders; and meets an
   FM-1 holding a record that is not the store's. Pictures of it go in SHOTS_DIR. */
"use strict";
const fs = require("fs"), path = require("path"), { chromium, devices } = require("playwright");
const [url, shots] = process.argv.slice(2);
let bad = 0;
const check = (ok, what) => { if (!ok) { bad++; console.log("FAIL " + what); } };
const mock = fs.readFileSync(path.join(__dirname, "mock.js"), "utf8");
const fake = `
  window.__mock = function () { const module = { exports: {} }; (function (module, require) { ${mock} })(module, () => window.LofmCrate); return module.exports; };
  Object.defineProperty(navigator, "requestMIDIAccess", { configurable: true, value: async () => {
    const fm = window.__fm = window.__fm || new (window.__mock().MockFM1)();
    const input = { name: "LOFM-1 FM-1", onmidimessage: null };
    const output = { name: "LOFM-1 FM-1", send(f) { const a = fm.hear(Uint8Array.from(f)); if (a) setTimeout(() => input.onmidimessage && input.onmidimessage({ data: a }), 0); } };
    return { inputs: new Map([["i", input]]), outputs: new Map([["o", output]]), onstatechange: null };
  } });`;

(async () => {
  const browser = await chromium.launch();
  const errors = [];
  const open = async (opts, withMidi) => {
    const ctx = await browser.newContext(opts);
    const page = await ctx.newPage();
    page.on("pageerror", e => errors.push(String(e)));
    page.on("console", m => { if (m.type() === "error") errors.push(m.text() + " " + (m.location().url || "")); });
    if (withMidi) await page.addInitScript(fake); else await page.addInitScript(`Object.defineProperty(navigator, "requestMIDIAccess", { configurable: true, value: undefined });`);
    await page.goto(url, { waitUntil: "networkidle" });
    return page;
  };
  const front = page => page.$eval(".sleeve.front", el => el.dataset.tab || el.querySelector("img").alt);
  const said = page => page.$eval("#say", el => el.textContent);

  /* a computer */
  const page = await open({ viewport: { width: 1280, height: 1000 }, deviceScaleFactor: 2 }, true);
  const shelves = await page.evaluate(async () => (await (await fetch("records.json")).json()).packs);        /* what the store holds today */
  const all = shelves.reduce((n, p) => n + 1 + p.records.length, 0);
  check(shelves.length >= 2 && await page.$$eval(".sleeve", a => a.length) === all, `a sleeve for every record and a card for every pack (${all})`);
  check((await front(page)).startsWith("IN THE BLEAK MIDWINTER"), "the first record is in front");
  const size = await page.$eval(".sleeve.front", el => el.getBoundingClientRect().width);
  check(size === 480, `the front sleeve is 480 across (${size})`);
  await page.screenshot({ path: path.join(shots, "store-1-open.png") });
  await page.focus("#crate");
  await page.keyboard.press("ArrowRight");
  check((await front(page)).startsWith("SNOWFLAKE LUCY"), "the right arrow flicks on");
  await page.click("#on");
  check((await front(page)).startsWith("SNOW MAN"), "the next button flicks on: " + await front(page));
  await page.keyboard.press("Home");
  check(await front(page) === "SNOW GNOMES", "Home is the pack's card");
  check(await page.$eval("#back", b => b.disabled), "nothing before the first");
  await page.click("#on");
  /* a drag towards you flicks; a drag away brings the last one back */
  const box = await page.$eval(".sleeve.front", el => { const r = el.getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2 }; });
  await page.mouse.move(box.x, box.y); await page.mouse.down(); await page.mouse.move(box.x, box.y + 60, { steps: 4 });
  await page.screenshot({ path: path.join(shots, "store-2-flicking.png") });
  await page.mouse.move(box.x, box.y + 120, { steps: 4 }); await page.mouse.up();
  check((await front(page)).startsWith("SNOWFLAKE LUCY"), "a drag down flicks on");
  await page.mouse.move(box.x, box.y); await page.mouse.down(); await page.mouse.move(box.x, box.y - 90, { steps: 4 }); await page.mouse.up();
  check((await front(page)).startsWith("IN THE BLEAK"), "a drag up brings the last back");
  /* a sleeve further back, by its top edge */
  await page.waitForTimeout(500);
  const edge = await page.$eval('.sleeve[data-i="4"]', el => { const r = el.getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + 6 }; });
  await page.mouse.click(edge.x, edge.y);
  check((await front(page)).startsWith("XMAS MINCE PIE"), "a tap on a sleeve further back goes to it: " + await front(page));
  /* a click on the front sleeve is the next one; the listen button plays it */
  await page.waitForTimeout(500);
  await page.mouse.click(box.x, box.y);
  check((await front(page)).startsWith("SLOW BELLS"), "a click on the front sleeve flicks on: " + await front(page));
  await page.waitForTimeout(500);
  await page.click("#notes [data-do=listen]");
  await page.waitForTimeout(700);
  check(await page.$eval("#crate", el => el.classList.contains("playing")), "the listen button plays it");
  check(await page.$eval("#notes [data-do=listen]", b => b.getAttribute("aria-pressed")) === "true", "and the listen button says so");
  await page.screenshot({ path: path.join(shots, "store-3-listening.png") });
  await page.keyboard.press("ArrowRight");
  check((await front(page)).startsWith("SILVERY BELLS"), "the right arrow flicks on from a button outside the crate: " + await front(page));
  await page.focus("#crate");
  await page.keyboard.press("End");
  check(!(await page.$eval("#crate", el => el.classList.contains("playing"))), "flicking on stops it");
  const lastPack = shelves[shelves.length - 1], lastName = lastPack.records[lastPack.records.length - 1].name;
  check((await front(page)).startsWith(lastName), "End is the last: " + await front(page));
  await page.evaluate(() => { location.hash = "#61-acid-rain"; });           /* the cover at the front moves: rain over ACID RAIN */
  await page.waitForSelector(".sleeve.front canvas.alive", { timeout: 5000 }).catch(() => {});
  await page.waitForTimeout(400);
  const wet = () => page.$eval(".sleeve.front canvas.alive", c => { const d = c.getContext("2d").getImageData(0, 0, 240, 240).data; let n = 0, h = 0; for (let i = 3; i < d.length; i += 4) if (d[i]) { n++; h = (h * 31 + i) | 0; } return [n, h]; }).catch(() => [0, 0]);
  const wet1 = await wet(); await page.waitForTimeout(300); const wet2 = await wet();
  check(wet1[0] > 50 && wet2[0] > 50 && wet1[1] !== wet2[1], "the front cover moves: " + wet1 + " then " + wet2);
  await page.screenshot({ path: path.join(shots, "store-3b-moving.png") });
  await page.focus("#crate");
  await page.keyboard.press("End");
  await page.waitForTimeout(500);
  await page.mouse.click(box.x, box.y);
  check(await front(page) === "SNOW GNOMES", "a click on the last comes round to the first: " + await front(page));
  /* the packs' tabs: one a pack, the one in front lit; a press goes to its card, and an address can name a pack */
  const lit = () => page.$eval('#packs button[aria-current="true"] b', el => el.textContent);
  check(await page.$$eval("#packs button", a => a.length) === shelves.length && await lit() === shelves[0].name, "a tab for every pack, the first one lit");
  await page.click("#packs button >> nth=1");
  await page.waitForTimeout(500);
  check(await front(page) === shelves[1].name && await lit() === shelves[1].name && page.url().endsWith("#pack-" + shelves[1].slug), "a tab goes to its pack's card, and the address names it: " + page.url());
  await page.keyboard.press("ArrowRight");
  check(await lit() === shelves[1].name && (await page.$eval("#where", el => el.textContent)).endsWith(" · 1 of " + shelves[1].records.length), "its first record: the tab stays lit, the lip counts within the pack: " + await page.$eval("#where", el => el.textContent));
  await page.evaluate(n => { location.hash = "#pack-" + n; }, shelves[0].slug);
  await page.waitForTimeout(500);
  check(await front(page) === shelves[0].name, "a pack's address brings its card to the front");
  await page.focus("#crate");
  await page.keyboard.press("End");

  /* the list */
  const add = async name => { await page.focus("#crate"); for (let i = 0; i < all && !(await front(page)).startsWith(name); i++) await page.keyboard.press("ArrowLeft"); await page.click("#notes [data-do=add]"); };
  await add("O HOLY NIGHT"); await add("SLOW BELLS"); await add("IN THE BLEAK");
  check(await page.$eval("#count", el => el.textContent) === "3 of 32", "three on the list");
  check(await page.$$eval("#slots li", a => a.length) === 32, "32 slots");
  await page.waitForTimeout(300);
  check(await page.$$eval("#slots canvas", a => a.every(c => { const d = c.getContext("2d").getImageData(0, 0, 80, 80).data; let n = 0; for (let i = 0; i < d.length; i += 4) n += d[i] + d[i + 1] + d[i + 2] > 0; return n > 3000; })), "the list's covers are drawn from the records' files");
  await page.click("#put");
  await page.waitForFunction(() => /^Done/.test(document.querySelector("#say").textContent), null, { timeout: 15000 });
  check(await page.evaluate(() => window.__fm.names().join()) === "O HOLY NIGHT,SLOW BELLS,IN THE BLEAK MIDWINTER", "the FM-1 holds the list, in its order: " + await page.evaluate(() => window.__fm.names().join()));
  check(/3 records are on the FM-1/.test(await said(page)), "and the page says so: " + await said(page));
  /* IN THE BLEAK MIDWINTER first, O HOLY NIGHT off */
  await page.click("#notes [data-do=up]"); await page.click("#notes [data-do=up]");
  await page.click('#slots button[data-id="08-o-holy-night"]');
  check((await front(page)).startsWith("O HOLY NIGHT"), "a slot's cover brings its record to the front");
  await page.click("#notes [data-do=off]");
  await page.click("#put");
  await page.waitForFunction(() => /^Done: 2/.test(document.querySelector("#say").textContent), null, { timeout: 15000 });
  check(await page.evaluate(() => window.__fm.names().join()) === "IN THE BLEAK MIDWINTER,SLOW BELLS", "reordered and trimmed: " + await page.evaluate(() => window.__fm.names().join()));
  await page.screenshot({ path: path.join(shots, "store-4-list.png"), fullPage: true });
  /* the list is kept, and an empty one starts from what the FM-1 holds */
  await page.reload({ waitUntil: "networkidle" });
  check(await page.$eval("#count", el => el.textContent) === "2 of 32", "the list is kept");
  await page.evaluate(async () => {            /* a kept list, and an FM-1 that holds other records */
    const C = window.LofmCrate, fm = window.__fm = new (window.__mock().MockFM1)();
    for (const [s, id] of [[0, "90-ice-jazz"], [2, "08-o-holy-night"]]) { const r = new Uint8Array(await (await fetch("rec/" + id + ".lfr")).arrayBuffer()); fm.slot[s].set(r); fm.has[s] = C.read(r); }
  });
  await page.click("#connect");
  await page.waitForFunction(() => /holds/.test(document.querySelector("#say").textContent));
  await page.waitForTimeout(400);
  const list = () => page.$$eval("#slots button", a => a.map(b => b.dataset.id).join());
  check(await page.$$eval("#held button", a => a.map(b => b.dataset.id).join()) === "90-ice-jazz,08-o-holy-night" && await page.$eval("#heldcount", el => el.textContent) === "2 of 32", "On your FM-1 is what it holds, not the list");
  check(await list() === "01-midwinter,05-slow-bells", "and the list is left alone: " + await list());
  check(await page.$$eval("#held canvas", a => a.every(c => { const d = c.getContext("2d").getImageData(0, 0, 80, 80).data; let n = 0; for (let i = 0; i < d.length; i += 4) n += d[i] + d[i + 1] + d[i + 2] > 0; return n > 3000; })), "with its covers");
  await page.click("#copy");
  check(await list() === "90-ice-jazz,08-o-holy-night" && await page.$eval("#copy", b => b.hidden), "Make this my list takes them over: " + await list());
  await page.click("#clear");
  await page.evaluate(async () => {            /* a home-made record in slot 5: one of the store's with another name's letter */
    const C = window.LofmCrate, rec = new Uint8Array(await (await fetch("rec/90-ice-jazz.lfr")).arrayBuffer());
    const at = rec[32] | rec[33] << 8; rec[at] = "N".charCodeAt(0);
    new DataView(rec.buffer).setUint32(8, C.crc32(rec.subarray(12)), true);
    const fm = window.__fm = new (window.__mock().MockFM1)();
    fm.slot[5].set(rec); fm.has[5] = C.read(rec);
    const two = new Uint8Array(await (await fetch("rec/05-slow-bells.lfr")).arrayBuffer());
    fm.slot[0].set(two); fm.has[0] = C.read(two);
  });
  await page.click("#connect");
  await page.waitForFunction(() => /holds/.test(document.querySelector("#say").textContent));
  check(/2 records: SLOW BELLS and NCE JAZZ\. NCE JAZZ is not from this store/.test(await said(page)), "a record that is not the store's is named: " + await said(page));
  check(await page.$eval("#count", el => el.textContent) === "1 of 32", "an empty list starts from what the FM-1 holds");
  const held = () => page.$$eval("#held li", a => a.map(li => li.querySelector("button") ? li.querySelector("button").title : li.querySelector(".other") ? "?" + li.querySelector(".other").textContent : "").join("|").replace(/\|+$/, ""));
  check(await held() === "SLOW BELLS|||||?NCE JAZZ", "On your FM-1 shows its own slots, a stranger by name: " + await held());
  check(/It runs Lo-FM DEV, build 89ABCDEF\./.test(await said(page)), "the page says which firmware the FM-1 runs: " + await said(page));
  await page.click("#put");
  await page.waitForFunction(() => /Press again/.test(document.querySelector("#say").textContent));
  check(await page.evaluate(() => window.__fm.count()) === 2, "nothing is taken off at the first press");
  check(await page.$eval("#put", b => b.textContent) === "Yes, put mine on", "the button asks again");
  await page.click("#put");
  await page.waitForFunction(() => /^Done/.test(document.querySelector("#say").textContent), null, { timeout: 15000 });
  check(await page.evaluate(() => window.__fm.names().join()) === "SLOW BELLS", "then it is");

  /* a telephone: no Web MIDI, and the page says what still works */
  const phone = await open({ ...devices["iPhone 13"] }, false);
  check(/Chrome or Edge/.test(await said(phone)) && await phone.$eval("#put", b => b.disabled), "a browser without MIDI is told so");
  const w = await phone.evaluate(() => [document.documentElement.scrollWidth, innerWidth, document.querySelector(".sleeve.front").getBoundingClientRect().width]);
  check(w[0] <= w[1], `the page is no wider than the telephone (${w})`);
  await phone.screenshot({ path: path.join(shots, "store-5-phone.png") });
  await phone.locator("#notes [data-do=add]").tap();
  await phone.locator("#on").tap();
  check(await phone.$eval("#count", el => el.textContent) === "1 of 32" && (await front(phone)).startsWith("SNOWFLAKE"), "the buttons work by touch");
  await phone.screenshot({ path: path.join(shots, "store-6-phone-list.png"), fullPage: true });

  /* the record maker: a track's text is a record, a wrong one says why, a style file's beat comes in, and the record goes on beside the others */
  const maker = await open({ viewport: { width: 1280, height: 1000 }, deviceScaleFactor: 2 }, true);
  await maker.evaluate(() => { window.__fm = undefined; });
  await maker.goto(url + "make.html", { waitUntil: "networkidle" });
  const verdict = () => maker.$eval("#verdict", el => el.textContent);
  check(/^It adds up/.test(await verdict()) && /MY FIRST RECORD/.test(await maker.$eval("#facts", el => el.textContent)), "the starter text is a record: " + await verdict());
  await maker.screenshot({ path: path.join(shots, "maker-1.png"), fullPage: true });
  await maker.fill("#text", (await maker.inputValue("#text")).replace("Dm9 | G13", "Dm9 | H13"));
  await maker.waitForFunction(() => /Not a record yet/.test(document.querySelector("#verdict").textContent));
  check(/'H13' is not a chord/.test(await verdict()) && await maker.$eval("#put", b => b.disabled) && await maker.$eval("#save", b => b.disabled), "a wrong chord is named, and nothing can be put on: " + await verdict());
  const sty = await maker.evaluate(() => {                       /* a style of one bar, made in the page: kick on one and three, a ride, a bass on the root */
    const vlq = n => { const o = [n & 127]; while (n > 127) { n >>= 7; o.unshift(128 | n & 127); } return o; };
    const ch = (id, d) => [...id].map(c => c.charCodeAt(0)).concat([0, 0, d.length >> 8, d.length & 255], d);
    const mark = t => [0xFF, 6, t.length, ...[...t].map(c => c.charCodeAt(0))];
    const ev = [[0, mark("SFF1")], [1920, mark("Main A")], [1920, [0x99, 36, 127]], [1920, [0x9A, 36, 100]], [1920, [0x99, 51, 70]], [2880, [0x99, 36, 100]], [3840, [0xFF, 0x2F, 0]]];
    let now = 0; const trk = [];
    for (const [t, d] of ev) { trk.push(...vlq(t - now), ...d); now = t; }
    return ch("MThd", [0, 0, 0, 1, 1, 0xE0]).concat(ch("MTrk", trk));
  });
  await maker.setInputFiles("#file", { name: "Bossa Nova.sty", mimeType: "application/octet-stream", buffer: Buffer.from(sty) });
  await maker.waitForFunction(() => /BOSSA NOVA/.test(document.querySelector("#text").value));
  await maker.waitForFunction(() => /^It adds up/.test(document.querySelector("#verdict").textContent));
  check(/kick   9\.{7}7\.{7}/.test(await maker.inputValue("#text")) && /Read Main A at 100 bpm/.test(await maker.$eval("#said", el => el.textContent)), "a style file's beat becomes the text: " + await maker.$eval("#said", el => el.textContent));
  await maker.screenshot({ path: path.join(shots, "maker-2-style.png"), fullPage: true });
  await maker.click("#put");
  await maker.waitForFunction(() => /slot 1/.test(document.querySelector("#say").textContent), null, { timeout: 15000 });
  check(await maker.evaluate(() => window.__fm.names().join()) === "BOSSA NOVA", "the made record is on the FM-1: " + await maker.$eval("#say", el => el.textContent));
  await maker.click("#undo");
  check(/H13/.test(await maker.inputValue("#text")) && await maker.$eval("#undo", b => b.hidden), "the text from before the style comes back");
  const mphone = await open({ ...devices["iPhone 13"] }, false);
  await mphone.goto(url + "make.html", { waitUntil: "networkidle" });
  const mw = await mphone.evaluate(() => [document.documentElement.scrollWidth, innerWidth]);
  check(mw[0] <= mw[1] && /Chrome or Edge/.test(await mphone.$eval("#say", el => el.textContent)) && !(await mphone.$eval("#save", b => b.disabled)), `the maker fits a telephone, where a record's file can still be saved (${mw})`);
  await mphone.screenshot({ path: path.join(shots, "maker-3-phone.png"), fullPage: true });

  /* a full list: the page says so, and says how much of a pack will fit */
  const fullp = await open({ viewport: { width: 1280, height: 900 } }, false);
  const plan = await fullp.evaluate(async () => {
    const packs = (await (await fetch("records.json")).json()).packs, ids = packs.flatMap(p => p.records.map(r => r.id)), last = packs[packs.length - 1];
    const keep = ids.filter(id => !last.records.some(r => r.id === id)).slice(0, 30);
    localStorage.setItem("lofm:store:list", JSON.stringify(keep));
    return { pack: last.name.toLowerCase().replace(/[^a-z0-9]+/g, "-"), n: last.records.length, spare: last.records[last.records.length - 1].id };
  });
  await fullp.goto(url + "#pack-" + plan.pack, { waitUntil: "networkidle" }); await fullp.reload({ waitUntil: "networkidle" });
  const over = () => fullp.$eval("#notes", el => (el.querySelector(".how.over") || {}).textContent || "");
  check(plan.n > 2 && /Add the first 2/.test(await fullp.$eval("#notes [data-do=all]", b => b.textContent)) && /Only 2 of these/.test(await over()), "a pack that will not all fit says how many will: " + await over());
  await fullp.click("#notes [data-do=all]");
  check(await fullp.$eval("#count", el => el.textContent) === "32 of 32 \u00b7 full" && /list is full/.test(await over()), "a full list says it is full: " + await fullp.$eval("#count", el => el.textContent) + " / " + await over());
  await fullp.evaluate(id => { location.hash = "#" + id; }, plan.spare); await fullp.waitForTimeout(300);
  check(/holds 32 records/.test(await over()) && await fullp.$eval("#notes [data-do=add]", b => b.disabled), "and a record that is one too many says why: " + await over());
  await fullp.screenshot({ path: path.join(shots, "store-7-full.png") });
  /* remove mode: mark records by clicking them, then take them off together */
  await fullp.click("#pick");
  check(await fullp.$eval("#pick", b => b.disabled) && !(await fullp.$eval("#unpick", b => b.hidden)) && await fullp.$eval("#clear", b => getComputedStyle(b).display === "none") && await fullp.$eval("#unpick", b => getComputedStyle(b).display !== "none"), "remove mode waits for a record to be marked");
  await fullp.click("#slots li:nth-child(2) button"); await fullp.click("#slots li:nth-child(5) button"); await fullp.click("#slots li:nth-child(9) button"); await fullp.click("#slots li:nth-child(5) button");
  check(await fullp.$$eval("#slots button.out", a => a.length) === 2 && /these 2/.test(await fullp.$eval("#pick", b => b.textContent)), "a click marks a record and a second lets it stay: " + await fullp.$eval("#pick", b => b.textContent));
  await fullp.screenshot({ path: path.join(shots, "store-8-removing.png"), fullPage: true });
  const second = await fullp.$eval("#slots li:nth-child(2) button", b => b.dataset.id);
  await fullp.click("#pick");
  check(await fullp.$eval("#count", el => el.textContent) === "30 of 32" && !(await fullp.$(`#slots button[data-id="${second}"]`)) && await fullp.$eval("#unpick", b => b.hidden), "Remove takes the marked ones off: " + await fullp.$eval("#count", el => el.textContent));
  await fullp.click("#pick"); await fullp.click("#slots li:nth-child(1) button"); await fullp.click("#unpick");
  check(await fullp.$eval("#count", el => el.textContent) === "30 of 32" && await fullp.$$eval("#slots button.out", a => a.length) === 0, "Cancel leaves the list as it was");

  check(errors.length === 0, "the page's own errors: " + errors.join(" | "));
  await browser.close();
  console.log(bad ? `store page: ${bad} FAILED` : "store page: flicks by key, button, click and drag; listens; lists; puts on, reorders and trims; asks before taking a stranger off; fits a telephone; the maker makes a record from text and from a style file");
  process.exit(bad ? 1 : 0);
})();
