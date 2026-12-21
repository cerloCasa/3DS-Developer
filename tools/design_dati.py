#!/usr/bin/env python3
"""Dati di esempio per le schermate HTML di design/ (fase 11, blocco 2).

Legge una copia di fattoria.pkf (per esempio una partita di farmsim) e scrive
design/esempio.json (e esempio.js) con luoghi, lavoratori, depositi, magazzino e ricette, gia'
con i nomi italiani. Cosi' le schermate mostrano numeri di una partita vera.

I tempi e le velocita' sono STIME semplici (resa base della risorsa o ore della
ricetta x velocita' del livello x numero di lavoratori): servono solo all'aspetto.
Quelli veri arriveranno da place_info_get (blocco 4).

Uso (dalla radice della repo):  py -3 tools/design_dati.py project/tests/sim/design.pkf
La partita di esempio delle schermate viene da (in project/tests, nell'immagine 3ds-dev):
    ./farmsim -p normale -d 120 -s 2027-04-01 -q -o /tmp/x.csv -f sim/design.pkf -t 15
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fattoria_viewer import Names, load_pkf, read_tsv, day_str  # noqa: E402

LEVEL_CAP = [24, 48, 96, 144, 240]
LEVEL_SLOTS = [2, 3, 3, 4, 5]
LEVEL_SPEED = [1.0, 1.15, 1.3, 1.45, 1.6]
MON_FACTOR = 1.2   # resa media di un lavoratore rispetto alla base (stima)


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.join(here, "..")
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("pkf")
    ap.add_argument("-o", "--out", default=os.path.join(root, "design", "esempio.json"))
    a = ap.parse_args(argv)
    data = os.path.join(root, "project", "romfs", "data")
    fat = os.path.join(data, "fattoria")
    nm = Names(data)
    s = load_pkf(a.pkf)

    res = {r[0]: {"cat": r[1], "price": int(r[2]), "rate": float(r[6] or 0)}
           for r in read_tsv(os.path.join(fat, "risorse.tsv")) if len(r) > 9}
    recipes = {}
    for r in read_tsv(os.path.join(fat, "ricette.tsv")):
        if len(r) < 6:
            continue
        ins = []
        for part in r[5].split(","):
            if ":" in part:
                k, q = part.split(":")
                ins.append({"key": k, "name": nm.r(k), "qty": int(q)})
        recipes.setdefault(r[0] + "@" + r[2], {"product": r[0], "name": nm.r(r[0]), "qty": int(r[1]),
                                              "hours": float(r[4]), "in": ins})

    stock = {k: q for k, _stars, q in s.get("STOR", [])}
    farm = s["FARM"]
    mons = s.get("MONS", [])
    silo = next((p["level"] for p in s.get("PLAC", []) if p["key"] == "silo" and p["owned"]), 0)
    places = []
    for p in s.get("PLAC", []):
        kind = nm.kind.get(p["key"], "campo")
        lvl = max(1, min(5, p["level"] or 1))
        workers = [m for m in mons if m["place"] == p["key"]]
        workers.sort(key=lambda m: m["slot"])
        stored = sum(q for _k, _s, q in p["deposit"])
        cap = LEVEL_CAP[lvl - 1]
        if kind == "campo":
            cap += cap * 25 * silo // 100  # Silo: +25% per livello ai depositi dei campi
        speed = LEVEL_SPEED[lvl - 1] * MON_FACTOR * len(workers)
        tired = sum(1 for m in workers if m["energy"] < 30)
        info = {"rate": 0.0, "next_min": -1, "full_min": -1, "state": "vuoto"}
        rec = None
        if kind == "campo" and p["choice"] and workers:
            rate = res.get(p["choice"], {}).get("rate", 1.0) * speed
            info["rate"] = round(rate, 1)
            if stored >= cap:
                info["state"] = "pieno"
            else:
                info["state"] = "stanchi" if tired == len(workers) else "produce"
            if info["state"] == "produce":
                info["next_min"] = round((1 - p["acc"]) / rate * 60) if rate else -1
                info["full_min"] = round((cap - stored - p["acc"]) / rate * 60) if rate else -1
        elif kind == "lab" and p["choice"]:
            rec = recipes.get(p["choice"] + "@" + p["key"])
            if rec and workers:
                missing = [i for i in rec["in"] if stock.get(i["key"], 0) < i["qty"]]
                info["rate"] = round(speed, 2)
                if not p["batch"] and missing:
                    info["state"] = "manca"
                    info["missing"] = missing[0]["name"]
                else:
                    info["state"] = "produce"
                    info["next_min"] = round(max(0.0, rec["hours"] - p["progress"]) / speed * 60)
                    info["batch_min"] = round(rec["hours"] / speed * 60)
        elif kind == "servizio":
            info["state"] = "servizio"
        places.append({
            "key": p["key"], "name": nm.p(p["key"]), "kind": kind, "owned": bool(p["owned"]), "level": lvl,
            "slots": LEVEL_SLOTS[lvl - 1], "choice": p["choice"], "choice_name": nm.r(p["choice"]) if p["choice"] else "",
            "acc": round(p["acc"], 2), "progress": round(p["progress"], 2), "recipe": rec,
            "deposit": [{"key": k, "name": nm.r(k), "qty": q, "stars": st} for k, st, q in p["deposit"]],
            "stored": stored, "cap": cap, "info": info,
            "workers": [{"name": m["nickname"] or nm.s(m["species"]), "species": nm.s(m["species"]),
                         "level": m["level"], "energy": round(m["energy"]),
                         "rate": round(LEVEL_SPEED[lvl - 1] * MON_FACTOR * (res.get(p["choice"], {}).get("rate", 1.0)
                                                                          if kind == "campo" else 1), 1)}
                        for m in workers],
        })
    out = {
        "origin": os.path.basename(a.pkf),
        "money": farm["money"], "reputation": farm["reputation"],
        "date": day_str(farm["last_seen"] // 1440),
        "time": f"{farm['last_seen'] % 1440 // 60:02d}:{farm['last_seen'] % 60:02d}",
        "places": places,
        "stock": sorted(({"key": k, "name": nm.r(k), "cat": res.get(k, {}).get("cat", ""), "qty": q,
                          "price": res.get(k, {}).get("price", 0)} for k, q in stock.items() if q),
                        key=lambda x: -x["qty"] * max(1, x["price"])),
        "mons": len(mons),
        "idle": sum(1 for m in mons if not m["place"]),
    }
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, "w", encoding="utf-8", newline="\n") as fh:
        json.dump(out, fh, ensure_ascii=False, indent=1)
    # Stessi dati come script: le pagine aperte da disco (file://) non possono usare fetch().
    with open(os.path.splitext(a.out)[0] + ".js", "w", encoding="utf-8", newline="\n") as fh:
        fh.write("// Generato da tools/design_dati.py: non modificare a mano.\nwindow.ESEMPIO = ")
        json.dump(out, fh, ensure_ascii=False)
        fh.write(";\n")
    owned = sum(1 for p in places if p["owned"])
    print(f"{a.out}: {owned} luoghi posseduti su {len(places)}, {len(mons)} Pokémon, {len(out['stock'])} risorse")


if __name__ == "__main__":
    main()
