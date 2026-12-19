// nursery.h - crescita dei Pokemon in fattoria: pensione e uova, schiuse, fossili,
// Caramelle Rare e pietre evolutive. Tutto usa i dati della ROM (fd->rom): senza,
// la pensione e il Laboratorio fossili sono chiusi e gli oggetti non hanno effetto.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "farmrom.h"
#include "gamedata.h"
#include "sim.h"

#define NURSERY_EGG_MIN (12 * 60)       // un uovo ogni 12-24 ore
#define NURSERY_EGG_SPREAD (12 * 60)
#define NURSERY_HIDDEN_PERCENT 60
#define NURSERY_HATCH_FRIENDSHIP 120    // come le uova schiuse nel gioco
#define NURSERY_SHINY_ODDS 4096         // 1 su 4096 (soglia di Unbound)
#define NURSERY_FOSSIL_LEVEL 5
#define NURSERY_EXPERT_JOB 6            // genitore esperto: mestiere 6 o piu'
#define NURSERY_JOB_INHERIT_MAX 3

typedef enum {
    BREED_OK = 0,
    BREED_NO_ROM,
    BREED_EGG,          // un uovo non alleva
    BREED_LEGEND,       // i leggendari non si allevano
    BREED_UNDISCOVERED, // gruppo "Sconosciuto" (baby compresi)
    BREED_DITTOS,       // due Ditto
    BREED_GENDER,       // stesso sesso, o senza sesso con un non-Ditto
    BREED_GROUP,        // nessun gruppo uova in comune
} breed_check;

breed_check nursery_compatible(const farm *f, const farmdata *fd, const gamedata *gd, unsigned a, unsigned b);
const char *nursery_check_str(breed_check c);
// Specie dell'uovo (forma base della madre o del genitore che non e' Ditto), 0 se nessuna.
unsigned nursery_egg_species(const farm *f, const farmdata *fd, const gamedata *gd, unsigned a, unsigned b);
// Moltiplicatore della catena delle schiuse: x1, x2 dopo 5 uova, x4 dopo 15, x6 dopo 30.
unsigned nursery_chain_mult(unsigned chain);

// Un minuto della pensione: coppie, uova pronte (cibo e letto permettendo).
// Restituisce true se ha aggiunto Pokemon (lo stato della simulazione va rifatto).
bool nursery_daycare_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep);
// Un minuto di un uovo in un posto di lavoro. true = si e' schiuso.
bool nursery_egg_minute(farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, sim_report *rep);
// Rianima un fossile: Pokemon interno di livello 5. -1 se manca la ROM, l'elenco o un letto.
int nursery_fossil(farm *f, const farmdata *fd, const gamedata *gd, uint32_t seed);

// Mosse imparate da un Pokemon interno salito dal livello `from` (escluso) al suo livello.
unsigned nursery_learn(farm_mon *m, const farmdata *fd, unsigned from, unsigned *skipped);

typedef struct {
    uint16_t learned[4];
    unsigned nlearned, nskipped;
    uint16_t species_from;      // pietre: specie prima dell'evoluzione
} nursery_result;

// Caramella Rara dal magazzino: +1 livello a un Pokemon interno, con le mosse nuove.
farm_action nursery_use_candy(farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, nursery_result *out);
// Specie in cui la pietra `res` fa evolvere il Pokemon (0 = nessuna).
unsigned nursery_stone_target(const farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int res);
// Pietra evolutiva dal magazzino su un Pokemon interno: stesso PID, mestiere e amicizia.
farm_action nursery_use_stone(farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int res,
                              nursery_result *out);
