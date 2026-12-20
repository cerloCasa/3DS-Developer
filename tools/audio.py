#!/usr/bin/env python3
"""Musica e suoni della Pokefattoria (fase 10), composti e sintetizzati qui.

Chiptune originale: onde quadre per melodia e arpeggi, triangolo per il basso, rumore per
i piatti, come un chip da console portatile. Solo libreria standard. Dalla radice della
repo:  py -3 tools/audio.py
    project/romfs/audio/musica.wav      tema della fattoria, 16 battute in loop
    project/romfs/audio/<suono>.wav     raccolta, vendita, ordine, schiusa, leggendario
    project/meta/banner.wav             sigla del banner del .cia (meno di 3 secondi)
Tutto in WAV PCM 16 bit mono a 22.050 Hz (quello che vuole ndsp e bannertool).
"""
import math
import struct
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
AUDIO = ROOT / "project" / "romfs" / "audio"
META = ROOT / "project" / "meta"
RATE = 22050

NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def freq(note):
    """'C5', 'F#4', 'Bb3' -> Hz (A4 = 440)."""
    name, rest = note[0], note[1:]
    semi = NAMES[name]
    if rest[0] in "#b":
        semi += 1 if rest[0] == "#" else -1
        rest = rest[1:]
    n = semi + 12 * (int(rest) + 1)
    return 440.0 * 2 ** ((n - 69) / 12)


# --- Strumenti ------------------------------------------------------------------------------

def square(f, t, duty=0.5):
    return 1.0 if (f * t) % 1.0 < duty else -1.0


def triangle(f, t):
    p = (f * t) % 1.0
    return 4 * p - 1 if p < 0.5 else 3 - 4 * p


class Noise:
    """Rumore a registro di scorrimento (15 bit), come i chip delle vecchie console."""

    def __init__(self):
        self.reg = 0x7FFF

    def step(self):
        bit = (self.reg ^ (self.reg >> 1)) & 1
        self.reg = (self.reg >> 1) | (bit << 14)
        return 1.0 if self.reg & 1 else -1.0


def env(i, n, attack=0.004, release=0.03, sustain=0.75, decay=0.06):
    """Inviluppo ADSR su n campioni (tempi in secondi)."""
    t = i / RATE
    a, d, r = attack, decay, release
    if t < a:
        return t / a
    if t < a + d:
        return 1 - (1 - sustain) * (t - a) / d
    left = (n - i) / RATE
    if left < r:
        return sustain * max(left, 0) / r
    return sustain


def add(buf, start, samples):
    for k, v in enumerate(samples):
        if 0 <= start + k < len(buf):
            buf[start + k] += v


def tone(note, dur, vol, kind="square", duty=0.5, vibrato=0.0, **kw):
    n = int(dur * RATE)
    if note is None:
        return [0.0] * n
    f = freq(note)
    out = []
    for i in range(n):
        t = i / RATE
        ff = f * (1 + vibrato * math.sin(2 * math.pi * 5.5 * t) * min(t / 0.15, 1)) if vibrato else f
        s = square(ff, t, duty) if kind == "square" else triangle(ff, t)
        out.append(s * vol * env(i, n, **kw))
    return out


def hat(dur, vol, noise):
    n = int(dur * RATE)
    return [noise.step() * vol * math.exp(-i / (RATE * 0.012)) for i in range(n)]


def to_wav(path, buf, peak=0.85):
    m = max(1e-9, max(abs(x) for x in buf))
    g = min(1.0, peak / m) if m > peak else 1.0
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, x * g)) * 32767)) for x in buf))
    return len(buf) / RATE


# --- Tema della fattoria --------------------------------------------------------------------

BPM = 112
EIGHTH = 60 / BPM / 2
# (accordo, melodia in ottavi: nota o None per la pausa)
SONG = [
    ("C", [("E5", 2), ("G5", 2), ("C6", 2), ("G5", 2)]),
    ("Am", [("A5", 3), ("G5", 1), ("E5", 4)]),
    ("F", [("F5", 2), ("A5", 2), ("C6", 2), ("A5", 2)]),
    ("G", [("G5", 6), (None, 2)]),
    ("C", [("E5", 2), ("G5", 2), ("C6", 2), ("D6", 2)]),
    ("Am", [("E6", 3), ("D6", 1), ("C6", 2), ("A5", 2)]),
    ("F", [("A5", 2), ("G5", 2), ("F5", 2), ("D5", 2)]),
    ("G", [("G5", 4), ("B4", 2), ("D5", 2)]),
    ("F", [("C5", 1), ("D5", 1), ("F5", 2), ("F5", 2), ("A5", 2)]),
    ("G", [("B4", 1), ("D5", 1), ("G5", 2), ("G5", 2), ("B5", 2)]),
    ("Em", [("E5", 2), ("G5", 2), ("B5", 3), ("A5", 1)]),
    ("Am", [("A5", 6), (None, 2)]),
    ("F", [("F5", 2), ("A5", 2), ("C6", 2), ("A5", 2)]),
    ("G", [("B5", 2), ("D6", 2), ("B5", 2), ("G5", 2)]),
    ("C", [("C6", 3), ("B5", 1), ("A5", 2), ("G5", 2)]),
    ("G", [("D5", 2), ("G5", 2), ("B5", 4)]),
]
CHORDS = {
    "C": ["C4", "E4", "G4"], "Am": ["A3", "C4", "E4"], "F": ["F3", "A3", "C4"],
    "G": ["G3", "B3", "D4"], "Em": ["E3", "G3", "B3"],
}
BASS = {"C": ("C3", "G2"), "Am": ("A2", "E2"), "F": ("F2", "C3"), "G": ("G2", "D3"), "Em": ("E2", "B2")}


