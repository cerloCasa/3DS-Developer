#!/usr/bin/env python3
"""Crea un salvataggio di test con Pokemon nei box, partendo da uno vero.

Converte i Pokemon della squadra nel formato compresso dei box (58 byte) e li
mette in slot scelti apposta: primo box, un record a cavallo fra due settori,
box 20 e 23 (che stanno in settori diversi) e il box Preset. I checksum
vengono ricalcolati, cosi' il gioco accetta il file. Il layout segue
Unbound-Cloud (server/src/SaveBlockProcessing.py), indipendente da unbound.c.

Uso: python3 make_box_fixture.py <in.sav> <out.sav>
Stampa le attese "box slot specie nickname" da confrontare con pkdump.
"""

import struct
import sys

SECTOR = 0x1000
BLOCK_DATA = 0xFF0
MON = 58
PER_BOX = 30

# (blocco iniziale, offset di partenza) come StartingBoxMemoryOffsets di Unbound-Cloud
START = {2: 0xF18, 3: 0, 5: 4, 6: 0, 7: 0, 8: 0, 9: 0, 10: 0, 11: 0, 12: 0, 13: 0, 30: 0xB0C, 31: 0}


def active_sections(d):
    best = None
    for slot in (0, 1):
        secs, cnt = {}, None
        for i in range(14):
            off = (slot * 14 + i) * SECTOR
            sid, = struct.unpack_from("<H", d, off + 0xFF4)
            secs[sid] = off
            cnt, = struct.unpack_from("<I", d, off + 0xFFC)
        if len(secs) == 14 and (best is None or cnt > best[0]):
            best = (cnt, secs)
    return best[1]


def block_offset(secs, block):
    return secs[block] if block < 14 else block * SECTOR


def write_stream(d, secs, first_block, stream_index, rec):
    """Scrive rec nel flusso che parte da first_block, come SaveMemorySubset."""
    block, pos = first_block, START[first_block]
    skip = stream_index * MON
    while skip:
        n = min(skip, BLOCK_DATA - pos)
        pos += n
        skip -= n
        if pos >= BLOCK_DATA:
            block, pos = block + 1, START[block + 1]
    for b in rec:
        d[block_offset(secs, block) + pos] = b
        pos += 1
        if pos >= BLOCK_DATA:
            block, pos = block + 1, START[block + 1]


# Lunghezza del checksum per sezione (profilo unbound-2.1.1.1 di PUSE).
# La sezione 4 non ha un checksum ricalcolabile; i settori 30-31 non ne hanno.
CHECKSUM_LEN = {0: 3876, 13: 1104}


def fix_checksums(d, secs):
    """Ricalcola i checksum dello slot attivo, come fa il gioco."""
    for sid, off in secs.items():
        if sid == 4:
            continue
        n = CHECKSUM_LEN.get(sid, BLOCK_DATA)
        s = sum(struct.unpack_from("<%dI" % (n // 4), d, off)) & 0xFFFFFFFF
        struct.pack_into("<H", d, off + 0xFF6, ((s >> 16) + (s & 0xFFFF)) & 0xFFFF)


def party_to_box(p):
    """Record party (100 byte) -> record box compresso (58 byte)."""
    g, a, e, x = p[32:44], p[44:56], p[56:68], p[68:80]
    r = bytearray(MON)
    r[0:28] = p[0:28]
    r[28:30] = g[0:2]      # specie
    r[30:32] = g[2:4]      # strumento
    r[32:36] = g[4:8]      # exp
    r[36] = g[8]           # pp up
    r[37] = g[9]           # amicizia
    r[38] = g[10]          # ball
    moves = [struct.unpack_from("<H", a, 2 * i)[0] & 0x3FF for i in range(4)]
    packed = sum(m << (10 * i) for i, m in enumerate(moves))
    r[39:44] = packed.to_bytes(5, "little")
    r[44:50] = e[0:6]      # EV
    r[50] = x[0]           # pokerus
    r[51] = x[1]           # luogo di cattura
    r[52:54] = x[2:4]
    r[54:58] = x[4:8]      # IV + uovo + abilita' nascosta
    return bytes(r)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    d = bytearray(open(src, "rb").read())
    secs = active_sections(d)
    party = d[secs[1] + 56: secs[1] + 56 + 600]
    mons = [party_to_box(party[i * 100:(i + 1) * 100]) for i in range(5)]

    # (box 1-based, slot 1-based, indice mon)
    placements = [(1, 1, 0), (3, 11, 1), (19, 30, 2), (20, 1, 3), (23, 30, 4), (24, 30, 0)]
    for box, slot, mi in placements:
        idx = (box - 1) * PER_BOX + (slot - 1)
        if box <= 19:
            write_stream(d, secs, 5, idx, mons[mi])
        elif box <= 22:
            write_stream(d, secs, 30, idx - 19 * PER_BOX, mons[mi])
        else:
            write_stream(d, secs, 2, idx - 22 * PER_BOX, mons[mi])
        sp, = struct.unpack_from("<H", mons[mi], 28)
        print(f"box {box} slot {slot} specie {sp}")

    # Preset (Unbound-Cloud lo chiama box 25): blocco 0 da 0xB0.
    off = secs[0] + 0xB0 + 4 * MON
    d[off:off + MON] = mons[1]
    print(f"box preset slot 5 specie {struct.unpack_from('<H', mons[1], 28)[0]}")

    fix_checksums(d, secs)
    open(dst, "wb").write(d)


if __name__ == "__main__":
    main()
