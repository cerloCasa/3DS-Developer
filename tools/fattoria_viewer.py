#!/usr/bin/env python3
"""Visualizzatore della Pokéfattoria (fase 9, blocco 2).

Legge una COPIA di fattoria.pkf (non la modifica mai) e/o il CSV del simulatore
(project/tests/farmsim) e scrive una pagina HTML autonoma con statistiche, magazzino,
luoghi, Pokémon, collezioni, registro degli eventi e andamento di ₽ e Monete.

Uso:
    python tools/fattoria_viewer.py fattoria.pkf [-c farmsim_normale.csv] [-o fattoria.html]
    python tools/fattoria_viewer.py -c farmsim_normale.csv -o simulazione.html

I nomi di risorse, luoghi e specie vengono dai TSV in project/romfs/data (cambiabile con --data).
"""
import argparse
import csv
import datetime as dt
import html
import json
import os
import statistics
import struct
import sys
import zlib

KEY = 16
HDR = 32
MAGIC = b"PKFATTOR"
INCOME = ["Mercato", "Ordini", "Molo", "Bancarella", "Concorsi", "Biglietteria", "Altro"]
INCOME_CSV = ["mercato", "ordini", "molo", "bancarella", "concorsi", "biglietteria", "altro"]
EVENTS = ["—", "Raccolta", "Vendita", "Ordine", "Imprevisto", "Schiusa", "Asta", "Gazzetta",
          "Dalla banca", "Alla banca", "Minigioco"]
ORIGIN = ["fattoria", "banca", "prestito"]
EPOCH = dt.date(1970, 1, 1)


class ParseError(Exception):
    pass


class Reader:
    def __init__(self, data):
        self.d, self.at = data, 0

    def left(self):
        return len(self.d) - self.at

    def take(self, n):
        if self.at + n > len(self.d):
            raise ParseError("sezione troncata")
        b = self.d[self.at:self.at + n]
        self.at += n
        return b

    def u8(self):
        return self.take(1)[0]

    def u16(self):
        return struct.unpack("<H", self.take(2))[0]

    def u32(self):
        return struct.unpack("<I", self.take(4))[0]

    def i32(self):
        return struct.unpack("<i", self.take(4))[0]

    def i64(self):
        return struct.unpack("<q", self.take(8))[0]

    def u64(self):
        return struct.unpack("<Q", self.take(8))[0]

    def f32(self):
        return struct.unpack("<f", self.take(4))[0]

    def cstr(self, n):
        return self.take(n).split(b"\0", 1)[0].decode("utf-8", "replace")

    def key(self):
        return self.cstr(KEY)

    def stock(self):
        out = []
        for _ in range(self.u32()):
            k = self.key()
            stars = self.u8()
            out.append((k, stars, self.u32()))
        return out


# --- Nomi dai TSV -------------------------------------------------------------------------

def read_tsv(path):
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            line = line.rstrip("\r\n")
            if not line or line.startswith("#"):
                continue
            rows.append(line.split("\t"))
    return rows


class Names:
    def __init__(self, data_dir):
        fat = os.path.join(data_dir, "fattoria")
        self.res = {r[0]: r[9] for r in read_tsv(os.path.join(fat, "risorse.tsv")) if len(r) > 9}
        self.cat = {r[0]: r[1] for r in read_tsv(os.path.join(fat, "risorse.tsv")) if len(r) > 1}
        self.places = {r[0]: r[8] for r in read_tsv(os.path.join(fat, "luoghi.tsv")) if len(r) > 8}
        self.kind = {r[0]: r[1] for r in read_tsv(os.path.join(fat, "luoghi.tsv")) if len(r) > 1}
        self.goals = {r[0]: r[7] for r in read_tsv(os.path.join(fat, "obiettivi.tsv")) if len(r) > 7}
        self.titles = {r[0]: r[4] for r in read_tsv(os.path.join(fat, "titoli.tsv")) if len(r) > 4}
        self.works = {r[0]: r[-2] for r in read_tsv(os.path.join(fat, "opere.tsv")) if len(r) > 2}
        self.species = {}
        for r in read_tsv(os.path.join(data_dir, "unbound", "species.tsv")):
            if len(r) > 1 and r[0].isdigit():
                self.species[int(r[0])] = r[1]

    def r(self, k):
        return self.res.get(k, k) if k else "—"

    def p(self, k):
        return self.places.get(k, k) if k else "—"

    def s(self, n):
        return self.species.get(n, f"#{n}") if n else "—"


