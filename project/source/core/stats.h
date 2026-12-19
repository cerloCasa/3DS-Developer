// stats.h - statistiche, registro dei mestieri e Pokemon del mese.
//
// Statistiche: un anello di 30 giorni (produzione per risorsa, ₽ per fonte, Monete
// cambiate, minuti di lavoro per luogo) e i totali di sempre. Il giorno e' quello del
// minuto dell'evento: nella simulazione il minuto simulato, per le azioni del fattore
// f->last_seen.
//
// Registro dei mestieri: una voce per specie che ha lavorato, con i minuti di lavoro,
// il miglior livello di mestiere (e il luogo) e le targhe del Pokemon del mese.
//
// Pokemon del mese: ogni Pokemon al lavoro accumula il valore (prezzi base) della
// sua parte di produzione. Il primo del mese a mezzanotte vince chi ha il valore
// piu' alto: targa, +1 livello di mestiere nel luogo principale e una lettera. Poi
// tutti ripartono da zero.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "sim.h"

// Voce del giorno di `t` (la crea, azzerando i giorni saltati).
farm_day *stats_day(farm *f, int64_t t);
// Voce di `days_ago` giorni fa (0 = oggi rispetto a t), NULL se non c'e'.
const farm_day *stats_day_get(const farm *f, int64_t t, unsigned days_ago);

void stats_income(farm *f, farm_income src, uint64_t money, int64_t t);
void stats_move_income(farm *f, farm_income from, farm_income to, uint64_t money, int64_t t);
void stats_produced(farm *f, const farmdata *fd, int res, uint32_t qty, int64_t t); // conta anche per la festa
void stats_coins(farm *f, int coins, int64_t t); // > 0 comprate, < 0 vendute
void stats_work(farm *f, int place, int64_t t);  // un minuto di lavoro
// Totali di sempre dai contatori del sim_report (fine di sim_advance).
void stats_add_report(farm *f, const sim_report *rep);
uint64_t stats_income_total(const farm *f);

// --- Registro dei mestieri ---------------------------------------------------------------

int registry_find(const farm *f, unsigned species);
int registry_index(farm *f, unsigned species); // la crea se manca (-1 = registro pieno)
// Un minuto di lavoro della voce `k` con il livello di mestiere `level` nel luogo `place`.
void registry_work(farm *f, int k, unsigned level, int place);

// --- Pokemon del mese --------------------------------------------------------------------

// Fine minuto: al primo del mese a mezzanotte premia il Pokemon del mese passato.
void stats_minute(farm *f, const farmdata *fd, int64_t t, sim_report *rep);
// Luogo principale: quello con piu' punti di mestiere (-1 = nessuno).
int stats_main_place(const farm *f, const farm_mon *m);
