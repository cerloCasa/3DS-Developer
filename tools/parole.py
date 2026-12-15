#!/usr/bin/env python3
"""Genera le liste di parole di GuessTheWord in project/romfs/parole/.

  tentativi.txt  tutte le parole di 5 lettere a-z del dizionario Hunspell
                 it_IT espanso (forme flesse comprese), in ordine alfabetico:
                 sono le parole che il gioco accetta come tentativo.
  soluzioni.txt  le parole da indovinare: voci base del dizionario (senza
                 forme flesse generate) presenti fra le 50 000 piu' usate,
                 senza J K W X Y, senza numeri romani e senza le parole in
                 tools/parole_escluse.txt. Sono mescolate con un seme fisso:
                 la parola del giorno N e' la riga N % totale.

Fonti (fissate a un commit, cosi' il risultato e' sempre lo stesso):
  - Dizionario it_IT di LibreOffice, GNU GPL 3
  - FrequencyWords di Hermit Dave (sottotitoli OpenSubtitles 2018), usata
    solo per scegliere le parole comuni: nessuna sua riga finisce nel gioco

Va eseguito nel servizio Docker "parole" (serve unmunch di hunspell-tools):
  docker compose run --rm parole
"""

import random
import re
import subprocess
import tempfile
import urllib.request
from pathlib import Path

DIC_COMMIT = "43a746e2dcbdea7b89172024a14e6c6f1738c95c"
FREQ_COMMIT = "525f9b560de45753a5ea01069454e72e9aa541c6"
DIC_URL = f"https://raw.githubusercontent.com/LibreOffice/dictionaries/{DIC_COMMIT}/it_IT/"
FREQ_URL = (f"https://raw.githubusercontent.com/hermitdave/FrequencyWords/{FREQ_COMMIT}"
            "/content/2018/it/it_50k.txt")

SEED = 20261215
REPO = Path(__file__).resolve().parent.parent
OUT = REPO / "project" / "romfs" / "parole"
EXCLUDED = Path(__file__).resolve().parent / "parole_escluse.txt"

WORD = re.compile(r"[a-z]{5}")
ROMAN = re.compile(r"m{0,4}(cm|cd|d?c{0,3})(xc|xl|l?x{0,3})(ix|iv|v?i{0,3})")


def download(url, path):
    req = urllib.request.Request(url, headers={"User-Agent": "guesstheword-parole/1.0"})
    with urllib.request.urlopen(req, timeout=120) as resp:
        path.write_bytes(resp.read())


def stem(line):
    return line.strip().split("/")[0]


def main():
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        dic, aff, freq = tmp / "it_IT.dic", tmp / "it_IT.aff", tmp / "it_50k.txt"
        print("Scarico le fonti...")
        download(DIC_URL + "it_IT.dic", dic)
        download(DIC_URL + "it_IT.aff", aff)
        download(FREQ_URL, freq)

        # unmunch produce decine di milioni di righe: si filtrano al volo.
        print("Espando il dizionario con unmunch...")
        guesses = set()
        proc = subprocess.Popen(["unmunch", str(dic), str(aff)], stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL, text=True, encoding="utf-8",
                                errors="replace")
        for line in proc.stdout:
            w = stem(line)
            if WORD.fullmatch(w):
                guesses.add(w)
        if proc.wait() != 0:
            raise SystemExit("unmunch e' terminato con un errore")

        base = {stem(l) for l in dic.read_text(encoding="utf-8").splitlines()}
        rank = {}
        for i, line in enumerate(freq.read_text(encoding="utf-8").splitlines()):
            if line.split():
                rank.setdefault(line.split()[0], i)

    guesses = {w for w in guesses if not ROMAN.fullmatch(w)}
    excluded = {w for l in EXCLUDED.read_text(encoding="utf-8").splitlines()
                for w in l.split("#")[0].split()}
    solutions = sorted(w for w in base
                       if WORD.fullmatch(w) and w in guesses and w in rank
                       and not re.search("[jkwxy]", w) and w not in excluded)
    random.Random(SEED).shuffle(solutions)

    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "tentativi.txt").write_text("\n".join(sorted(guesses)) + "\n", encoding="utf-8")
    (OUT / "soluzioni.txt").write_text("\n".join(solutions) + "\n", encoding="utf-8")
    print(f"tentativi: {len(guesses)} parole, soluzioni: {len(solutions)} parole")


if __name__ == "__main__":
    main()