# --- Lettura di fattoria.pkf ----------------------------------------------------------------

def day_str(day):
    return (EPOCH + dt.timedelta(days=day)).isoformat() if day > 0 else "—"


def time_str(minutes):
    if minutes <= 0:
        return "—"
    d, m = divmod(minutes, 1440)
    return f"{day_str(d)} {m // 60:02d}:{m % 60:02d}"


def p_farm(r):
    return {"money": r.i64(), "reputation": r.u8(), "created": r.i64(), "last_seen": r.i64(), "next_id": r.u32()}


def p_places(r):
    out = []
    for _ in range(r.u32()):
        out.append({"key": r.key(), "owned": r.u8(), "level": r.u8(), "choice": r.key(), "acc": r.f32(),
                    "progress": r.f32(), "batch": r.u8(), "deposit": r.stock()})
    return out


def p_mons(r):
    out = []
    for _ in range(r.u32()):
        n = r.u16()
        rec = Reader(r.take(n))
        m = {"id": rec.u32(), "origin": rec.u8(), "format": rec.u8()}
        rec.take(100)
        m["box"], m["slot_bank"] = rec.u16(), rec.u16()
        m["pid"], m["otid"] = rec.u32(), rec.u32()
        m["species"], m["level"], m["exp"] = rec.u16(), rec.u8(), rec.u32()
        m["ivs"] = list(rec.take(6))
        m["friendship"] = rec.u8()
        m["nickname"] = rec.cstr(32)
        m["energy"] = rec.f32()
        m["place"], m["slot"], m["work_min"] = rec.key(), rec.u8(), rec.u32()
        if rec.left() >= 8 + 1 + KEY:
            m["moves"] = [rec.u16() for _ in range(4)]
            m["flags"] = rec.u8()
            m["tool"] = rec.key()
        out.append(m)
    return out


def p_stats(r):
    n, ninc = r.u8(), r.u8()
    days = []
    for _ in range(n):
        d = {"day": r.u32(), "income": [r.u32() for _ in range(ninc)], "coins_bought": r.u16(),
             "coins_sold": r.u16()}
        d["produced"] = [(r.key(), r.u32()) for _ in range(r.u16())]
        d["work"] = [(r.key(), r.u32()) for _ in range(r.u16())]
        days.append(d)
    st = {"days": days, "income": [r.u64() for _ in range(ninc)]}
    st["produced"] = [(r.key(), r.u64()) for _ in range(r.u16())]
    for k in ("coins_bought", "coins_sold"):
        st[k] = r.u32()
    st["work_min"] = r.u64()
    for k in ("stars3", "batches", "hatched", "fossils", "trips", "rescues", "chased", "levelups"):
        st[k] = r.u32()
    st["shiny"] = r.u8()
    if r.left():
        st["festival"] = [r.u32() for _ in range(r.u8())]
    return st


def p_registry(r):
    reg = [{"species": r.u16(), "minutes": r.u32(), "best_level": r.u8(), "best_place": r.key(),
            "plaques": r.u16()} for _ in range(r.u32())]
    plq = [{"pid": r.u32(), "otid": r.u32(), "species": r.u16(), "month": r.u32(), "place": r.key(),
            "value": r.u32()} for _ in range(r.u32())]
    goals = [r.key() for _ in range(r.u32())]
    return {"registry": reg, "plaques": plq, "goals": goals}


def p_story(r):
    s = {"chapters": r.u8(), "discount": r.key(), "name": r.cstr(32), "bday": (r.u8(), r.u8(), r.u16())}
    s["titles"] = [r.key() for _ in range(r.u8())]
    s["title"] = r.key()
    return s


def p_legacy(r):
    return {"perks": r.u16(), "refounds": r.u16(), "seeds": r.u8(), "challenges": r.u8(), "quit": r.u8(),
            "charm": r.u8(), "founded": r.i64()}


def p_town(r):
    t = {"level": r.u8(), "work": r.key()}
    t["needs"] = [(r.key(), r.u16()) for _ in range(r.u8())]
    t["done"] = [r.key() for _ in range(r.u8())]
    t["rep_value"] = r.u32()
    return t


def p_events(r):
    out = []
    for _ in range(r.u16()):
        out.append({"t": r.i64(), "kind": r.u8(), "param": r.u8(), "place": r.key(), "res": r.key(),
                    "qty": r.u16(), "species": r.u16(), "money": r.u32()})
    out.reverse()  # sul file dal più vecchio: qui dal più recente
    return out


