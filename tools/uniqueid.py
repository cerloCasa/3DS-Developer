#!/usr/bin/env python3
"""Genera un UNIQUE_ID libero per un .cia homebrew del 3DS.

Scarica gli ID gia' usati da piu' fonti, poi genera ID casuali nel range
delle applicazioni (0x00300 - 0xF7FFF) finche' non ne trova uno che non
compare da nessuna parte.

Fonti controllate:
  - Universal-Updater DB        (app homebrew, campo unique_ids)
  - Hacks Guide Wiki            (tabella "3DS homebrew title information")
  - 3dsdb.com                   (giochi retail su cartuccia, dal Title ID)
  - questa repo                 (Software-Manifest di ogni branch git)

Uso:
  python3 tools/uniqueid.py            stampa un ID libero
  python3 tools/uniqueid.py --apply    lo scrive anche in project/meta/Software-Manifest

Usa solo la libreria standard di Python.
"""

import argparse
import json
import random
import re
import subprocess
import sys
import urllib.request
from pathlib import Path

ID_MIN = 0x00300
ID_MAX = 0xF7FFF

REPO = Path(__file__).resolve().parent.parent
MANIFEST = REPO / "project" / "meta" / "Software-Manifest"
MANIFEST_IN_GIT = "project/meta/Software-Manifest"

USER_AGENT = "3ds-uniqueid-checker/1.0"
TIMEOUT = 60


def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=TIMEOUT) as resp:
        return resp.read().decode("utf-8", errors="replace")


# --- Fonti ---------------------------------------------------------------

def from_universal_db():
    data = json.loads(fetch("https://db.universal-team.net/data/full.json"))
    ids = set()
    for app in data:
        for uid in app.get("unique_ids") or []:
            ids.add(int(uid))
    return ids


def from_hacks_guide():
    text = fetch(
        "https://wiki.hacks.guide/w/index.php"
        "?title=User:ItsCrocoSwine/3DS_homebrew_title_information&action=raw"
    )
    ids = set()
    for row in text.splitlines():
        if not row.startswith("|") or "||" not in row:
            continue
        cells = [c.strip() for c in row.lstrip("|").split("||")]
        # Colonne: Nome || Tipo || Title ID || Unique ID || Product Code || Fonte
        if len(cells) > 2:
            tid = title_id_to_unique(cells[2])
            if tid is not None:
                ids.add(tid)
        if len(cells) > 3:
            m = re.fullmatch(r"0[xX]([0-9A-Fa-f]{1,6})", cells[3])
            if m:
                ids.add(int(m.group(1), 16))
    return ids


def from_3dsdb():
    text = fetch("http://3dsdb.com/xml.php")
    ids = set()
    for tid in re.findall(r"<titleid>\s*([0-9A-Fa-f]{16})\s*</titleid>", text):
        uid = title_id_to_unique(tid)
        if uid is not None:
            ids.add(uid)
    return ids


def from_git_branches():
    """ID gia' assegnati alle app degli altri branch di questa repo."""
    git = ["git", "-c", "safe.directory=*", "-C", str(REPO)]
    refs = subprocess.run(
        git + ["for-each-ref", "--format=%(refname)", "refs/heads", "refs/remotes"],
        capture_output=True, text=True, check=True,
    ).stdout.split()
    texts = []
    for ref in refs:
        res = subprocess.run(
            git + ["show", f"{ref}:{MANIFEST_IN_GIT}"],
            capture_output=True, text=True,
        )
        if res.returncode == 0:
            texts.append(res.stdout)
    if MANIFEST.exists():
        texts.append(MANIFEST.read_text(encoding="utf-8"))
    ids = set()
    for text in texts:
        uid = manifest_unique_id(text)
        if uid is not None:
            ids.add(uid)
    return ids


SOURCES = [
    ("Universal-Updater DB", from_universal_db),
    ("Hacks Guide Wiki", from_hacks_guide),
    ("3dsdb.com (retail)", from_3dsdb),
    ("branch di questa repo", from_git_branches),
]


# --- Utilita' ------------------------------------------------------------

def title_id_to_unique(title_id):
    """0004000000037500 -> 0x00375 (bit 8-27 della parte bassa)."""
    if not re.fullmatch(r"[0-9A-Fa-f]{16}", title_id or ""):
        return None
    return (int(title_id, 16) >> 8) & 0xFFFFF


def manifest_unique_id(text):
    m = re.search(r"^\s*UNIQUE_ID\s*=\s*0[xX]([0-9A-Fa-f]+)", text, re.M)
    return int(m.group(1), 16) if m else None


def apply_to_manifest(uid):
    text = MANIFEST.read_text(encoding="utf-8")
    new, n = re.subn(
        r"^(\s*UNIQUE_ID\s*=\s*).*$", rf"\g<1>0x{uid:05X}", text, count=1, flags=re.M
    )
    if n == 0:
        new = text.rstrip("\n") + f"\nUNIQUE_ID = 0x{uid:05X}\n"
    MANIFEST.write_text(new, encoding="utf-8", newline="\n")


def log(msg):
    print(msg, file=sys.stderr)


# --- Main ----------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--apply", action="store_true",
        help="scrive l'ID trovato in project/meta/Software-Manifest",
    )
    args = parser.parse_args()

    used = set()
    online_ok = 0
    for name, source in SOURCES:
        try:
            ids = source()
        except Exception as exc:  # una fonte giu' non deve bloccare le altre
            log(f"  !  {name}: non raggiungibile ({exc})")
            continue
        log(f"  ok {name}: {len(ids)} ID")
        used |= ids
        if source is not from_git_branches:
            online_ok += 1

    if online_ok == 0:
        log("Nessuna fonte online raggiungibile: impossibile verificare l'ID.")
        return 1

    log(f"ID gia' usati in totale: {len(used)}")

    rng = random.SystemRandom()
    attempts = 0
    while True:
        attempts += 1
        uid = rng.randint(ID_MIN, ID_MAX)
        if uid not in used:
            break
        log(f"  0x{uid:05X} gia' usato, riprovo...")
        if attempts > ID_MAX - ID_MIN:
            log("Nessun ID libero trovato.")
            return 1

    if args.apply:
        apply_to_manifest(uid)
        log(f"Scritto in {MANIFEST.relative_to(REPO).as_posix()}")

    print(f"0x{uid:05X}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
