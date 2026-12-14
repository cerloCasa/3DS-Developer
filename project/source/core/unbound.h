// unbound.h - lettura dei Pokemon di Pokemon Unbound (motore CFRU, v2.1.x).
//
// Formati ricavati da PUSE (MIT, github.com/Zannael/PUSE) e verificati sul
// salvataggio reale: party da 100 byte non cifrati, PC con record compressi
// da 58 byte sparsi in piu' regioni del salvataggio.
#pragma once

#include <stdbool.h>

#include "gen3save.h"
#include "pk.h"

#define UNBOUND_SIG_A 0x01121999u
#define UNBOUND_SIG_B 0x01121998u

#define UNBOUND_PARTY_MAX   6
#define UNBOUND_BOX_COUNT   24
#define UNBOUND_BOX_SLOTS   30
#define UNBOUND_PRESET_BOX  UNBOUND_BOX_COUNT // box nascosto "Preset" (sezione 0)
#define UNBOUND_SHINY_THRESHOLD 16

#define UNBOUND_PARTY_SIZE 100
#define UNBOUND_BOX_SIZE   58

bool unbound_detect(const gen3_save *save);

void unbound_trainer(const gen3_save *save, char *name, unsigned name_size, uint32_t *otid);

unsigned unbound_party_count(const gen3_save *save);
bool unbound_party_get(const gen3_save *save, unsigned index, pk_mon *out);

// box 0..23 = box normali, UNBOUND_PRESET_BOX = Preset. slot 0..29.
bool unbound_box_get(const gen3_save *save, unsigned box, unsigned slot, pk_mon *out);

// --- Scrittura -------------------------------------------------------------
// Le modifiche avvengono sul posto nello slot attivo (come PUSE) e ogni
// sezione toccata riceve subito il checksum ricalcolato. Il Preset e la
// squadra sono in sola lettura per la banca.

// true se tutti i checksum delle sezioni che la Pokebanca sa ricalcolare
// combaciano: se no la versione del gioco e' diversa e non si scrive nulla.
bool unbound_checksums_ok(const gen3_save *save);

// Scrive un record da 58 byte nel box (0..23). rec == NULL svuota lo slot.
bool unbound_box_set(gen3_save *save, unsigned box, unsigned slot, const uint8_t *rec);
// Copia i 58 byte grezzi di uno slot del box (anche vuoto).
bool unbound_box_raw(const gen3_save *save, unsigned box, unsigned slot, uint8_t rec[UNBOUND_BOX_SIZE]);
// Slot vuoto: in Unbound sono 58 byte a zero (PUSE release_pc_mon).
bool unbound_box_slot_empty(const uint8_t rec[UNBOUND_BOX_SIZE]);

// Primo posto libero nei box 1-24 (il Preset escluso). false = PC pieno.
bool unbound_pc_find_free(const gen3_save *save, unsigned *box, unsigned *slot);

// Flag "catturato" del Pokedex (numero nazionale 1..809).
bool unbound_dex_caught(const gen3_save *save, unsigned national);

// Decodifica di un singolo record (utile anche per la banca e i test).
void unbound_decode_party(const uint8_t *rec, pk_mon *out);
void unbound_decode_box(const uint8_t *rec, pk_mon *out);