def p_trainer(r):
    t = {"known": r.u8(), "otid": r.u32()}
    r.take(7)  # nome in codifica Gen3: non serve qui
    t["gender"], t["language"], t["game"] = r.u8(), r.u8(), r.u8()
    return t


PARSERS = {"FARM": p_farm, "PLAC": p_places, "STOR": lambda r: r.stock(), "MONS": p_mons, "STAT": p_stats,
           "REGI": p_registry, "STRY": p_story, "LGCY": p_legacy, "TOWN": p_town, "EVLG": p_events,
           "TRNR": p_trainer}


def load_pkf(path):
    with open(path, "rb") as fh:
        data = fh.read()
    if len(data) < HDR or data[:8] != MAGIC:
        raise ParseError("non è un salvataggio della Pokéfattoria")
    version = struct.unpack_from("<H", data, 8)[0]
    crc, length = struct.unpack_from("<II", data, 12)
    body = data[HDR:]
    if length != len(body):
        raise ParseError(f"lunghezza errata ({length} invece di {len(body)})")
    if zlib.crc32(body) & 0xFFFFFFFF != crc:
        raise ParseError("CRC errato: file rovinato")
    out = {"version": version, "size": len(data), "sections": [], "warnings": []}
    r = Reader(body)
    while r.left() >= 8:
        tag = r.take(4).decode("ascii", "replace")
        sec = r.take(r.u32())
        out["sections"].append((tag, len(sec)))
        fn = PARSERS.get(tag)
        if not fn:
            continue
        try:
            out[tag] = fn(Reader(sec))
        except (ParseError, struct.error) as e:
            out["warnings"].append(f"{tag}: {e}")
    return out


def load_csv(path):
    with open(path, newline="", encoding="utf-8") as fh:
        return [{k: float(v) for k, v in row.items()} for row in csv.DictReader(fh)]


# --- HTML ---------------------------------------------------------------------------------

E = html.escape


def num(v):
    return f"{int(v):,}".replace(",", ".")


def table(head, rows, cls=""):
    h = "".join(f"<th>{E(str(x))}</th>" for x in head)
    b = "".join("<tr>" + "".join(f"<td>{x}</td>" for x in row) + "</tr>" for row in rows)
    return f'<div class="tw"><table class="{cls}"><thead><tr>{h}</tr></thead><tbody>{b}</tbody></table></div>'


def tiles(items):
    return '<div class="tiles">' + "".join(
        f'<div class="tile"><div class="tl">{E(k)}</div><div class="tv">{v}</div></div>' for k, v in items) + "</div>"


def section(title, body, sid):
    return f'<section id="{sid}"><h2>{E(title)}</h2>{body}</section>'


def stacked_chart(cid, title, labels, series, unit="₽"):
    """Barre impilate per fonte d'incasso: i dati vanno al JS, che disegna e gestisce il passaggio."""
    payload = {"labels": labels, "names": INCOME, "series": series, "unit": unit}
    legend = "".join(f'<span class="lg"><i class="sw s{k + 1}"></i>{E(n)}</span>' for k, n in enumerate(INCOME))
    return (f'<figure class="chart"><figcaption>{E(title)}</figcaption><div class="legend">{legend}</div>'
            f'<div class="plot" id="{cid}" data-kind="stack" data-chart=\'{E(json.dumps(payload))}\'></div></figure>')


def line_chart(cid, title, labels, values, unit, ref=None, ref_label=""):
    payload = {"labels": labels, "values": values, "unit": unit, "ref": ref, "ref_label": ref_label}
    return (f'<figure class="chart"><figcaption>{E(title)}</figcaption>'
            f'<div class="plot" id="{cid}" data-kind="line" data-chart=\'{E(json.dumps(payload))}\'></div></figure>')


