// services.h - servizi della fattoria (fase 6, blocco 2).
//
//   Silo         capienza dei depositi dei campi +25% per livello (farm_capacity)
//   Torre meteo  previsioni per 1, 2 o 3 giorni secondo il livello (Gazzetta)
//   Terme        riposo x3 (posti come un luogo di lavoro); costano 2 Carbone al giorno,
//                gratis con l'aura di Heatran. Senza Carbone e' un riposo normale
//   Palestra     EXP x3 (livello della Palestra), 1 cibo ogni 4 ore per posto (il piu'
//                economico in magazzino); senza cibo non si allena. Non produce e non stanca
//   Scuola       coppie maestro (posto pari) e allievo (posto dispari): con il maestro a
//                mestiere >= 6 nel luogo scelto, l'allievo sale 3 volte piu' in fretta, fino
//                ai punti del maestro. Nessuno dei due produce
//   Bancarella   un posto per livello: a ogni ora dalle 8 alle 19 vende una parte della
//                domanda rimasta, al prezzo del giorno, lasciando la scorta scelta
//   Museo        si donano oggetti e risorse grezze di valore (prezzo >= 40): la prima unita'
//                di ogni risorsa riempie una vetrina, il resto da' reputazione a valore
//   Molo         spedizioni di 1-3 giorni pagate x2,5 il prezzo base (stelle comprese) al
//                ritorno; a settimana tante quanti i livelli (+1 con il Faro)
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "sim.h"

#define SERVICES_SILO_PERCENT 25
#define SERVICES_SPA_COAL 2
#define SERVICES_SPA_REST 3.0f
#define SERVICES_GYM_EXP 3
#define SERVICES_GYM_FOOD_MIN (4 * 60)
#define SERVICES_SCHOOL_MASTER 6
#define SERVICES_SCHOOL_MULT 3
#define SERVICES_STALL_OPEN 8
#define SERVICES_STALL_CLOSE 20
#define SERVICES_MUSEUM_MIN_PRICE 40
#define SERVICES_MUSEUM_VALUE 2000   // ₽ donati per un punto, dopo la vetrina
#define SERVICES_SHIP_PAY 2.5f

typedef enum {
    SERV_OK = 0,
    SERV_ARGS,
    SERV_NOT_OWNED,     // servizio non comprato
    SERV_NO_STOCK,
    SERV_NOT_ALLOWED,   // risorsa non adatta
    SERV_LIMIT,         // spedizioni della settimana finite, o carico troppo grande
    SERV_FULL,          // nessun posto libero
} serv_status;
const char *serv_status_str(serv_status s);

unsigned services_level(const farm *f, const farmdata *fd, const char *key); // 0 = non comprato

// Torre meteo: giorni di previsione (0 senza Torre).
unsigned services_forecast_days(const farm *f, const farmdata *fd);

// Terme: paga il Carbone del giorno se serve (true = riposo x3 oggi).
bool services_spa_paid(farm *f, const farmdata *fd, bool aura_spa, int64_t t);
// Palestra: il posto e' nutrito al minuto t (prende un cibo se serve). Il cibo usato in *food.
bool services_gym_fed(farm *f, const farmdata *fd, unsigned slot, int64_t t, int *food);

// Scuola: mestiere insegnato dalla coppia `pair` (un luogo di lavoro, -1 = nessuno).
serv_status services_school_set(farm *f, const farmdata *fd, unsigned pair, int place);

// Bancarella: posto k (0..livello-1), risorsa (-1 = libera) e scorta da tenere.
serv_status services_stall_set(farm *f, const farmdata *fd, unsigned k, int res, uint32_t keep);

// Museo.
bool services_museum_accepts(const farmdata *fd, int res);
bool services_museum_has(const farm *f, int res);
// Dona `qty` unita' (prima quelle con meno stelle). *rep = punti reputazione guadagnati.
serv_status services_museum_donate(farm *f, const farmdata *fd, int res, uint32_t qty, unsigned *rep);

// Molo.
unsigned services_stall_slots(const farm *f, const farmdata *fd);  // posti della Bancarella (0 = non comprata)
unsigned services_ships_week(const farm *f, const farmdata *fd);   // spedizioni concesse a settimana
unsigned services_ships_left(const farm *f, const farmdata *fd, int64_t now);
uint32_t services_ship_cap(unsigned days);                          // unita' per 1, 2 o 3 giorni
uint32_t services_ship_pay(const farmdata *fd, int res, unsigned stars, uint32_t qty);
serv_status services_ship(farm *f, const farmdata *fd, int res, unsigned stars, uint32_t qty, unsigned days,
                          int64_t now);

// Ogni minuto della simulazione: ritorno delle navi e vendite della Bancarella (all'ora piena).
void services_minute(farm *f, const farmdata *fd, int64_t t, sim_report *rep);
