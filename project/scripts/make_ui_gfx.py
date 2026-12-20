#!/usr/bin/env python3
"""Genera la grafica dell'interfaccia (gfx/ui/*.png + gfx/uisheet.t3s).

Le icone sono gli SVG originali del prototipo (prototype/ui-fase2.html):
glifi dei tipi, scintilla del cromatico, emblemi dei giochi. Lo script li
dispone in una pagina HTML, la fotografa con Chrome headless su sfondo
trasparente e ritaglia ogni icona alla dimensione usata sul 3DS.

Uso (da project/):  py -3 scripts/make_ui_gfx.py
I PNG generati vanno nella repo: Chrome serve solo per rigenerarli.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
PROTO = ROOT / "prototype" / "ui-fase2.html"
OUT = ROOT / "gfx" / "ui"
T3S = ROOT / "gfx" / "uisheet.t3s"

CHROME_CANDIDATES = [
    r"C:\Program Files\Google\Chrome\Application\chrome.exe",
    r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
    r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
    "google-chrome", "chromium", "chromium-browser",
]

# Ordine dei tipi = numerazione CFRU usata dal codice C (vedi ui.c).
TYPES = ["Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
         "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy"]
TYPE_SIZES = [18, 14, 11]
EMBLEM_SIZES = [96, 30, 14]

# Disegni originali aggiuntivi (non nel prototipo come SVG).
EXTRA_EMBLEMS = {
    "generic": '<svg viewBox="0 0 64 64"><path d="M12 6 H44 L52 14 V58 H12 Z" fill="#24345e" stroke="#9eadcc" stroke-width="3" stroke-linejoin="round"/>'
               '<rect x="19" y="16" width="26" height="22" rx="2" fill="#16203f" stroke="#9eadcc" stroke-width="2"/>'
               '<path d="M20 50 h4 M28 50 h4 M36 50 h4" stroke="#f6c440" stroke-width="3"/></svg>',
}
DISC = '<svg viewBox="0 0 64 64"><circle cx="32" cy="32" r="31" fill="#fff"/></svg>'
# Meta' in basso a destra del disco (diagonale a 135 gradi), da colorare col secondo tipo.
DISC_HALF = '<svg viewBox="0 0 64 64"><clipPath id="h"><path d="M64 0 L64 64 L0 64 Z"/></clipPath><circle cx="32" cy="32" r="31" fill="#fff" clip-path="url(#h)"/></svg>'
# Caveau della banca: disegno originale.
VAULT = ('<svg viewBox="0 0 32 32"><rect x="3" y="5" width="26" height="22" rx="3" fill="#24345e" stroke="#9eadcc" stroke-width="2"/>'
         '<circle cx="16" cy="16" r="7" fill="none" stroke="#f6c440" stroke-width="2"/><circle cx="16" cy="16" r="2" fill="#f6c440"/>'
         '<path d="M16 9v3M16 20v3M9 16h3M20 16h3" stroke="#f6c440" stroke-width="2"/><rect x="6" y="27" width="4" height="2" fill="#9eadcc"/><rect x="22" y="27" width="4" height="2" fill="#9eadcc"/></svg>')
# Categorie delle mosse: disegni originali (cerchio colorato + glifo bianco, come i tipi).
CATEGORY_SIZES = [18]
CATEGORIES = {
    "physical": ("#e8603c", '<path d="M8 1.5 9.4 5.2 13.2 3.6 11.3 7.2 14.8 9 10.9 9.9 11.6 13.9 8 11.6 4.4 13.9 5.1 9.9 1.2 9 4.7 7.2 2.8 3.6 6.6 5.2Z" fill="#fff"/>'),
    "special": ("#4a7fd6", '<circle cx="8" cy="8" r="5.6" fill="none" stroke="#fff" stroke-width="1.7"/><circle cx="8" cy="8" r="2.4" fill="#fff"/>'),
    "status": ("#8f97a8", '<circle cx="8" cy="8" r="5" fill="none" stroke="#fff" stroke-width="2.2"/>'),
}
LOCK = ('<svg viewBox="0 0 16 16"><path d="M4.5 7V5a3.5 3.5 0 0 1 7 0v2" fill="none" stroke="#9eadcc" stroke-width="1.8"/>'
        '<rect x="3" y="7" width="10" height="7.5" rx="1.5" fill="#9eadcc"/></svg>')


def js_object(html, name):
    """Estrae `const NAME = {...};` dal prototipo come dizionario Python."""
    m = re.search(r"const " + name + r" = (\{.*?\n\});", html, re.S)
    if not m:
        sys.exit(f"{name} non trovato nel prototipo")
    body = m.group(1)
    out = {}
    for key, quote, val in re.findall(r"(\w+):\s*([`'\"])(.*?)\2\s*,?\s*$", body, re.S | re.M):
        out[key] = val
    # Valori su piu' righe (template string).
    for key, val in re.findall(r"(\w+):\s*`(.*?)`", body, re.S):
        out[key] = val
    return out


def find_chrome():
    for c in CHROME_CANDIDATES:
        if os.path.isabs(c) and os.path.exists(c):
            return c
        if not os.path.isabs(c) and shutil.which(c):
            return shutil.which(c)
    sys.exit("Chrome/Edge non trovato: serve per fotografare gli SVG")


def main():
    html = PROTO.read_text(encoding="utf-8")
    colors = dict(re.findall(r'(\w+): "(#[0-9a-f]{6})"', re.search(r"const TYPE_COLORS = \{(.*?)\};", html, re.S).group(1)))
    glyphs = js_object(html, "TYPE_GLYPHS")
    emblems = js_object(html, "EMBLEMS")
    emblems.update(EXTRA_EMBLEMS)
    sparkle = re.search(r'const SPARKLE = `<span[^>]*>(.*?)</span>`', html, re.S).group(1)

    # Elenco (nome, dimensione, html interno) da impaginare.
    items = []
    for t in TYPES:
        for s in TYPE_SIZES:
            inner = (f'<div style="width:{s}px;height:{s}px;border-radius:50%;background:{colors[t]};'
                     f'box-shadow:inset 0 -1px 0 #0004;display:grid;place-items:center">'
                     f'<svg viewBox="0 0 16 16" style="width:72%;height:72%;display:block">{glyphs[t]}</svg></div>')
            items.append((f"type{s}_{t.lower()}", s, s, inner))
    for c, (color, glyph) in CATEGORIES.items():
        for s in CATEGORY_SIZES:
            inner = (f'<div style="width:{s}px;height:{s}px;border-radius:50%;background:{color};'
                     f'box-shadow:inset 0 -1px 0 #0004;display:grid;place-items:center">'
                     f'<svg viewBox="0 0 16 16" style="width:72%;height:72%;display:block">{glyph}</svg></div>')
            items.append((f"cat{s}_{c}", s, s, inner))
    for s in (16, 10):
        items.append((f"shiny{s}", s, s, sparkle.replace("<svg ", f'<svg style="width:{s}px;height:{s}px;display:block;filter:drop-shadow(0 0 1px #000)" ')))
    for g, svg in emblems.items():
        for s in EMBLEM_SIZES:
            items.append((f"emblem{s}_{g}", s, s, svg.replace("<svg ", f'<svg style="width:{s}px;height:{s}px;display:block" ')))
    for name, svg, s in (("disc", DISC, 64), ("disc_half", DISC_HALF, 64), ("vault", VAULT, 32), ("lock", LOCK, 9)):
        items.append((name, s, s, svg.replace("<svg ", f'<svg style="width:{s}px;height:{s}px;display:block" ')))

    # Impaginazione a righe con 4 px di margine (niente sbavature fra icone).
    W, x, y, row_h, boxes, divs = 1024, 4, 4, 0, {}, []
    for name, w, h, inner in items:
        if x + w + 4 > W:
            x, y, row_h = 4, y + row_h + 4, 0
        boxes[name] = (x, y, w, h)
        divs.append(f'<div style="position:absolute;left:{x}px;top:{y}px;width:{w}px;height:{h}px">{inner}</div>')
        x += w + 4
        row_h = max(row_h, h)
    H = y + row_h + 4
    page = ('<!DOCTYPE html><html><head><meta charset="utf-8"><style>html,body{margin:0;background:transparent}'
            '*{box-sizing:border-box}</style></head><body>' + "".join(divs) + "</body></html>")

    chrome = find_chrome()
    with tempfile.TemporaryDirectory() as tmp:
        src, shot = Path(tmp) / "atlas.html", Path(tmp) / "atlas.png"
        src.write_text(page, encoding="utf-8")
        subprocess.run([chrome, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1",
                        f"--window-size={W},{H}", "--default-background-color=00000000",
                        f"--screenshot={shot}", src.as_uri()], check=True, capture_output=True)
        atlas = Image.open(shot).convert("RGBA")

    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    names = []
    for name, (x, y, w, h) in boxes.items():
        atlas.crop((x, y, x + w, y + h)).save(OUT / f"{name}.png")
        names.append(name)

    T3S.write_text("--atlas -f rgba8888 -z auto\n" + "".join(f"ui/{n}.png\n" for n in names), encoding="utf-8")
    print(f"{len(names)} immagini in {OUT.relative_to(ROOT)}, elenco in {T3S.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
