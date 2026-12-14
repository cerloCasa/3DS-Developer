#!/usr/bin/env python3
"""Converte le tabelle dati di PUSE nel formato della Pokebanca.

PUSE (https://github.com/Zannael/PUSE, licenza MIT) contiene i dati di
Pokemon Unbound estratti dalla ROM. Questo script li trasforma in file TSV
semplici da leggere in C sul 3DS:

  species.tsv    id  nome  curva_crescita  abilita1  abilita2  abilita_nascosta  soglia_genere  tipo1  tipo2  nazionale
                 (tipi con la numerazione CFRU: 0 Normale ... 17 Buio, 23 Folletto;
                  nazionale = numero del Pokedex nazionale, 0 se la specie non ha un flag nel Pokedex)
  moves.tsv      id  nome
  items.tsv      id  nome
  abilities.tsv  id  nome

Il numero nazionale arriva da pokedex_species_map.json di PUSE
(3ds-homebrew/romfs/data/), da copiare nella stessa cartella dei dati.

Uso:
  python3 scripts/import_puse_data.py <cartella PUSE/backend/data> romfs/data/unbound
"""

import json
import sys
from pathlib import Path


def read_id_name(path):
    out = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if ":" not in line:
            continue
        key, name = line.split(":", 1)
        if key.strip().isdigit():
            out[int(key)] = name.strip()
    return out


def write_tsv(path, rows):
    with path.open("w", encoding="utf-8", newline="\n") as f:
        for row in rows:
            f.write("\t".join(str(c) for c in row) + "\n")


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 1
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    dst.mkdir(parents=True, exist_ok=True)

    species = read_id_name(src / "pokemon.txt")
    growth = json.loads((src / "species_growth_rates.json").read_text(encoding="utf-8"))
    abilities = json.loads((src / "species_abilities_meta.json").read_text(encoding="utf-8"))
    identity = json.loads((src / "species_identity_meta.json").read_text(encoding="utf-8"))
    types = json.loads((src / "species_types.json").read_text(encoding="utf-8"))
    dex_file = src / "pokedex_species_map.json"
    dex = json.loads(dex_file.read_text(encoding="utf-8"))["species_to_dex"] if dex_file.exists() else {}

    rows = []
    for sid in sorted(species):
        if sid == 0:
            continue
        k = str(sid)
        ab = abilities.get(k, {})
        rows.append([
            sid,
            species[sid],
            growth.get(k, {}).get("growth_rate", 0),
            ab.get("ability_1_id", 0),
            ab.get("ability_2_id", 0),
            ab.get("hidden_ability_id", 0),
            identity.get(k, {}).get("gender_threshold", 127),
            types.get(k, {}).get("type1_id", 0),
            types.get(k, {}).get("type2_id", types.get(k, {}).get("type1_id", 0)),
            dex.get(k, 0),
        ])
    write_tsv(dst / "species.tsv", rows)

    for name in ("moves", "items", "abilities"):
        table = read_id_name(src / f"{name}.txt")
        write_tsv(dst / f"{name}.tsv", sorted(table.items()))

    print(f"species: {len(rows)}  ->  {dst}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
