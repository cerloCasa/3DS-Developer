#!/usr/bin/env python3
"""Disegna icona (48x48) e banner (256x128) della Pokebanca.

Grafica originale: la porta blindata di un caveau con la ruota di apertura,
nessun asset dei giochi Pokemon. Disegna a risoluzione 8x e riduce, per
avere bordi morbidi anche a 48 pixel.

Uso: python3 scripts/make_art.py   (scrive meta/icon.png e meta/banner.png)
Serve Pillow (pip install pillow).
"""

import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SS = 8  # supersampling
META = Path(__file__).resolve().parent.parent / "meta"
FONT_DIRS = [Path("C:/Windows/Fonts"), Path("/usr/share/fonts/truetype/dejavu")]

NAVY = (22, 30, 58)
TEAL = (24, 118, 140)
STEEL_LIGHT = (205, 214, 226)
STEEL = (150, 162, 180)
STEEL_DARK = (78, 88, 108)
GOLD = (246, 196, 64)
GOLD_DARK = (176, 120, 28)
RED = (226, 60, 64)
WHITE = (255, 255, 255)


def font(names, size):
    for d in FONT_DIRS:
        for n in names:
            p = d / n
            if p.exists():
                return ImageFont.truetype(str(p), size)
    return ImageFont.load_default()


def fit_font(d, text, names, size, max_width):
    """Il font piu' grande (fino a `size`) con cui `text` sta in `max_width`."""
    while size > 8:
        f = font(names, size)
        if d.textlength(text, font=f) <= max_width:
            return f
        size -= SS
    return font(names, size)


def gradient(w, h, top, bottom):
    img = Image.new("RGBA", (w, h))
    px = img.load()
    for y in range(h):
        t = y / max(1, h - 1)
        c = tuple(round(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,)
        for x in range(w):
            px[x, y] = c
    return img


def circle(d, cx, cy, r, **kw):
    d.ellipse((cx - r, cy - r, cx + r, cy + r), **kw)


def vault(d, cx, cy, r):
    """Porta del caveau centrata in (cx, cy) con raggio r (in pixel supersampled)."""
    # Ombra e telaio
    circle(d, cx + r * 0.06, cy + r * 0.08, r, fill=(0, 0, 0, 90))
    circle(d, cx, cy, r, fill=STEEL_DARK)
    circle(d, cx, cy, r * 0.90, fill=STEEL)
    # Riflesso in alto a sinistra
    d.pieslice((cx - r * 0.90, cy - r * 0.90, cx + r * 0.90, cy + r * 0.90), 160, 290, fill=STEEL_LIGHT)
    circle(d, cx, cy, r * 0.80, fill=STEEL)
    # Bulloni sul bordo
    for i in range(12):
        a = 2 * math.pi * i / 12
        circle(d, cx + math.cos(a) * r * 0.85, cy + math.sin(a) * r * 0.85, r * 0.045, fill=STEEL_DARK)
    # Anello interno
    circle(d, cx, cy, r * 0.62, fill=STEEL_DARK)
    circle(d, cx, cy, r * 0.56, fill=(58, 66, 86))
    # Ruota d'apertura dorata: 3 razze (6 bracci) con pomelli
    w = r * 0.09
    for i in range(3):
        a = math.pi / 6 + math.pi * i / 3
        dx, dy = math.cos(a) * r * 0.48, math.sin(a) * r * 0.48
        d.line((cx - dx, cy - dy, cx + dx, cy + dy), fill=GOLD_DARK, width=round(w * 1.4))
        d.line((cx - dx, cy - dy, cx + dx, cy + dy), fill=GOLD, width=round(w))
        for s in (-1, 1):
            circle(d, cx + s * dx, cy + s * dy, r * 0.085, fill=GOLD_DARK)
            circle(d, cx + s * dx, cy + s * dy, r * 0.06, fill=GOLD)
    # Mozzo: bottone rosso e bianco
    circle(d, cx, cy, r * 0.22, fill=GOLD_DARK)
    circle(d, cx, cy, r * 0.18, fill=WHITE)
    d.pieslice((cx - r * 0.18, cy - r * 0.18, cx + r * 0.18, cy + r * 0.18), 180, 360, fill=RED)
    circle(d, cx, cy, r * 0.07, fill=GOLD_DARK)
    circle(d, cx, cy, r * 0.045, fill=WHITE)


def rounded_mask(w, h, radius):
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, w - 1, h - 1), radius, fill=255)
    return m


def make_icon():
    W = H = 48 * SS
    bg = gradient(W, H, TEAL, NAVY)
    d = ImageDraw.Draw(bg)
    vault(d, W / 2, H / 2, W * 0.42)
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    out.paste(bg, (0, 0), rounded_mask(W, H, W * 0.18))
    out.resize((48, 48), Image.LANCZOS).save(META / "icon.png")


def make_banner():
    W, H = 256 * SS, 128 * SS
    img = gradient(W, H, TEAL, NAVY)
    d = ImageDraw.Draw(img)
    # Righe di "box" stilizzati sullo sfondo, a destra
    for row in range(3):
        for col in range(6):
            x = W * 0.50 + col * W * 0.075
            y = H * 0.66 + row * H * 0.10
            d.rounded_rectangle((x, y, x + W * 0.06, y + H * 0.075), radius=SS * 2,
                                fill=(255, 255, 255, 40) if (row + col) % 3 else (246, 196, 64, 120))
    img = Image.alpha_composite(Image.new("RGBA", (W, H), (0, 0, 0, 0)), img)
    d = ImageDraw.Draw(img)
    vault(d, W * 0.24, H * 0.50, H * 0.40)

    tx = W * 0.47
    max_w = W - tx - W * 0.04
    title = fit_font(d, "Pokébanca", ["seguibl.ttf", "segoeuib.ttf", "DejaVuSans-Bold.ttf"], 30 * SS, max_w)
    sub = fit_font(d, "La tua banca Pokémon", ["segoeuib.ttf", "DejaVuSans-Bold.ttf"], 12 * SS, max_w)
    d.text((tx + SS * 1.5, H * 0.18 + SS * 1.5), "Pokébanca", font=title, fill=(0, 0, 0, 120))
    d.text((tx, H * 0.18), "Pokébanca", font=title, fill=WHITE)
    d.text((tx + SS, H * 0.47), "La tua banca Pokémon", font=sub, fill=GOLD)

    img.convert("RGB").resize((256, 128), Image.LANCZOS).save(META / "banner.png")


if __name__ == "__main__":
    make_icon()
    make_banner()
    print("Scritti meta/icon.png e meta/banner.png")
