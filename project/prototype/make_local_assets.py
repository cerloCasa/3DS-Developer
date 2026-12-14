#!/usr/bin/env python3
"""Estrae dalla TUA ROM di Unbound gli sprite e i dati delle mosse per il prototipo.

Il risultato (assets.local.js e ui-fase2.local.html) resta sul tuo PC: e' ignorato da git perche'
contiene grafica dei giochi. Il prototipo lo carica se esiste, altrimenti
mostra le icone segnaposto.

La lettura degli sprite segue PUSE (MIT, github.com/Zannael/PUSE,
backend/core/graphics.py): tabelle di puntatori del motore DPE, LZ77 del BIOS
GBA, grafica 4bpp a tile 8x8.

Uso: py -3 prototype/make_local_assets.py "<rom Unbound .gba>"
Poi apri prototype/ui-fase2.local.html.
"""

import base64
import hashlib
import json
import struct
import sys
import zlib
from pathlib import Path

UNBOUND_211_SHA256 = "7aa25bbf568f7cfcf6ee1cf2e9e6ff637350b3d0705c2375cabb6baa7d9739f7"

# Posizioni (nella ROM) dei puntatori alle tabelle grafiche, motore gen3-dpe-v1.
TABLES = {"front": 296, "normal": 304, "shiny": 308, "icons": 312, "icon_indices": 316, "icon_palettes": 320}
MOVES_TABLE = 0x900000  # gBattleMoves di Unbound 2.1.1: 12 byte per mossa
TYPES = {0: "Normal", 1: "Fighting", 2: "Flying", 3: "Poison", 4: "Ground", 5: "Rock", 6: "Bug", 7: "Ghost",
         8: "Steel", 10: "Fire", 11: "Water", 12: "Grass", 13: "Electric", 14: "Psychic", 15: "Ice",
         16: "Dragon", 17: "Dark", 23: "Fairy"}
CATEGORY = {0: "Fisica", 1: "Speciale", 2: "Stato"}

# Specie usate nel prototipo (squadra reale + Pokemon d'esempio).
SPECIES = [335, 1023, 496, 225, 41, 1, 4, 7, 25, 133, 147, 500, 392, 398, 663, 532, 346, 246, 283, 277, 280, 94, 175]

BASE_STATS = 0x19E0C9C      # 28 byte per specie, tipi ai byte 6 e 7
EVO_TABLE = 0x19F3A7A       # 16 evoluzioni x 8 byte per specie
LEARNSET_TABLE = 0x1A2457C  # puntatori alle mosse per livello (u16 mossa, u8 livello; fine 00 00 FF)

HERE = Path(__file__).resolve().parent
DATA = HERE.parent / "romfs" / "data" / "unbound"
MOVES_TSV, SPECIES_TSV, ITEMS_TSV = DATA / "moves.tsv", DATA / "species.tsv", DATA / "items.tsv"
TYPE_IDS = TYPES  # per i metodi che usano un tipo come parametro


def read_tsv(path):
    out = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        cols = line.split("\t")
        out[int(cols[0])] = cols[1]
    return out


def evo_text(method, param, extra, items, moves):
    """Descrizione breve del metodo di evoluzione (metodi CFRU)."""
    gender = {254: " (femmina)", 0: ""}.get(extra, "")
    return {
        1: "Amicizia",
        2: "Amicizia (giorno)",
        3: "Amicizia (notte)",
        4: f"Lv {param}",
        5: "Scambio",
        6: f"Scambio con {items.get(param, '?')}",
        7: f"{items.get(param, '?')}{gender}",
        17: f"Mossa {TYPE_IDS.get(param, '?')}",
        20: f"Lv {param} (maschio)",
        21: f"Lv {param} (femmina)",
        22: f"Lv {param} (notte)",
        23: f"Lv {param} (giorno)",
        26: f"Conosce {moves.get(param, '?')}",
        34: f"{items.get(param, '?')} (luogo)",
    }.get(method, "Condizione speciale")


def ptr(rom, off):
    return struct.unpack_from("<I", rom, off)[0] - 0x08000000


def lz77(rom, off):
    size = int.from_bytes(rom[off + 1:off + 4], "little")
    out, pos = bytearray(), off + 4
    while len(out) < size:
        flags = rom[pos]
        pos += 1
        for bit in range(7, -1, -1):
            if len(out) >= size:
                break
            if flags & (1 << bit):
                a, b = rom[pos], rom[pos + 1]
                pos += 2
                n, dist = (a >> 4) + 3, ((a & 15) << 8) + b + 1
                for _ in range(min(n, size - len(out))):
                    out.append(out[-dist])
            else:
                out.append(rom[pos])
                pos += 1
    return bytes(out)