def music():
    bar = 8 * EIGHTH
    buf = [0.0] * int(len(SONG) * bar * RATE)
    noise = Noise()
    for b, (chord, mel) in enumerate(SONG):
        t0 = b * bar
        # Melodia: quadra al 50%, un filo di vibrato sulle note lunghe.
        t = t0
        for note, eighths in mel:
            d = eighths * EIGHTH
            add(buf, int(t * RATE), tone(note, d * 0.95, 0.16, duty=0.5, vibrato=0.004 if eighths >= 3 else 0,
                                         release=0.04))
            t += d
        # Arpeggio in sedicesimi, quadra stretta e piano.
        notes = CHORDS[chord]
        for k in range(16):
            n = notes[k % 3] if k % 4 != 3 else notes[1]
            add(buf, int((t0 + k * EIGHTH / 2) * RATE), tone(n, EIGHTH / 2 * 0.9, 0.05, duty=0.125, release=0.01))
        # Basso: fondamentale e quinta in quarti, triangolo.
        root, fifth = BASS[chord]
        for k in range(4):
            add(buf, int((t0 + k * 2 * EIGHTH) * RATE),
                tone(root if k % 2 == 0 else fifth, 2 * EIGHTH * 0.85, 0.30, kind="triangle", release=0.02))
        # Piatti sui contrattempi.
        for k in range(8):
            if k % 2 == 1:
                add(buf, int((t0 + k * EIGHTH) * RATE), hat(0.05, 0.05, noise))
    return buf


# --- Suoni ----------------------------------------------------------------------------------

def seq(notes, vol=0.3, duty=0.5, gap=0.0, **kw):
    out = []
    for note, d in notes:
        out += tone(note, d, vol, duty=duty, **kw) + [0.0] * int(gap * RATE)
    return out


def mix(*parts):
    n = max(len(p) for p in parts)
    return [sum(p[i] for p in parts if i < len(p)) for i in range(n)]


def sfx():
    s = {}
    s["raccolta"] = seq([("C6", 0.04), ("E6", 0.04), ("G6", 0.09)], 0.28, release=0.04)
    s["vendita"] = seq([("B5", 0.06), ("E6", 0.26)], 0.26, duty=0.25, release=0.2, sustain=0.6)
    s["ordine"] = seq([("G5", 0.08), ("C6", 0.08), ("E6", 0.08), ("G6", 0.34)], 0.26, release=0.2)
    noise = Noise()
    pop = hat(0.06, 0.35, noise)
    trill = seq([("E6", 0.045), ("G6", 0.045)] * 3 + [("C7", 0.16)], 0.22, duty=0.25, release=0.08)
    s["schiusa"] = pop + trill
    rise = seq([(n, 0.1) for n in ("C5", "G5", "C6", "E6", "G6")], 0.24, release=0.03)
    chord = mix(tone("C6", 0.8, 0.16, vibrato=0.006, release=0.4),
                tone("E6", 0.8, 0.12, duty=0.25, vibrato=0.006, release=0.4),
                tone("G4", 0.8, 0.28, kind="triangle", release=0.4))
    s["leggendario"] = rise + chord
    return s


def banner_jingle():
    """Sigla del banner: l'inizio del tema, piu' veloce, chiuso sull'accordo di Do."""
    e = 0.11
    mel = seq([("E5", 2 * e), ("G5", 2 * e), ("C6", 2 * e), ("G5", 2 * e), ("A5", 3 * e), ("G5", e),
               ("E5", 2 * e), ("G5", 2 * e)], 0.2, release=0.02)
    end = mix(tone("C6", 0.55, 0.18, vibrato=0.005, release=0.3),
              tone("E5", 0.55, 0.1, duty=0.25, release=0.3),
              tone("C3", 0.55, 0.3, kind="triangle", release=0.3))
    bass = []
    for n in ("C3", "G2", "A2", "E2"):
        bass += tone(n, 4 * e * 0.9, 0.26, kind="triangle", release=0.02) + [0.0] * int(4 * e * 0.1 * RATE)
    return mix(mel + end, bass)


def main():
    d = to_wav(AUDIO / "musica.wav", music(), peak=0.8)
    print(f"musica.wav: {d:.1f} s")
    for name, buf in sfx().items():
        print(f"{name}.wav: {to_wav(AUDIO / f'{name}.wav', buf):.2f} s")
    d = to_wav(META / "banner.wav", banner_jingle())
    print(f"banner.wav: {d:.2f} s")


if __name__ == "__main__":
    main()
