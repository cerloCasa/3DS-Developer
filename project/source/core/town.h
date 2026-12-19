// town.h - il paese vicino: livelli, opere del paese e fattoria didattica.
//
// Il livello del paese (1..5) si calcola dalla reputazione e dalle opere finite,
// quindi non scende mai. Ogni livello nuovo arriva con una lettera:
//   2 Villaggio  reputazione 2
//   3 Paese      reputazione 4 e 1 opera   mercato coperto: 3 risorse al giorno con domanda +20%
//   4 Cittadina  reputazione 7 e 3 opere   stazione: visitatori +25%, una visita in piu' del venditore
//   5 Citta'     reputazione 10 e 5 opere  grande fiera la prima domenica del mese, cliente speciale
//                                          due volte al mese
//
// Le opere (opere.tsv) si fanno una alla volta: si donano risorse a rate e ogni
// TOWN_REP_VALUE ₽ di valore donato (prezzi base) danno un punto reputazione. A opera
// finita il bonus vale per sempre.
//
// Fattoria didattica: con la Biglietteria, dalle 10 alle 19 a ogni ora piena si conta
// l'attrattiva dei Pokemon al lavoro (fino al tetto del livello); alle 20 si incassa.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "sim.h"

#define TOWN_LEVELS 5
#define TOWN_REP_VALUE 2000     // ₽ di valore donato per un punto reputazione
#define TOWN_MARKET_BOOSTED 3   // risorse con la domanda piu' alta al mercato coperto
#define TOWN_MARKET_BOOST 1.2f
#define TOWN_OPEN_HOUR 10       // prima ora contata dalla Biglietteria
#define TOWN_CLOSE_HOUR 20      // incasso (le ore contate sono 10..19)
#define TOWN_STATION_PERCENT 125

unsigned town_level(const farm *f, const farmdata *fd);
unsigned town_works_done(const farm *f, const farmdata *fd);
bool town_work_done(const farm *f, int work);
// Opera in corso: quella gia' iniziata, altrimenti la prima non finita (-1 = nessuna).
int town_current_work(const farm *f, const farmdata *fd);
// Percentuale (0..100) dell'opera in corso, in valore.
unsigned town_work_percent(const farm *f, const farmdata *fd);

// Bonus delle opere finite.
typedef struct {
    float explore;              // durata delle esplorazioni
    unsigned dock;              // spedizioni in piu' al Molo (fase 6)
    float prod[FD_MAX_PLACES];  // resa per luogo
    float sun[FD_MAX_PLACES];   // resa per luogo quando c'e' il sole
    unsigned attract;           // attrattiva in piu'
    float health;               // probabilita' di raffreddore
} town_fx;
void town_effects(const farm *f, const farmdata *fd, town_fx *out);

typedef enum {
    TOWN_OK = 0,
    TOWN_NO_WORK,       // nessuna opera da fare
    TOWN_ARGS,
    TOWN_NO_STOCK,
    TOWN_FULL,          // quella richiesta e' gia' completa
} town_status;
const char *town_status_str(town_status s);

// Dona fino a `qty` unita' della richiesta `need` dell'opera in corso (prima quelle con
// meno stelle). *given = unita' donate davvero (si ferma a quelle che mancano).
town_status town_donate(farm *f, const farmdata *fd, unsigned need, uint32_t qty, int64_t now, uint32_t *given);

// Mercato coperto: le risorse con la domanda +20% nel giorno di `now` (anche sotto il
// livello 3, cosi' la Gazzetta puo' annunciarle). Restituisce quante.
unsigned town_market_boosted(const farmdata *fd, int64_t now, int16_t out[TOWN_MARKET_BOOSTED]);
// Domanda giornaliera della risorsa con il mercato coperto, se il paese ce l'ha.
unsigned town_market_demand(const farm *f, const farmdata *fd, int res, int64_t now);

// Grande fiera: la prima domenica del mese, dal livello 5.
bool town_grand_fair(const farm *f, const farmdata *fd, const sim_date *d);
// Giorno della seconda visita del cliente speciale (livello 5), nell'altra meta' del mese.
unsigned town_legend_day2(int year, int month);

// Fattoria didattica.
unsigned town_mon_points(const farm *f, const farmdata *fd, unsigned mon); // 0 se non lavora
unsigned town_attraction(const farm *f, const farmdata *fd);              // senza tetto
unsigned town_attraction_cap(unsigned ticket_level);                     // 30..150
unsigned town_ticket_price(unsigned ticket_level);                       // ₽ per punto
unsigned town_ticket_level(const farm *f, const farmdata *fd);            // 0 = niente Biglietteria

// Ogni minuto della simulazione (lavora all'ora piena): lettere dei livelli nuovi,
// visitatori e incasso della Biglietteria.
void town_minute(farm *f, const farmdata *fd, int64_t t, sim_report *rep);
// Manda le lettere dei livelli raggiunti (anche dopo una donazione).
void town_check_level(farm *f, const farmdata *fd, int64_t t);
// Cromatico (interni: flag; banca e prestiti: dal PID e dall'ID allenatore).
bool town_mon_shiny(const farm_mon *m);