def png(tiles, pal, w, h):
    colors = []
    for i in range(16):
        c = struct.unpack_from("<H", pal, i * 2)[0]
        colors.append(bytes(((c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31, ((c >> 10) & 31) * 255 // 31, 255 if i else 0)))
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        for x in range(w):
            p = ((y // 8) * (w // 8) + x // 8) * 32 + (y % 8) * 4 + (x % 8) // 2
            rows += colors[(tiles[p] >> (4 * (x % 2))) & 15]

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    raw = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    raw += chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b"")
    return "data:image/png;base64," + base64.b64encode(raw).decode()


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 1
    rom = Path(sys.argv[1]).read_bytes()
    if hashlib.sha256(rom).hexdigest() != UNBOUND_211_SHA256:
        print("ROM non riconosciuta: serve Pokemon Unbound 2.1.1.1 (hash diverso).")
        return 1

    names = read_tsv(SPECIES_TSV)
    items = read_tsv(ITEMS_TSV)
    move_names = read_tsv(MOVES_TSV)

    # Evoluzioni: 16 voci da 8 byte per specie (metodo, parametro, specie, extra).
    count = max(names) + 1
    evos, parent = {}, {}
    for s in range(1, count):
        out = []
        for k in range(16):
            method, param, target, extra = struct.unpack_from("<HHHH", rom, EVO_TABLE + s * 128 + k * 8)
            if method == 0 or method >= 0xFD or target == 0 or target == s or target not in names:
                continue  # vuota, mega/gigamax o forma di se' stesso
            out.append({"id": target, "how": evo_text(method, param, extra, items, move_names)})
            parent.setdefault(target, s)
        evos[s] = out

    def family(s):
        root = s
        while root in parent and parent[root] != root:
            root = parent[root]
        stages, layer = [], [{"id": root, "how": ""}]
        while layer and len(stages) < 4:
            stages.append(layer)
            layer = [e for x in layer for e in evos.get(x["id"], [])]
        return stages

    def learnset(s):
        q, out = ptr(rom, LEARNSET_TABLE + s * 4), []
        while len(out) < 80:
            move, level = struct.unpack_from("<HB", rom, q)
            if move == 0 and level == 0xFF:
                break
            out.append([level, move_names.get(move, str(move))])
            q += 3
        return out

    species_info = {s: {"family": family(s), "learnset": learnset(s)} for s in SPECIES}
    all_ids = set(SPECIES) | {e["id"] for s in SPECIES for st in species_info[s]["family"] for e in st}

    t = {k: ptr(rom, v) for k, v in TABLES.items()}
    sprites = {}
    for sid in sorted(all_ids):
        front = lz77(rom, ptr(rom, t["front"] + sid * 8))[:2048]
        normal = lz77(rom, ptr(rom, t["normal"] + sid * 8))[:32]
        shiny = lz77(rom, ptr(rom, t["shiny"] + sid * 8))[:32]
        icon_tiles = rom[ptr(rom, t["icons"] + sid * 4):][:512]
        icon_pal = rom[ptr(rom, t["icon_palettes"] + rom[t["icon_indices"] + sid] * 8):][:32]
        sprites[sid] = {"front": png(front, normal, 64, 64), "shiny": png(front, shiny, 64, 64),
                        "icon": png(icon_tiles, icon_pal, 32, 32)}

    moves = {}
    for line in MOVES_TSV.read_text(encoding="utf-8").splitlines():
        mid, name = line.split("\t", 1)
        e = rom[MOVES_TABLE + int(mid) * 12:][:12]
        if e[2] in TYPES:
            moves[name] = {"type": TYPES[e[2]], "power": e[1], "acc": e[3], "pp": e[4], "cat": CATEGORY.get(e[10], "?")}

    def types_of(sid):
        t1, t2 = rom[BASE_STATS + sid * 28 + 6], rom[BASE_STATS + sid * 28 + 7]
        return [TYPES.get(t1, "Normal")] + ([TYPES.get(t2, "Normal")] if t2 != t1 else [])

    def stats_of(sid):  # PS, Att, Dif, Vel, AtSp, DfSp (ordine Gen3)
        return list(rom[BASE_STATS + sid * 28:BASE_STATS + sid * 28 + 6])

    sprites = {sid: dict(v, name=names[sid], types=types_of(sid), stats=stats_of(sid)) for sid, v in sprites.items()}
    js = "window.LOCAL_ASSETS = " + json.dumps({"sprites": sprites, "moves": moves, "species": species_info}) + ";\n"
    (HERE / "assets.local.js").write_text(js, encoding="utf-8")
    # Copia del prototipo con gli asset gia' dentro: si apre ovunque, anche senza file accanto.
    html = (HERE / "ui-fase2.html").read_text(encoding="utf-8")
    # Prezzi del negozio: sempre quelli attuali di romfs/config/negozio.ini.
    ini = (HERE.parent / "romfs" / "config" / "negozio.ini").read_text(encoding="utf-8")
    start = html.index('<script type="text/plain" id="negozio-ini">\n') + len('<script type="text/plain" id="negozio-ini">\n')
    end = html.index("</script>", start)
    if html[start:end] != ini:
        print("Nota: il negozio.ini incorporato in ui-fase2.html è diverso da romfs/config/negozio.ini; nella versione local uso quello di romfs.")
    html = html[:start] + ini + html[end:]
    (HERE / "ui-fase2.local.html").write_text(html.replace("<!--LOCAL_ASSETS-->", "<script>" + js + "</script>"),
                                              encoding="utf-8", newline="\n")
    print(f"Scritti assets.local.js e ui-fase2.local.html: {len(sprites)} specie, {len(moves)} mosse")
    return 0


if __name__ == "__main__":
    sys.exit(main())
