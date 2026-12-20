#!/usr/bin/env python3
"""Riepilogo di una serie di partite di farmsim (fase 9, blocchi 3 e 4).

Legge i CSV scritti da farmsim_serie.sh (nomi <profilo>-<data>.csv) e stampa,
per ogni partita e per ogni profilo (mediana delle date d'inizio):
  - la mediana di 28 giorni dell'incasso in Monete ai giorni 30, 90, 180 e 365;
  - il primo giorno in cui quella mediana arriva a 100 Monete;
  - livello medio dei luoghi, lavoratori ed energia media a fine partita, ₽ in cassa.

Con --guardia controlla che le mediane restino negli intervalli di farmguard.ini e
che le visite contino (chi passa più spesso non arriva dopo): esce con 1 se qualcosa
è fuori. È la guardia del bilanciamento (make balance).

Uso (da project/tests):  python3 farmsim_riepilogo.py sim [--md] [--guardia farmguard.ini]
"""
import argparse
import configparser
import csv
import glob
import os
import statistics
import sys

MARKS = (30, 90, 180, 365)
WINDOW = 28
PROFILES = ("calmo", "normale", "assiduo")


def run_stats(path):
    with open(path, newline="", encoding="utf-8") as fh:
        rows = list(csv.DictReader(fh))
    coins = [float(r["monete"]) for r in rows]
    med = [statistics.median(coins[max(0, i - WINDOW + 1):i + 1]) for i in range(len(coins))]
    first = next((i + 1 for i, m in enumerate(med) if i + 1 >= WINDOW and m >= 100), None)
    last = rows[-1]
    owned = float(last["luoghi"]) or 1
    return {
        "marks": {d: med[d - 1] for d in MARKS if d <= len(med)},
        "first": first,
        "level": float(last["livelli"]) / owned,
        "places": int(float(last["luoghi"])),
        "workers": int(float(last["al_lavoro"])),
        "energy": float(last.get("energia", "nan") or "nan"),
        "money": float(last["pokedollari"]),
        "days": len(rows),
    }


NEVER = 10**6
# Chiavi di farmguard.ini -> valore della mediana del profilo.
GUARD_KEYS = {
    "giorno_100": lambda m: m["first"],
    "monete_30": lambda m: m["row"][0],
    "monete_90": lambda m: m["row"][1],
    "monete_180": lambda m: m["row"][2],
    "monete_365": lambda m: m["row"][3],
    "livello_365": lambda m: m["level"],
    "lavoratori_365": lambda m: m["workers"],
    "energia_365": lambda m: m["energy"],
}


def guard(path, med):
    cfg = configparser.ConfigParser(inline_comment_prefixes=(";", "#"))
    if not cfg.read(path, encoding="utf-8"):
        print(f"guardia: {path} non trovato", file=sys.stderr)
        return 2
    bad = 0
    for prof in PROFILES:
        if prof not in cfg:
            continue
        if prof not in med:
            print(f"FUORI  {prof}: nessuna partita")
            bad += 1
            continue
        for key, rng in cfg[prof].items():
            if key not in GUARD_KEYS:
                print(f"guardia: chiave sconosciuta {prof}.{key}", file=sys.stderr)
                return 2
            lo, hi = (float(x) for x in rng.split())
            v = GUARD_KEYS[key](med[prof])
            ok = lo <= v <= hi
            bad += not ok
            shown = "mai" if v >= NEVER else f"{v:g}"
            print(f"{'ok   ' if ok else 'FUORI'}  {prof}.{key} = {shown}  (fra {lo:g} e {hi:g})")
    # Le visite devono contare: chi passa piu' spesso non arriva dopo alle 100 Monete.
    order = [p for p in PROFILES if p in med]
    for a, b in zip(order, order[1:]):
        if med[b]["first"] > med[a]["first"] + 15:
            print(f"FUORI  {b} arriva alle 100 Monete dopo {a} (giorno {med[b]['first']} contro {med[a]['first']})")
            bad += 1
    print("guardia del bilanciamento:", "superata" if not bad else f"{bad} valori fuori")
    return 1 if bad else 0


def fmt_first(v):
    return f"g{v}" if v else "mai"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("dir", help="cartella con i CSV della serie")
    ap.add_argument("--md", action="store_true", help="tabella Markdown per ROADMAP.md")
    ap.add_argument("--guardia", metavar="INI", help="controlla gli intervalli (esce con 1 se fuori)")
    a = ap.parse_args(argv)
    runs = {}
    for path in sorted(glob.glob(os.path.join(a.dir, "*-*.csv"))):
        name = os.path.splitext(os.path.basename(path))[0]
        prof = name.split("-", 1)[0]
        if prof in PROFILES:
            runs.setdefault(prof, []).append((name.split("-", 1)[1], run_stats(path)))
    if not runs:
        print("nessun CSV <profilo>-<data>.csv in", a.dir, file=sys.stderr)
        return 1
    med = {}
    if a.md:
        print("| Profilo | " + " | ".join(f"Giorno {d}" for d in MARKS) +
              " | 100 Monete dal | Livello medio | Lavoratori | Energia | ₽ a fine anno |")
        print("|---|" + "---|" * (len(MARKS) + 5))
    for prof in PROFILES:
        rs = runs.get(prof, [])
        if not rs:
            continue
        if not a.md:
            for date, s in rs:
                marks = " ".join(f"g{d}={s['marks'].get(d, float('nan')):5.0f}" for d in MARKS)
                print(f"  {prof:8} {date}  {marks}  100 dal {fmt_first(s['first']):5}  liv {s['level']:.1f}"
                      f"  lavoro {s['workers']:2}  energia {s['energy']:3.0f}  ₽ {s['money'] / 1000:,.0f}k")
        firsts = [s["first"] or NEVER for _, s in rs]
        mf = statistics.median(firsts)
        row = [statistics.median([s["marks"].get(d, 0) for _, s in rs]) for d in MARKS]
        lv = statistics.median([s["level"] for _, s in rs])
        wk = statistics.median([s["workers"] for _, s in rs])
        en = statistics.median([s["energy"] for _, s in rs])
        mo = statistics.median([s["money"] for _, s in rs])
        med[prof] = {"first": mf, "row": row, "level": lv, "workers": wk, "energy": en}
        first_txt = f"giorno {mf:.0f}" if mf < NEVER else "mai"
        span = f" ({min(f for f in firsts if f < NEVER) if any(f < NEVER for f in firsts) else '-'}–" \
               f"{max(firsts) if max(firsts) < NEVER else 'mai'})"
        if a.md:
            print(f"| {prof} | " + " | ".join(f"{v:.0f}" for v in row) +
                  f" | {first_txt}{span} | {lv:.1f} | {wk:.0f} | {en:.0f} | {mo / 1000:,.0f}k |")
        else:
            print(f"{prof:8} mediana: " + " ".join(f"g{d}={v:.0f}" for d, v in zip(MARKS, row)) +
                  f"  100 dal {first_txt}{span}  liv {lv:.1f}  lavoro {wk:.0f}  energia {en:.0f}"
                  f"  ₽ {mo / 1000:,.0f}k")
    if a.guardia:
        print()
        return guard(a.guardia, med)
    return 0


if __name__ == "__main__":
    sys.exit(main())
