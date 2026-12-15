#!/usr/bin/env python3
"""Icona 48x48 e banner 256x128 di GuessTheWord (project/meta/).

Disegna caselle colorate come quelle del gioco e la scritta con un font
a pixel 5x7. Usa solo la libreria standard di Python:
  python3 tools/grafica.py
"""

import struct
import zlib
from pathlib import Path

META = Path(__file__).resolve().parent.parent / "project" / "meta"

BG = (0x1B, 0x1E, 0x27)
BORDER = (0x45, 0x4B, 0x5A)
CORRECT = (0x2B, 0xA5, 0x8F)
PRESENT = (0xE3, 0xA2, 0x1A)
ABSENT = (0x3A, 0x3F, 0x4B)
WHITE = (0xFF, 0xFF, 0xFF)
GREY = (0x9A, 0xA0, 0xB0)

FONT = {
    "G": ["01110", "10001", "10000", "10111", "10001", "10001", "01110"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "W": ["10001", "10001", "10001", "10101", "10101", "10101", "01010"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "D": ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "C": ["01111", "10000", "10000", "10000", "10000", "10000", "01111"],
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    " ": ["00000"] * 7,
}


class Image:
    def __init__(self, w, h, color):
        self.w, self.h = w, h
        self.px = [color] * (w * h)

    def rect(self, x, y, w, h, color):
        for yy in range(max(0, y), min(self.h, y + h)):
            for xx in range(max(0, x), min(self.w, x + w)):
                self.px[yy * self.w + xx] = color

    def text(self, s, x, y, scale, color):
        for ch in s:
            for row, bits in enumerate(FONT[ch]):
                for col, bit in enumerate(bits):
                    if bit == "1":
                        self.rect(x + col * scale, y + row * scale, scale, scale, color)
            x += 6 * scale
        return x

    def tile(self, x, y, size, color, letter=None, scale=1):
        self.rect(x, y, size, size, color)
        if letter:
            lw, lh = 5 * scale, 7 * scale
            self.text(letter, x + (size - lw) // 2, y + (size - lh) // 2, scale, WHITE)

    def save(self, path):
        raw = b"".join(b"\x00" + bytes(v for p in self.px[y * self.w:(y + 1) * self.w] for v in p)
                       for y in range(self.h))

        def chunk(t, d):
            return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

        Path(path).write_bytes(b"\x89PNG\r\n\x1a\n"
                               + chunk(b"IHDR", struct.pack(">IIBBBBB", self.w, self.h, 8, 2, 0, 0, 0))
                               + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def text_width(s, scale):
    return len(s) * 6 * scale - scale


def icon():
    img = Image(48, 48, BG)
    # 3 righe di 3 caselle: la soluzione che si avvicina tentativo dopo tentativo.
    rows = [(ABSENT, PRESENT, ABSENT), (PRESENT, CORRECT, ABSENT), (CORRECT, CORRECT, CORRECT)]
    for r, colors in enumerate(rows):
        for c, color in enumerate(colors):
            img.tile(3 + c * 15, 3 + r * 15, 13, color)
    img.save(META / "icon.png")


def banner():
    img = Image(256, 128, BG)
    # Due righe di caselle: un tentativo e la parola indovinata.
    size, gap = 26, 4
    x0 = (256 - (5 * size + 4 * gap)) // 2
    for i, (letter, color) in enumerate(zip("PORTA", (ABSENT, ABSENT, CORRECT, CORRECT, CORRECT))):
        img.tile(x0 + i * (size + gap), 14, size, color, letter, 2)
    for i, letter in enumerate("CARTA"):
        img.tile(x0 + i * (size + gap), 46, size, CORRECT, letter, 2)
    title = "GUESS THE WORD"
    img.text(title, (256 - text_width(title, 2)) // 2, 90, 2, WHITE)
    img.rect(40, 112, 176, 1, BORDER)
    img.save(META / "banner.png")


if __name__ == "__main__":
    icon()
    banner()
    print("Scritti project/meta/icon.png e project/meta/banner.png")