def render_pkf(s, nm):
    parts, nav = [], []

    def add(title, body, sid):
        parts.append(section(title, body, sid))
        nav.append((sid, title))

    farm = s.get("FARM", {})
    st = s.get("STAT", {})
    story = s.get("STRY", {})
    legacy = s.get("LGCY", {})
    town = s.get("TOWN", {})
    places = s.get("PLAC", [])
    mons = s.get("MONS", [])
    owned = [p for p in places if p["owned"]]
    days = st.get("days", [])
    today = farm.get("last_seen", 0) // 1440
    last7 = [sum(d["income"]) for d in days if d["day"] < today][-7:]  # solo giorni finiti
    avg7 = sum(last7) / len(last7) if last7 else 0
    working = sum(1 for m in mons if m.get("place"))

    head = [("Pokédollari", num(farm.get("money", 0)) + " ₽"), ("Reputazione", str(farm.get("reputation", 0))),
            ("Luoghi posseduti", f"{len(owned)} / {len(places)}"),
            ("Livello medio", f"{sum(p['level'] for p in owned) / len(owned):.1f}" if owned else "—"),
            ("Pokémon", f"{len(mons)} ({working} al lavoro)"),
            ("Incasso medio 7 giorni", f"{num(avg7)} ₽ ≈ {avg7 / 100:.0f} Monete"),
            ("Paese", f"livello {town.get('level', 0)}"),
            ("Fondata", time_str(farm.get("created", 0))), ("Ultima visita", time_str(farm.get("last_seen", 0)))]
    if story.get("name"):
        head.insert(0, ("Fattore", E(story["name"])))
    add("Riepilogo", tiles(head), "riepilogo")

    if days:
        labels = [day_str(d["day"])[5:] for d in days]
        series = [[d["income"][k] if k < len(d["income"]) else 0 for d in days] for k in range(len(INCOME))]
        body = stacked_chart("ch_stat", f"Incasso degli ultimi {len(days)} giorni per fonte", labels, series)
        rows = [[day_str(d["day"])] + [num(x) for x in d["income"]] + [num(sum(d["income"])),
                                                                     num(d["coins_bought"]), num(d["coins_sold"])]
                for d in reversed(days)]
        body += "<details><summary>Tabella dei giorni</summary>" + table(
            ["Giorno"] + INCOME + ["Totale", "Monete comprate", "Monete vendute"], rows, "num") + "</details>"
        add("Incassi", body, "incassi")

    if st:
        tot = st.get("income", [])
        rows = [[E(INCOME[k]), num(v)] for k, v in enumerate(tot)] + [["<b>Totale</b>", f"<b>{num(sum(tot))}</b>"]]
        other = [("Lavoro totale", f"{num(st['work_min'] / 60)} h"), ("Partite", num(st["batches"])),
                 ("Tre stelle", num(st["stars3"])), ("Uova schiuse", num(st["hatched"])),
                 ("Fossili", num(st["fossils"])), ("Viaggi", num(st["trips"])), ("Soccorsi", num(st["rescues"])),
                 ("Livelli saliti", num(st["levelups"])), ("Monete comprate", num(st["coins_bought"])),
                 ("Monete vendute", num(st["coins_sold"])), ("Cromatici", num(st["shiny"]))]
        prod = sorted(st.get("produced", []), key=lambda x: -x[1])
        body = tiles(other) + '<div class="cols">' + table(["Fonte", "₽ di sempre"], rows, "num")
        body += table(["Risorsa", "Prodotta"], [[E(nm.r(k)), num(v)] for k, v in prod[:25]], "num") + "</div>"
        add("Statistiche di sempre", body, "sempre")

    if places:
        rows = []
        for p in sorted(places, key=lambda p: (not p["owned"], p["key"])):
            dep = sum(q for _, _, q in p["deposit"])
            staff = sum(1 for m in mons if m.get("place") == p["key"])
            rows.append([E(nm.p(p["key"])), E(nm.kind.get(p["key"], "")), "sì" if p["owned"] else "—",
                         str(p["level"]) if p["owned"] else "—", E(nm.r(p["choice"])) if p["choice"] else "—",
                         str(staff), num(dep), f"{p['progress']:.2f}" if p["progress"] else ""])
        add("Luoghi", table(["Luogo", "Tipo", "Posseduto", "Livello", "Produce", "Pokémon", "Nel deposito",
                             "Avanzamento"], rows), "luoghi")

    stor = s.get("STOR")
    if stor is not None:
        agg = {}
        for k, stars, q in stor:
            a = agg.setdefault(k, [0, 0, 0, 0])
            a[min(stars, 3)] += q
        rows = [[E(nm.r(k)), E(nm.cat.get(k, "")), num(sum(a))] + [num(x) if x else "" for x in a[1:]]
                for k, a in sorted(agg.items(), key=lambda kv: (nm.cat.get(kv[0], ""), -sum(kv[1])))]
        add("Magazzino", table(["Risorsa", "Categoria", "Totale", "★", "★★", "★★★"], rows, "num"), "magazzino")

    if mons:
        rows = []
        for m in sorted(mons, key=lambda m: (m.get("place") == "", m.get("place"), -m["level"])):
            name = nm.s(m["species"])
            nick = m["nickname"] if m["nickname"] and m["nickname"].lower() != name.lower() else ""
            rows.append([str(m["id"]), E(name), E(nick), str(m["level"]), E(nm.p(m["place"])) if m["place"] else "—",
                         f"{m['energy']:.0f}%",
                         num(m["work_min"] / 60) + " h", E(nm.r(m.get("tool", ""))) if m.get("tool") else "",
                         ORIGIN[m["origin"]] if m["origin"] < len(ORIGIN) else str(m["origin"])])
        add(f"Pokémon ({len(mons)})", table(["ID", "Specie", "Soprannome", "Liv.", "Luogo", "Energia", "Lavoro",
                                              "Strumento", "Origine"], rows), "pokemon")

    reg = s.get("REGI")
    if reg or story or legacy:
        body = ""
        if story:
            tl = ", ".join(E(nm.titles.get(k, k)) for k in story.get("titles", [])) or "nessuno"
            body += tiles([("Capitoli della storia", str(story.get("chapters", 0))),
                           ("Titolo attuale", E(nm.titles.get(story.get("title"), story.get("title") or "—"))),
                           ("Migliorie", bin(legacy.get("perks", 0)).count("1")),
                           ("Rifondazioni", str(legacy.get("refounds", 0))),
                           ("Opere del paese", str(len(town.get("done", []))))])
            body += f"<p><b>Titoli:</b> {tl}</p>"
        if reg:
            goals = ", ".join(E(nm.goals.get(k, k)) for k in reg["goals"]) or "nessuno"
            body += f"<p><b>Obiettivi completati ({len(reg['goals'])}):</b> {goals}</p>"
            rows = [[E(nm.s(x["species"])), num(x["minutes"] / 60) + " h", str(x["best_level"]),
                     E(nm.p(x["best_place"])), str(x["plaques"])]
                    for x in sorted(reg["registry"], key=lambda x: -x["minutes"])]
            body += "<h3>Registro dei mestieri</h3>" + table(["Specie", "Lavoro", "Livello migliore",
                                                               "Luogo migliore", "Targhe"], rows)
            if reg["plaques"]:
                rows = [[str(x["month"]), E(nm.s(x["species"])), E(nm.p(x["place"])), num(x["value"])]
                        for x in reg["plaques"]]
                body += "<h3>Pokémon del mese</h3>" + table(["Mese", "Specie", "Luogo", "Valore"], rows)
        add("Collezioni e Diario", body, "collezioni")

    evs = s.get("EVLG", [])
    if evs:
        rows = []
        for e in evs:
            what = []
            if e["place"]:
                what.append(nm.p(e["place"]))
            if e["res"]:
                what.append(nm.r(e["res"]))
            if e["species"]:
                what.append(nm.s(e["species"]))
            rows.append([time_str(e["t"]), EVENTS[e["kind"]] if e["kind"] < len(EVENTS) else str(e["kind"]),
                         E(", ".join(what)), num(e["qty"]) if e["qty"] else "", num(e["money"]) if e["money"] else ""])
        add(f"Registro degli eventi ({len(evs)})", table(["Quando", "Evento", "Cosa", "Quantità", "₽"], rows),
            "eventi")

    meta = f"versione {s['version']}, {num(s['size'])} byte, sezioni: " + " ".join(t for t, _ in s["sections"])
    if s["warnings"]:
        meta += "<br>Avvisi: " + E("; ".join(s["warnings"]))
    parts.append(f'<p class="meta">{meta}</p>')
    return parts, nav


