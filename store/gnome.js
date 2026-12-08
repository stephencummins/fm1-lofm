/* SPDX-License-Identifier: GPL-3.0-only */
/* The site's look on the store's pages, as its front page has it: a wall of pictures down the sides, twinkling
   like lights and now and then changing (its styles are the site's brand.css), and a sprig of holly by the page's
   name. The pictures are the covers of every record in the store (records.json, cover/), so a new record's cover is
   on the wall as soon as it is on the shelves; until the list has come, or if it does not, the site's own (../img). */
(function () {
  "use strict";
  var SHOTS = ["bleak", "flakes", "snowman", "window", "pond", "sleigh", "walk", "night"],
      GLOW = ["#ff4d4d", "#ffd36b", "#5fd16a", "#6fb6ff", "#ff9adf"], tiles = [], side = [];
  var pics = SHOTS.map(function (n) { return "../img/" + n + ".png"; });
  var pic = function () { return "url(" + pics[Math.random() * pics.length | 0] + ")"; };
  var wall = document.createElement("div");
  wall.className = "wall"; wall.setAttribute("aria-hidden", "true");
  document.body.insertBefore(wall, document.body.firstChild);
  function fill() {
    var t = 96, n = (Math.ceil(innerWidth / t) + 3) * (Math.ceil(innerHeight / t) + 1), mid = innerWidth / 2;
    while (tiles.length < n) { var e = document.createElement("i"); e.style.backgroundImage = pic(); wall.appendChild(e); tiles.push(e); }
    while (tiles.length > n) wall.removeChild(tiles.pop());
    side = tiles.filter(function (e) { var r = e.getBoundingClientRect(); return Math.abs(r.left + r.width / 2 - mid) > 470; });   /* only those beside the sheet are worth lighting */
  }
  fill(); addEventListener("resize", fill);
  fetch("records.json").then(function (r) { return r.json(); }).then(function (d) {
    var all = [];
    (d.packs || []).forEach(function (p) { (p.records || []).forEach(function (r) { all.push("cover/" + r.id + ".png"); }); });
    if (!all.length) return;
    pics = all;
    for (var i = all.length - 1; i > 0; i--) { var j = Math.random() * (i + 1) | 0, a = all[i]; all[i] = all[j]; all[j] = a; }
    var seen = side.slice(), rest = tiles.filter(function (e) { return side.indexOf(e) < 0; });
    for (i = seen.length - 1; i > 0; i--) { j = Math.random() * (i + 1) | 0; a = seen[i]; seen[i] = seen[j]; seen[j] = a; }
    seen.concat(rest).forEach(function (e, i) { e.style.backgroundImage = "url(" + all[i % all.length] + ")"; });   /* every cover at least once where it is seen, beside the sheet, if there is room */
  }).catch(function () {});
  if (!matchMedia("(prefers-reduced-motion: reduce)").matches) setInterval(function () {
    if (!side.length || document.hidden) return;
    var e = side[Math.random() * side.length | 0];
    if (Math.random() < 0.22) {
      e.classList.add("swap");
      setTimeout(function () { e.style.backgroundImage = pic(); e.classList.remove("swap"); }, 1600);
    } else {
      e.style.setProperty("--glow", GLOW[Math.random() * GLOW.length | 0]);
      e.classList.add("lit");
      setTimeout(function () { e.classList.remove("lit"); }, 1400 + Math.random() * 2200);
    }
  }, 260);

  var model = document.querySelector(".bar .model");
  if (model) model.insertAdjacentHTML("afterbegin",
    '<svg viewBox="0 0 100 70" aria-hidden="true" style="width:30px;height:auto;vertical-align:-5px;margin-right:6px">' +
    '<path fill="var(--leaf)" d="M50 52 C40 44 30 46 22 38 C26 34 24 28 18 26 C22 22 20 16 14 14 C26 10 40 18 46 30 C48 36 50 44 50 52Z"/>' +
    '<path fill="var(--leaf)" d="M50 52 C60 44 70 46 78 38 C74 34 76 28 82 26 C78 22 80 16 86 14 C74 10 60 18 54 30 C52 36 50 44 50 52Z"/>' +
    '<circle cx="44" cy="56" r="7" fill="var(--holly)"/><circle cx="56" cy="56" r="7" fill="var(--holly)"/><circle cx="50" cy="45" r="7" fill="var(--holly)"/></svg>');
})();
