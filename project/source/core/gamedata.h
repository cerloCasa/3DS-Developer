// gamedata.h - tabelle di un gioco (nomi di specie, mosse, strumenti, abilita').
//
// Le tabelle stanno in file TSV in una cartella per gioco (es. romfs:/data/unbound),
// cosi' supportare una nuova romhack significa aggiungere file, non codice.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char *name;
    uint8_t growth;        // curva di crescita Gen3 (0..5)
    uint16_t abilities[3]; // slot 0, slot 1, nascosta
    uint8_t gender;        // soglia genere (0 = solo maschi, 254 = solo femmine, 255 = senza genere)
    uint8_t types[2];      // numerazione CFRU (vedi pk_type_name); uguali se monotipo
    uint16_t dex;          // numero del Pokedex nazionale (0 = nessun flag nel Pokedex)
} gd_species;

typedef struct {
    char **names;
    unsigned count;
} gd_names;

typedef struct {
    gd_species *species;
    unsigned species_count; // indicizzato per ID interno
    gd_names moves, items, abilities;
    uint8_t *egg_exclude; // per specie: 1 = mai in vendita come uovo (egg_exclude.tsv, facoltativo)
} gamedata;

// Carica species.tsv, moves.tsv, items.tsv, abilities.tsv da `dir`.
bool gamedata_load(gamedata *gd, const char *dir);
void gamedata_free(gamedata *gd);

const gd_species *gd_species_get(const gamedata *gd, unsigned id); // NULL se sconosciuta

// Abilita' effettiva per lo slot (0, 1, 2 = nascosta). Se la specie non ha
// una seconda abilita', lo slot 1 usa la prima, come fa il gioco.
unsigned gd_species_ability(const gd_species *s, unsigned slot);
const char *gd_species_name(const gamedata *gd, unsigned id);
const char *gd_move_name(const gamedata *gd, unsigned id);
const char *gd_item_name(const gamedata *gd, unsigned id);
const char *gd_ability_name(const gamedata *gd, unsigned id);

// Livello corrispondente a `exp` con la curva Gen3 indicata.
uint8_t gd_level_from_exp(uint8_t growth, uint32_t exp);
// Esperienza minima per il livello `level` (1..100).
uint32_t gd_exp_for_level(uint8_t growth, unsigned level);
