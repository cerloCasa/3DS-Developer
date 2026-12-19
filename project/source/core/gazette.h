// gazette.h - Gazzetta della fattoria: un numero nuovo ogni mattina alle 6.
//
// Tutto e' calcolato dai semi della data e dallo stato della partita, quindi non
// serve salvarla: la tendenza dei prezzi di domani per 2-3 risorse, il meteo (e con
// la Torre meteo i 3 giorni dopo), le voci su fiera, venditore ambulante, asta e
// cliente speciale, il prodotto del concorso, il paese (mercato coperto, lavori
// dell'opera in corso, incasso della Biglietteria), un consiglio e una notizia buffa.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "sim.h"

#define GAZETTE_HOUR 6
#define GAZETTE_TRENDS 3
#define GAZETTE_FORECAST 3

typedef struct {
    sim_date date;                  // giorno del numero
    sim_weather weather;
    unsigned forecast_n;            // 0 senza la Torre meteo
    sim_weather forecast[GAZETTE_FORECAST];
    unsigned trend_n;
    int16_t trend_res[GAZETTE_TRENDS];
    float trend[GAZETTE_TRENDS];    // prezzo di domani / prezzo di oggi
    bool fair_today, fair_tomorrow;
    bool vendor_today, vendor_tomorrow;
    bool auction_today, auction_tomorrow;
    farm_lot lots[FARM_LOTS];       // anteprima dei lotti (sabato e domenica)
    bool legend_rumor;              // il cliente speciale arriva entro 3 giorni
    uint8_t town_level;             // livello del paese (1..5)
    bool grand_fair;                // la fiera di oggi o di domani e' la grande fiera del paese
    uint8_t market_boost_n;         // mercato coperto (dal livello 3): domanda +20% oggi
    int16_t market_boost[3];
    int16_t work;                   // opera in corso (-1 = nessuna)
    uint8_t work_percent;
    uint32_t tickets;               // ultimo incasso della Biglietteria (ieri sera o stasera)
    int16_t contest_res;            // prodotto del concorso della settimana (-1 = nessuno)
    bool contest_new;               // il lunedi' lo annuncia
    int tip;                        // indice in fd->tips (-1 = nessuno)
    int news;                       // indice in fd->news (-1 = nessuna)
    uint32_t news_mon;              // id del Pokemon della notizia
    bool birthday;                  // compleanno del fattore: pagina speciale
    int8_t title;                   // titolo mostrato dal fattore (-1 = nessuno)
} gazette;

// Numero in edicola al minuto `now` (prima delle 6 quello del giorno prima).
void gazette_build(const farm *f, const farmdata *fd, const gamedata *gd, int64_t now, gazette *out);
// Testo della notizia con il nome del Pokemon al posto di {nome}.
bool gazette_news_text(const farm *f, const farmdata *fd, const gazette *g, fd_lang lang, char *out, size_t size);
