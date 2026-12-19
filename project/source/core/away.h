// away.h - viaggi fuori dalla fattoria: esplorazioni, missioni di soccorso, uova e
// selvatici trovati per strada, e la scadenza dei prestiti.
//
// I Pokemon in viaggio non producono e perdono energia come al lavoro. Le esplorazioni
// fanno salire il mestiere "Esploratore"; le missioni di soccorso danno EXP e il
// mestiere del luogo richiesto. Tutto si risolve nella simulazione, al minuto del ritorno.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "sim.h"

#define AWAY_EXPLORE_MAX 3          // esplorazioni insieme (piu' una missione di soccorso)
#define AWAY_RESCUE_REPUTATION 2
#define AWAY_RESCUE_EXP_LEVEL 3     // in missione l'EXP vale come in un luogo di livello 3
#define AWAY_GIFT_HOURS 24          // uova e selvatici aspettano un giorno
#define AWAY_LOOT_RATE 0.5f         // unita' per ora e per Pokemon (prima di livello e mestiere)

typedef enum {
    AWAY_OK = 0,
    AWAY_BAD,           // argomenti non validi
    AWAY_LOCKED,        // reputazione troppo bassa
    AWAY_HOURS,         // durata non prevista (esplorazioni: 4, 8 o 24 ore)
    AWAY_TEAM,          // squadra di 1-3 Pokemon
    AWAY_UNAVAILABLE,   // uovo, prestito, gia' in viaggio o ripetuto
    AWAY_TYPES,         // nessun Pokemon dei tipi della regione
    AWAY_BUSY,          // troppi viaggi insieme
    AWAY_NO_OFFER,      // nessuna missione oggi
    AWAY_TAKEN,         // missione gia' accettata
    AWAY_REQUIREMENT,   // la squadra non soddisfa la richiesta
} away_result;

const char *away_result_str(away_result r);

// Parte un'esplorazione dal minuto f->last_seen.
away_result away_explore(farm *f, const farmdata *fd, const gamedata *gd, int region, unsigned hours,
                         const unsigned mons[], unsigned n);

// Missione di soccorso del giorno di f->last_seen (si prepara una volta al giorno).
void away_rescue_refresh(farm *f, const farmdata *fd);
bool away_rescue_fits(const farm *f, const farmdata *fd, const gamedata *gd, const unsigned mons[], unsigned n);
away_result away_rescue_accept(farm *f, const farmdata *fd, const gamedata *gd, const unsigned mons[], unsigned n);

// Fine minuto: ritorni dai viaggi, prestiti scaduti, regali scaduti.
// true se i Pokemon sono cambiati (lo stato della simulazione va rifatto).
bool away_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep);

// Accoglie un uovo o un selvatico (serve un letto). *mon = indice del nuovo Pokemon.
farm_action away_gift_accept(farm *f, const farmdata *fd, const gamedata *gd, unsigned k, int *mon);
void away_gift_decline(farm *f, unsigned k);

// Tipi della specie come bit (numerazione CFRU).
uint32_t away_species_types(const gamedata *gd, unsigned species);
// Forma base allevabile a caso con uno dei tipi (serve la ROM: 0 senza).
unsigned away_base_species(const farmdata *fd, const gamedata *gd, uint32_t types, uint32_t seed);
// Come away_base_species, di tutti i tipi e solo fino alla fascia max_tier dell'Agenzia.
unsigned away_base_species_tier(const farmdata *fd, const gamedata *gd, int max_tier, uint32_t seed);
// Mette un uovo o un selvatico fra i regali (24 ore); PID e IV dal seme. Senza posto va perso.
void away_add_gift(farm *f, farm_gift_kind kind, unsigned species, unsigned level, uint32_t seed, int64_t t,
                   sim_report *rep);
// Uovo interno di livello 1 (cicli dalla ROM, 20 senza). Restituisce l'indice o -1.
int away_new_egg(farm *f, const farmdata *fd, const gamedata *gd, unsigned species, uint32_t pid, const uint8_t ivs[6]);
