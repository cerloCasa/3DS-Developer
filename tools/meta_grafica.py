#!/usr/bin/env python3
"""Icona e banner della Pokefattoria (fase 10).

Disegnati qui in pixel art, riusando i modelli dei luoghi di tools/grafica.py: niente
immagini prese da altri giochi. Da lanciare dalla radice della repo:  py -3 tools/meta_grafica.py
    project/meta/icon.png     48x48  (menu HOME e Homebrew Launcher)
    project/meta/banner.png   256x128 (banner del .cia e immagine del README)
Serve Pillow.
"""
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import grafica as G  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
META = ROOT / "project" / "meta"

OUTLINE = (0x2A, 0x1A, 0x10)
WHITE = (0xFF, 0xFF, 0xFF)
SKY_TOP, SKY_LOW = (0x4E, 0x9C, 0xE6), (0xC4, 0xE8, 0xFF)
HILL, HILL_DARK = (0x7C, 0xC8, 0x5C), (0x5A, 0xA8, 0x46)
GRASS, GRASS_DARK = (0x5C, 0xC0, 0x4A), (0x46, 0x9E, 0x3A)
SOIL, SOIL_DARK = (0xA8, 0x70, 0x40), (0x80, 0x52, 0x2C)
SUN, SUN_RIM = (0xFF, 0xE0, 0x50), (0xF8, 0xB8, 0x30)

