// Icone provvisorie della fase 11 (menu e interfaccia), come modelli ASCII nello stesso
// formato di tools/grafica.py: dopo l'approvazione si copiano li' e diventano PNG
// dell'atlante. Qui si disegnano in un <canvas> per vederle nelle schermate.
//
// Lettere: . trasparente, k contorno, a principale, b ombra, c luce, d/e accenti,
// colori fissi come grafica.py (w W s S x g G n N y o r u U p m t).
(function () {
  const FIXED = {
    w: [255, 255, 255], W: [200, 200, 208], s: [154, 154, 162], S: [94, 94, 104], x: [36, 28, 24],
    g: [92, 192, 74], G: [46, 122, 46], n: [168, 112, 64], N: [110, 71, 38], y: [248, 208, 48],
    o: [240, 138, 36], r: [224, 56, 56], u: [124, 200, 248], U: [46, 108, 208], p: [244, 140, 184],
    m: [142, 92, 200], t: [232, 208, 148],
  };

  function hex(h) { h = h.replace("#", ""); return [0, 2, 4].map(i => parseInt(h.substr(i, 2), 16)); }

  function rgb2hls(r, g, b) {
    r /= 255; g /= 255; b /= 255;
    const mx = Math.max(r, g, b), mn = Math.min(r, g, b), l = (mx + mn) / 2;
    if (mx === mn) return [0, l, 0];
    const d = mx - mn, s = l > 0.5 ? d / (2 - mx - mn) : d / (mx + mn);
    let h = mx === r ? (g - b) / d + (g < b ? 6 : 0) : mx === g ? (b - r) / d + 2 : (r - g) / d + 4;
    return [h / 6, l, s];
  }
  function hls2rgb(h, l, s) {
    if (!s) return [l, l, l].map(v => Math.round(v * 255));
    const q = l < 0.5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
    const f = t => { t = (t + 1) % 1; return t < 1 / 6 ? p + (q - p) * 6 * t : t < 1 / 2 ? q : t < 2 / 3 ? p + (q - p) * (2 / 3 - t) * 6 : p; };
    return [f(h + 1 / 3), f(h), f(h - 1 / 3)].map(v => Math.round(v * 255));
  }
  // Come shade() di grafica.py.
  function shade(c, f) {
    let [h, l, s] = rgb2hls(...c);
    if (f < 1) { l *= f; h = (h + 0.015) % 1; } else { l = Math.min(1, l + (1 - l) * (f - 1)); }
    return hls2rgb(h, l, s);
  }
  function palette(main, d, e) {
    const a = hex(main), pal = Object.assign({}, FIXED);
    Object.assign(pal, { a, b: shade(a, 0.72), c: shade(a, 1.45), k: shade(a, 0.38) });
    pal.d = d ? hex(d) : shade(a, 1.7);
    pal.e = e ? hex(e) : shade(a, 0.55);
    return pal;
  }

  // --- Menu della home (12x12, si disegnano a 24) ------------------------------------------
  const MENU = {
    fattoria: ["#c8463c", `
.....kk.....
...kkaakk...
..kaaaaaak..
.kaaawwaaak.
kaaaawwaaaak
.kaaaaaaaak.
.kawwwwwwak.
.kawkwwkwak.
.kawwkkwwak.
.kawkwwkwak.
.kawwwwwwak.
.kkkkkkkkkk.`],
    magazzino: ["#c99665", `
............
kkkkkkkkkkkk
kNccccccccNk
kNkkkkkkkkNk
kNaaaaabbkNk
kNaaaabbkaNk
kNaaabbkaaNk
kNaabbkaaaNk
kNabbkaaaaNk
kNkkkkkkkkNk
kNccccccccNk
kkkkkkkkkkkk`],
    mercato: ["#e2456a", `
.kkkkkkkkkk.
kaawwaawwaak
kaawwaawwaak
kaawwaawwaak
kkkkkkkkkkkk
.N........N.
.N........N.
.N.ry.gy..N.
kkkkkkkkkkkk
kNnnnnnnnnNk
kNnnnnnnnnNk
kkkkkkkkkkkk`],
    ordini: ["#e8dcc6", `
....kkkk....
.kkkkWWkkkk.
.kNNkkkkNNk.
.kNwwwwwwNk.
.kNwwwwwGNk.
.kNwwwwGwNk.
.kNwGwGwwNk.
.kNwwGwwwNk.
.kNwwwwwwNk.
.kNwSSSSwNk.
.kNNNNNNNNk.
.kkkkkkkkkk.`],
    agenzia: ["#8a6ad0", `
............
.kkkkkkkkkk.
kaaaaaaaaaak
kaaaakkaaaak
kwwwwwwwwwwk
kwwbwwSSSSwk
kwbbbwwwwwwk
kwbbbwSSSwwk
kwwwwwwwwwwk
kaaaaaaaaaak
.kkkkkkkkkk.
............`],
    banca: ["#3a9be0", `
.kkkkkkkkkk.
kbaaaaaaaabk
kaaakkkkaaak
kaakrrrrkaak
kakrrrrrrkak
kakkkwwkkkak
kakwwwwwwkak
kaakwwwwkaak
kaaakkkkaaak
kbaaaaaaaabk
.kkkkkkkkkk.
.kk......kk.`],
    diario: ["#b0703a", `
............
.kkkkkkkkk..
.kbaaaaaaak.
.kbacccccak.
.kbaaaaaaak.
.kbaaaaaaak.
.kbaayyaaak.
.kbaayyaaak.
.kbaaaaaaak.
.kbkkkkkkkk.
.kbwwwwwwwk.
..kkkkkkkk..`],
    posta: ["#f2d070", `
............
............
kkkkkkkkkkkk
kkwwwwwwwwkk
kwkwwwwwwkwk
kwwkwwwwkwwk
kwwwkrrkwwwk
kwwwwrrwwwwk
kwwwwwwwwwwk
kWWWWWWWWWWk
kkkkkkkkkkkk
............`],
  };

  // --- Interfaccia (12x12, a grandezza naturale) ------------------------------------------
  const UI = {
    orologio: ["#5a4a3a", `
....kkkk....
..kkwwwwkk..
.kwwwkwwwwk.
.kwwwkwwwwk.
kwwwwkwwwwwk
kwwwwkkkwwwk
kwwwwwwwwwwk
kwwwwwwwwwwk
.kwwwwwwwwk.
.kwwwwwwwwk.
..kkwwwwkk..
....kkkk....`],
    velocita: ["#8a5a10", `
............
............
.kk...kk....
.kyk..kyk...
..kyk..kyk..
...kyk..kyk.
...kyk..kyk.
..kyk..kyk..
.kyk..kyk...
.kk...kk....
............
............`],
    cesta: ["#6e4726", `
............
....kkkk....
...k....k...
..k......k..
kkkkkkkkkkkk
kNNNNNNNNNNk
.knnNnnNnnk.
.knnNnnNnnk.
.knnNnnNnnk.
..knnNnnNk..
..kkkkkkkk..
............`],
    energia: ["#6a5000", `
.....kkkk...
....kyyk....
...kyyk.....
..kyyk......
.kyykkkkk...
.kyyyyyyk...
..kkkyyk....
....kyk.....
...kyk......
...kk.......
............
............`],
    luna: ["#6a5000", `
............
....kkkk....
..kkyyk.....
.kyyyk......
.kyyk.......
kyyyk.......
kyyyk.......
kyyyyk...kk.
.kyyyykkkyk.
.kkyyyyyyk..
...kkkkkk...
............`],
    spunta: ["#1e5a2e", `
............
............
..........kk
.........kgk
........kgk.
kk.....kgk..
kgk...kgk...
.kgk.kgk....
..kgkgk.....
...kgk......
....k.......
............`],
    pausa: ["#4a4038", `
............
............
..kkk..kkk..
..kSk..kSk..
..kSk..kSk..
..kSk..kSk..
..kSk..kSk..
..kSk..kSk..
..kSk..kSk..
..kkk..kkk..
............
............`],
    chiave: ["#3a3a44", `
........k.k.
.......kWkWk
.......kWWWk
......kWWWk.
.....kWWkk..
....kWWk....
...kWWk.....
..kWWk......
.kWWk.......
.kWk........
..k.........
............`],
    attenzione: ["#6a4a00", `
.....kk.....
....kyyk....
....kyyk....
...kyxxyk...
...kyxxyk...
..kyyxxyyk..
..kyyxxyyk..
.kyyyyyyyyk.
.kyyyxxyyyk.
kyyyyyyyyyyk
kkkkkkkkkkkk
............`],
    lucchetto: ["#3a3a44", `
............
....kkkk....
...kSSSSk...
...kS..Sk...
...kS..Sk...
..kkkkkkkk..
..kyyyyyyk..
..kyyxxyyk..
..kyyxxyyk..
..kyyyyyyk..
..kkkkkkkk..
............`],
    scudo: ["#1a3a7a", `
............
.kkkkkkkkkk.
.kUUUUuuuuk.
.kUUUUuuuuk.
.kUUUUuuuuk.
.kUUUUuuuuk.
..kUUUuuuk..
..kUUUuuuk..
...kUUuuk...
....kUuk....
.....kk.....
............`],
    coda: ["#4a4038", `
............
kkkkkkkkkk..
kwwwwwwwwk..
kkkkkkkkkk..
............
kkkkkkkkkk..
kwwwwwwwwk..
kkkkkkkkkk..
............
kkkkkkkkkk..
kwwwwwwwwk..
kkkkkkkkkk..`],
    moneta: ["#6a4a00", `
...kkkkkk...
.kkyyyyyykk.
.kyywwyyyok.
kyywyyyyyyok
kyyyyyyyyyok
kyyyyyyyyyok
kyyyyyyyyyok
kyyyyyyyyyok
.kyyyyyyyok.
.kkooooookk.
...kkkkkk...
............`],
    stella: ["#6a4a00", `
............
.....kk.....
....kyyk....
kkkkkyykkkkk
kyyyyyyyyyyk
.kyyyyyyyyk.
..kyyyyyyk..
..kyyyyyyk..
.kyyykkyyyk.
.kyyk..kyyk.
.kkk....kkk.
............`],
    pokedollaro: ["#6a4a00", `
............
.kkkkkkk....
.kyyyyyyk...
.kyykkkyyk..
.kyyk..kyk..
.kyykkkyyk..
kkyyyyyykkk.
kyyyyyyyyyk.
kkyykkkkkkk.
.kyyk.......
.kkkk.......
............`],
  };

  // --- Pokemon senza ROM (12x12, a 24): silhouette su disco del colore del tipo --------------
  const MON = {
    ball: ["#e03838", `
....kkkk....
..kkaaaakk..
.kaacaaaaak.
.kacaaaaaak.
kaaaaaaaaaak
kkkkkwwkkkkk
kwwwkwwkwwwk
kwwwwkkwwwwk
.kwwwwwwwwk.
.kwwwwwwwwk.
..kkwwwwkk..
....kkkk....`],
    uovo: ["#f4ecd0", `
....kkkk....
...kaaaak...
..kacaaaak..
..kcaaggak..
.kaaaggaaak.
.kaaaaaaaak.
.kagaaaaaak.
kaggaaaagaak
kaaaaaaggaak
.kaaaaaaaak.
..kkaaaakk..
....kkkk....`],
  };

  function draw(text, pal, scale) {
    const rows = text.trim().split("\n").map(r => r.trim());
    const c = document.createElement("canvas");
    c.width = 12 * scale; c.height = rows.length * scale;
    const g = c.getContext("2d");
    rows.forEach((row, y) => [...row].forEach((ch, x) => {
      if (ch === ".") return;
      const col = pal[ch];
      if (!col) { console.warn("colore sconosciuto", ch); return; }
      g.fillStyle = `rgb(${col.join(",")})`;
      g.fillRect(x * scale, y * scale, scale, scale);
    }));
    rows.forEach((r, i) => { if (r.length !== 12) console.warn("riga di lunghezza", r.length, i, text); });
    return c.toDataURL();
  }

  const cache = {};
  function url(set, name, scale) {
    const key = set + name + scale;
    if (!cache[key]) {
      const src = { menu: MENU, ui: UI, mon: MON }[set][name];
      if (!src) return "";
      cache[key] = draw(src[1], palette(src[0]), scale);
    }
    return cache[key];
  }

  window.ICONE = {
    MENU: Object.keys(MENU), UI: Object.keys(UI), MON: Object.keys(MON),
    // <img> pronto: set = "menu" | "ui" | "mon"; scala 1 o 2.
    img(set, name, scale = set === "ui" ? 1 : 2, extra = "") {
      return `<img src="${url(set, name, scale)}" width="${12 * scale}" height="${12 * scale}" alt="${name}" ${extra}>`;
    },
  };
})();