def render_csv(rows):
    labels = [str(int(r["giorno"])) for r in rows]
    series = [[r.get(k, 0) for r in rows] for k in INCOME_CSV]
    money = [r["pokedollari"] for r in rows]
    coins = [r["monete"] for r in rows]
    # Come farmsim: mediana degli ultimi 28 giorni (i premi una tantum non la spostano).
    avg = [round(statistics.median(coins[max(0, i - 27):i + 1]), 1) for i in range(len(coins))]
    first = next((i + 1 for i, a in enumerate(avg) if i >= 27 and a >= 100), None)
    last = rows[-1] if rows else {}
    head = [("Giorni simulati", str(len(rows))), ("Pokédollari alla fine", num(last.get("pokedollari", 0)) + " ₽"),
            ("Mediana 28 giorni alla fine", f"{avg[-1] if avg else 0:.0f} Monete"),
            ("100 Monete al giorno dal", f"giorno {first}" if first else "mai"),
            ("Luoghi", num(last.get("luoghi", 0))), ("Pokémon", f"{num(last.get('pokemon', 0))} "
                                                               f"({num(last.get('al_lavoro', 0))} al lavoro)")]
    body = tiles(head)
    body += line_chart("ch_coins", "Incasso in Monete al giorno (mediana di 28 giorni)", labels, avg, "Monete", 100,
                       "obiettivo 100")
    body += stacked_chart("ch_csv", "Incasso al giorno per fonte", labels, series)
    body += line_chart("ch_money", "Pokédollari in cassa", labels, money, "₽")
    marks = [1, 3, 7, 14, 30, 60, 90, 120, 180, 240, 365]
    trows = [[str(int(r["giorno"])), num(r["pokedollari"]), num(r["incasso"]), f"{avg[i]:.1f}", num(r["luoghi"]),
              num(r["livelli"]), num(r["pokemon"]), num(r["al_lavoro"]), num(r["reputazione"]), num(r["paese"])]
             for i, r in enumerate(rows) if int(r["giorno"]) in marks or i == len(rows) - 1]
    body += "<details open><summary>Tappe</summary>" + table(
        ["Giorno", "₽", "Incasso", "Mediana Monete 28g", "Luoghi", "Livelli", "Pokémon", "Al lavoro", "Reputazione",
         "Paese"], trows, "num") + "</details>"
    return [section("Simulazione", body, "simulazione")], [("simulazione", "Simulazione")]


