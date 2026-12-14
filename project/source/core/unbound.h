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

// Decodifica di un singolo record (utile anche per la banca e i test).
void unbound_decode_party(const uint8_t *rec, pk_mon *out);
void unbound_decode_box(const uint8_t *rec, pk_mon *out);