# Carattere 5x9 per il titolo: due righe sopra per accenti e aste.
FONT = {
    "P": [".....", ".....", "####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    "o": [".....", ".....", ".....", ".....", ".###.", "#...#", "#...#", "#...#", ".###."],
    "k": [".....", ".....", "#....", "#....", "#..#.", "#.#..", "##...", "#.#..", "#..#."],
    "é": [".....", "...#.", "..#..", ".....", ".###.", "#...#", "#####", "#....", ".###."],
    "f": [".....", ".....", "..##.", ".#...", ".#...", "####.", ".#...", ".#...", ".#..."],
    "a": [".....", ".....", ".....", ".....", ".###.", "....#", ".####", "#...#", ".####"],
    "t": [".....", ".....", ".#...", ".#...", "####.", ".#...", ".#...", ".#..#", "..##."],
    "r": [".....", ".....", ".....", ".....", "#.##.", "##..#", "#....", "#....", "#...."],
    "i": ["...", "...", ".#.", "...", "##.", ".#.", ".#.", ".#.", "###"],
}


def lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def sky(img, top, bottom, rows):
    px = img.load()
    for y in range(rows):
        # A fasce di 4 pixel, come un cielo da GBA.
        c = lerp(SKY_TOP, SKY_LOW, (y // 4 * 4) / max(rows - 1, 1))
        for x in range(img.width):
            px[x, y] = c + (255,)


def disc(img, cx, cy, r, fill, rim):
    px = img.load()
    for y in range(cy - r - 1, cy + r + 2):
        for x in range(cx - r - 1, cx + r + 2):
            if not (0 <= x < img.width and 0 <= y < img.height):
                continue
            d = (x - cx) ** 2 + (y - cy) ** 2
            if d <= r * r:
                px[x, y] = (fill if d < (r - 1) ** 2 else rim) + (255,)


def cloud(img, x, y, w):
    """Nuvola a gradini: tre bolle bianche con la base grigia."""
    px = img.load()
    parts = [(x, y + 4, w, 5), (x + w // 5, y + 1, w * 3 // 5, 5), (x + w // 3, y - 2, w // 3, 5)]
    for (bx, by, bw, bh) in parts:
        for yy in range(by, by + bh):
            for xx in range(bx, bx + bw):
                if 0 <= xx < img.width and 0 <= yy < img.height:
                    px[xx, yy] = (G.FIXED["W"] if yy == y + 8 else WHITE) + (255,)


def hills(img, base, amp, period, phase, color, dark):
    import math
    px = img.load()
    for x in range(img.width):
        top = base - round(amp * (0.5 + 0.5 * math.sin((x + phase) * 2 * math.pi / period)))
        for y in range(top, img.height):
            px[x, y] = (dark if y == top else color) + (255,)


def ground(img, top, scale):
    px = img.load()
    for y in range(top, img.height):
        for x in range(img.width):
            band = ((y - top) // (2 * scale)) % 2
            c = GRASS if band == 0 else GRASS_DARK
            if y == top:
                c = GRASS_DARK
            px[x, y] = c + (255,)


def furrows(img, x0, x1, top, bottom, scale):
    """Campo arato con file di germogli."""
    px = img.load()
    for y in range(top, bottom):
        row = (y - top) // (2 * scale)
        for x in range(x0, x1):
            c = SOIL if row % 2 == 0 else SOIL_DARK
            if row % 2 == 0 and ((x - x0) // (2 * scale)) % 3 == 1 and (y - top) % (2 * scale) < scale:
                c = G.FIXED["g"]
            px[x, y] = c + (255,)


def place(name, scale):
    tmpl, main_c, *acc = G.PLACES[name]
    return G.render(G.grid(G.P[tmpl], 16, tmpl), G.palette(main_c, *acc), scale)


def text(img, s, x, y, scale):
    """Titolo bianco con contorno scuro (anche in diagonale)."""
    glyphs = [FONT[ch] for ch in s]
    mask = set()
    cx = 0
    for g in glyphs:
        for gy, row in enumerate(g):
            for gx, ch in enumerate(row):
                if ch == "#":
                    mask.add((cx + gx, gy))
        cx += len(g[0]) + 1
    px = img.load()

    def put(lx, ly, c):
        for dy in range(scale):
            for dx in range(scale):
                X, Y = x + lx * scale + dx, y + ly * scale + dy
                if 0 <= X < img.width and 0 <= Y < img.height:
                    px[X, Y] = c + (255,)

    for (lx, ly) in mask:
        for ox in (-1, 0, 1):
            for oy in (-1, 0, 1, 2):
                if (lx + ox, ly + oy) not in mask:
                    put(lx + ox, ly + oy, OUTLINE)
    for (lx, ly) in mask:
        put(lx, ly, WHITE)
    return (cx - 1) * scale


def text_width(s, scale):
    return (sum(len(FONT[ch][0]) + 1 for ch in s) - 1) * scale


def banner():
    img = Image.new("RGBA", (256, 128), (0, 0, 0, 255))
    sky(img, SKY_TOP, SKY_LOW, 128)
    cloud(img, 150, 48, 34)
    cloud(img, 214, 40, 28)
    hills(img, 84, 14, 150, 20, HILL, HILL_DARK)
    ground(img, 92, 2)
    furrows(img, 150, 256, 100, 128, 2)
    # Luoghi in fila sul prato (modelli 16x16 disegnati x3).
    for name, x, y in (("eolico", 4, 46), ("pensione", 52, 50), ("silo", 100, 50)):
        im = place(name, 3)
        img.paste(im, (x, y), im)
    for name, x, y in (("orto", 168, 70), ("frutteto", 208, 64)):
        im = place(name, 2)
        img.paste(im, (x, y), im)
    title = "Pokéfattoria"
    scale = 3
    text(img, title, (256 - text_width(title, scale)) // 2, 9, scale)
    return img.convert("RGB")


def icon():
    img = Image.new("RGBA", (48, 48), (0, 0, 0, 255))
    sky(img, SKY_TOP, SKY_LOW, 48)
    disc(img, 38, 9, 6, SUN, SUN_RIM)
    hills(img, 30, 4, 40, 6, HILL, HILL_DARK)
    ground(img, 38, 1)
    barn = place("pensione", 2)  # 32x32
    img.paste(barn, (8, 12), barn)
    return img.convert("RGB")


def main():
    banner().save(META / "banner.png")
    icon().save(META / "icon.png")
    prev = Image.new("RGB", (256 * 2 + 48 * 4 + 24, 256), (0xFF, 0xF8, 0xEC))
    prev.paste(Image.open(META / "banner.png").resize((512, 256), Image.NEAREST), (0, 0))
    prev.paste(Image.open(META / "icon.png").resize((192, 192), Image.NEAREST), (536, 32))
    prev.save(ROOT / "tools" / "anteprima_meta.png")
    print("scritti project/meta/banner.png e icon.png (anteprima in tools/anteprima_meta.png)")


if __name__ == "__main__":
    main()