CSS = """
:root{--bg:#f9f9f9;--surface:#fff;--ink:#191919;--ink2:#666;--grid:#e6e6e6;--line:#d0d0d0;
--s1:#257de0;--s2:#f47230;--s3:#00b894;--s4:#f2a600;--s5:#ee7fac;--s6:#008a17;--s7:#6a4ce2;--ref:#666}
@media (prefers-color-scheme:dark){:root{--bg:#0b0b0b;--surface:#191919;--ink:#efefef;--ink2:#9c9c9c;
--grid:#2c2c2c;--line:#383838;--s1:#338ced;--s2:#e76624;--s3:#00a888;--s4:#d28e05;--s5:#e24d8b;--s6:#0aac23;
--s7:#9887ef;--ref:#9c9c9c}}
*{box-sizing:border-box}body{margin:0;font:14px/1.45 system-ui,-apple-system,"Segoe UI",sans-serif;
background:var(--bg);color:var(--ink)}
header{padding:16px 24px;background:var(--surface);border-bottom:1px solid var(--line);position:sticky;top:0;z-index:2}
header h1{margin:0 0 6px;font-size:20px}nav a{color:var(--ink2);margin-right:14px;text-decoration:none;font-size:13px}
nav a:hover{color:var(--ink)}main{max-width:1200px;margin:0 auto;padding:8px 24px 48px}
section{scroll-margin-top:90px;background:var(--surface);border:1px solid var(--line);border-radius:8px;padding:16px 20px;margin:16px 0}
h2{margin:0 0 12px;font-size:17px}h3{font-size:14px;margin:18px 0 8px}
.tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(170px,1fr));gap:10px;margin-bottom:12px}
.tile{border:1px solid var(--line);border-radius:6px;padding:8px 10px}.tl{font-size:12px;color:var(--ink2)}
.tv{font-size:17px;font-weight:600}
.tw{overflow-x:auto;max-height:520px;overflow-y:auto}table{border-collapse:collapse;width:100%;font-size:13px}
th{position:sticky;top:0;background:var(--surface);text-align:left;color:var(--ink2);font-weight:600}
th,td{padding:4px 8px;border-bottom:1px solid var(--grid);white-space:nowrap}
table.num td:not(:first-child),table.num th:not(:first-child){text-align:right;font-variant-numeric:tabular-nums}
.cols{display:grid;grid-template-columns:1fr 1fr;gap:16px}@media(max-width:800px){.cols{grid-template-columns:1fr}}
details{margin-top:10px}summary{cursor:pointer;color:var(--ink2)}
.chart{margin:8px 0 20px}figcaption{font-weight:600;margin-bottom:6px}
.legend{display:flex;flex-wrap:wrap;gap:4px 14px;font-size:12px;color:var(--ink2);margin-bottom:4px}
.lg{display:inline-flex;align-items:center;gap:5px}.sw{width:10px;height:10px;border-radius:2px;display:inline-block}
.s1{background:var(--s1)}.s2{background:var(--s2)}.s3{background:var(--s3)}.s4{background:var(--s4)}
.s5{background:var(--s5)}.s6{background:var(--s6)}.s7{background:var(--s7)}
.plot{position:relative}.plot svg{display:block;width:100%;height:auto;overflow:visible}
.plot text{fill:var(--ink2);font-size:11px}.tip{position:absolute;pointer-events:none;background:var(--surface);
border:1px solid var(--line);border-radius:6px;padding:6px 9px;font-size:12px;box-shadow:0 2px 8px #0003;
display:none;white-space:nowrap;z-index:3}.tip b{color:var(--ink)}.tip .r{display:flex;gap:6px;align-items:center}
.tip .v{margin-left:auto;padding-left:12px;font-variant-numeric:tabular-nums}
.meta{color:var(--ink2);font-size:12px}
"""

