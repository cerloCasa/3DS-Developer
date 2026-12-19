// farmrom.h - dati della ROM che servono alla Pokefattoria, letti una volta sola.
//
// La simulazione non legge mai la ROM: pensione, schiuse, fossili, mosse nuove ed
// evoluzioni usano questa copia in memoria. Senza ROM (farmdata.rom == NULL) la
// pensione e il Laboratorio fossili restano chiusi e le mosse non si imparano.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "gamedata.h"
#include "gbarom.h"

typedef struct farmrom_s {
    unsigned species_count;
    uint16_t *bst;            // somma delle statistiche base (0 = sconosciuta)
    uint8_t (*egg_groups)[2];
    uint8_t *egg_cycles;      // cicli alla schiusa: in fattoria un ciclo e' un'ora
    uint16_t *prevo;          // specie da cui si evolve (0 = nessuna)
    uint32_t *evo_start;      // evoluzioni dirette in evos[evo_start[s] .. +evo_count[s]]
    uint8_t *evo_count;
    gbarom_evo *evos;
    uint32_t *learn_start;    // mosse per livello in learn[learn_start[s] .. +learn_count[s]]
    uint16_t *learn_count;
    gbarom_learn *learn;
} farmrom;

bool farmrom_load(farmrom *r, const gbarom *rom, const gamedata *gd);
void farmrom_free(farmrom *r);

bool farmrom_has(const farmrom *r, unsigned species);
// Forma base della famiglia (si risale l'evoluzione fino in fondo).
unsigned farmrom_base(const farmrom *r, unsigned species);
bool farmrom_undiscovered(const farmrom *r, unsigned species); // entrambi i gruppi "Sconosciuto"
bool farmrom_is_ditto(const farmrom *r, unsigned species);     // gruppo Ditto

// Mosse imparate salendo dal livello `from` (escluso) a `to` (incluso): vanno negli
// slot vuoti, le altre si contano come saltate. Restituisce quante imparate.
unsigned farmrom_learn_levels(const farmrom *r, unsigned species, unsigned from, unsigned to, uint16_t moves[4],
                              unsigned *skipped);
// Mosse iniziali a un livello, come GiveMonInitialMoveset: le piu' recenti scalano le prime.
void farmrom_initial_moves(const farmrom *r, unsigned species, unsigned level, uint16_t moves[4]);

#define FARMROM_EVO_ITEM 7 // metodo CFRU: strumento usato (extra 254 = solo femmine)