JS = r"""
const NS='http://www.w3.org/2000/svg';
function el(t,a,p){const e=document.createElementNS(NS,t);for(const k in a)e.setAttribute(k,a[k]);if(p)p.appendChild(e);return e}
function fmt(v){return Math.round(v).toLocaleString('it-IT')}
function nice(max){if(max<=0)return 1;const e=Math.pow(10,Math.floor(Math.log10(max)));
 for(const m of[1,2,2.5,5,10])if(m*e>=max)return m*e;return 10*e}
function frame(host,W,H,L,max,unit){const svg=el('svg',{viewBox:`0 0 ${W} ${H}`},host);const step=nice(max/4),nt=Math.max(1,Math.ceil(max/step-1e-9)),top=step*nt;
 for(let i=0;i<=nt;i++){const v=step*i,y=H-24-(H-34)*i/nt;
  el('line',{x1:L,x2:W,y1:y,y2:y,stroke:'var(--grid)','stroke-width':1},svg);
  const t=el('text',{x:L-6,y:y+4,'text-anchor':'end'},svg);t.textContent=fmt(v)}
 return {svg,top,y:v=>H-24-(H-34)*v/top}}
function xlabels(svg,labels,xs,H){const step=Math.max(1,Math.ceil(labels.length/12));
 labels.forEach((l,i)=>{if(i%step&&i!==labels.length-1)return;const t=el('text',{x:xs(i),y:H-6,'text-anchor':'middle'},svg);t.textContent=l})}
function tip(host){const d=document.createElement('div');d.className='tip';host.appendChild(d);return d}
function place(t,host,ev){const r=host.getBoundingClientRect();let x=ev.clientX-r.left+14;
 if(x+t.offsetWidth>r.width)x=ev.clientX-r.left-t.offsetWidth-14;t.style.left=x+'px';t.style.top=(ev.clientY-r.top-10)+'px'}
function stack(host,c){const W=1100,H=300,L=64,n=c.labels.length,tot=c.labels.map((_,i)=>c.series.reduce((s,a)=>s+a[i],0));
 const f=frame(host,W,H,L,Math.max(...tot,1),c.unit),bw=(W-L)/n,gap=bw>6?2:(bw>3?1:0),xs=i=>L+bw*i+bw/2;
 const t=tip(host);
 c.labels.forEach((lab,i)=>{let acc=0;const g=el('g',{},f.svg);
  c.series.forEach((a,k)=>{const v=a[i];if(!v)return;const y0=f.y(acc),y1=f.y(acc+v);acc+=v;
   el('rect',{x:L+bw*i+gap/2,y:y1,width:Math.max(bw-gap,0.5),height:Math.max(y0-y1-(bw>3?1:0),0.5),fill:`var(--s${k+1})`},g)});
  const hit=el('rect',{x:L+bw*i,y:0,width:bw,height:H-24,fill:'transparent'},f.svg);
  hit.addEventListener('mousemove',ev=>{let h=`<b>${lab}</b>`;c.series.forEach((a,k)=>{if(a[i])h+=
   `<div class="r"><i class="sw s${k+1}"></i>${c.names[k]}<span class="v">${fmt(a[i])}</span></div>`});
   h+=`<div class="r"><b>Totale</b><span class="v"><b>${fmt(tot[i])} ${c.unit}</b></span></div>`;
   t.innerHTML=h;t.style.display='block';place(t,host,ev);g.setAttribute('opacity','0.8')});
  hit.addEventListener('mouseleave',()=>{t.style.display='none';g.removeAttribute('opacity')})});
 xlabels(f.svg,c.labels,xs,H)}
function line(host,c){const W=1100,H=260,L=64,n=c.labels.length,max=Math.max(...c.values,c.ref||0,1);
 const f=frame(host,W,H,L,max,c.unit),xs=i=>n<2?L:L+(W-L)*i/(n-1);
 if(c.ref!=null){const y=f.y(c.ref);el('line',{x1:L,x2:W,y1:y,y2:y,stroke:'var(--ref)','stroke-dasharray':'4 4','stroke-width':1},f.svg);
  const t=el('text',{x:W,y:y-5,'text-anchor':'end'},f.svg);t.textContent=c.ref_label}
 el('path',{d:c.values.map((v,i)=>(i?'L':'M')+xs(i).toFixed(1)+' '+f.y(v).toFixed(1)).join(''),fill:'none',
  stroke:'var(--s1)','stroke-width':2,'stroke-linejoin':'round'},f.svg);
 xlabels(f.svg,c.labels,xs,H);const cross=el('line',{y1:10,y2:H-24,stroke:'var(--ink2)','stroke-width':1,opacity:0},f.svg);
 const dot=el('circle',{r:4,fill:'var(--s1)',stroke:'var(--surface)','stroke-width':2,opacity:0},f.svg);const t=tip(host);
 const hit=el('rect',{x:L,y:0,width:W-L,height:H-24,fill:'transparent'},f.svg);
 hit.addEventListener('mousemove',ev=>{const r=f.svg.getBoundingClientRect(),px=(ev.clientX-r.left)*W/r.width;
  const i=Math.max(0,Math.min(n-1,Math.round(n<2?0:(px-L)/(W-L)*(n-1))));const x=xs(i),y=f.y(c.values[i]);
  cross.setAttribute('x1',x);cross.setAttribute('x2',x);cross.setAttribute('opacity',1);
  dot.setAttribute('cx',x);dot.setAttribute('cy',y);dot.setAttribute('opacity',1);
  t.innerHTML=`<b>Giorno ${c.labels[i]}</b><div class="r">${c.unit}<span class="v">${fmt(c.values[i])}</span></div>`;
  t.style.display='block';place(t,host,ev)});
 hit.addEventListener('mouseleave',()=>{t.style.display='none';cross.setAttribute('opacity',0);dot.setAttribute('opacity',0)})}
document.querySelectorAll('.plot').forEach(h=>{const c=JSON.parse(h.dataset.chart);(h.dataset.kind==='stack'?stack:line)(h,c)});
"""


def page(title, parts, nav):
    links = "".join(f'<a href="#{sid}">{E(t)}</a>' for sid, t in nav)
    return (f'<!doctype html><html lang="it"><head><meta charset="utf-8"><title>{E(title)}</title>'
            f'<meta name="viewport" content="width=device-width,initial-scale=1"><style>{CSS}</style></head><body>'
            f'<header><h1>{E(title)}</h1><nav>{links}</nav></header><main>{"".join(parts)}</main>'
            f'<script>{JS}</script></body></html>')


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description="Pagina HTML da fattoria.pkf e/o dal CSV del simulatore")
    ap.add_argument("pkf", nargs="?", help="copia di fattoria.pkf")
    ap.add_argument("-c", "--csv", help="CSV di farmsim")
    ap.add_argument("-o", "--out", help="pagina da scrivere (predefinita: accanto all'ingresso, .html)")
    ap.add_argument("--data", default=os.path.join(here, "..", "project", "romfs", "data"),
                    help="cartella dei dati (con fattoria/ e unbound/)")
    a = ap.parse_args(argv)
    if not a.pkf and not a.csv:
        ap.error("serve un .pkf, un CSV o entrambi")
    parts, nav = [], []
    title = "Pokéfattoria"
    if a.pkf:
        try:
            s = load_pkf(a.pkf)
        except (OSError, ParseError) as e:
            print(f"{a.pkf}: {e}", file=sys.stderr)
            return 1
        p, n = render_pkf(s, Names(a.data))
        parts += p
        nav += n
        name = s.get("STRY", {}).get("name")
        if name:
            title += f" di {name}"
    if a.csv:
        try:
            rows = load_csv(a.csv)
        except (OSError, KeyError, ValueError) as e:
            print(f"{a.csv}: {e}", file=sys.stderr)
            return 1
        p, n = render_csv(rows)
        parts += p
        nav += n
    out = a.out or os.path.splitext(a.pkf or a.csv)[0] + ".html"
    with open(out, "w", encoding="utf-8") as fh:
        fh.write(page(title, parts, nav))
    print(f"scritto {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
