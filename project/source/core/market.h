// market.h - mercato della Pokefattoria: vendite con prezzi del giorno e domanda,
// acquisti a prezzo fisso.
//
// Prezzo di vendita di un'unita' = prezzo base
//   x andamento del giorno (0,7..1,4, dal seme della data e della risorsa)
//   x 1,6 se la risorsa e' l'offerta del giorno (una al giorno)
//   x 1,2 la domenica (fiera)
//   x stelle (1, 1,25, 1,6).
// La domanda giornaliera (risorse.tsv) e' la quantita' pagata a prezzo pieno: oltre,
// ogni unita' vale il 2% in meno, fino al 30% del prezzo del giorno. Si rinnova a mezzanotte.
// Gli acquisti costano 3,5 volte il prezzo base, sempre a 1 stella: comprare per
// rivendere non conviene mai.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "sim.h"

#define MARKET_DAY_MIN 0.7f
#define MARKET_DAY_MAX 1.4f
#define MARKET_OFFER 1.6f
#define MARKET_FAIR 1.2f
#define MARKET_OVER_STEP 0.02f
#define MARKET_OVER_FLOOR 0.3f
#define MARKET_BUY 3.5f

typedef enum {
    MARKET_OK = 0,
    MARKET_NOT_TRADED,  // il mercato non tratta questa risorsa
    MARKET_NO_STOCK,
    MARKET_NO_MONEY,
    MARKET_ARGS,
} market_status;

const char *market_status_str(market_status s);

float market_star_mult(unsigned stars);
bool market_sells(const farmdata *fd, int res); // il mercato la compra dal fattore
bool market_buys(const farmdata *fd, int res);  // il fattore la puo' comprare (niente oggetti rari)

int market_offer(const farmdata *fd, const sim_date *d); // risorsa in offerta, -1 se nessuna
float market_factor(const farmdata *fd, int res, const sim_date *d); // andamento x offerta x fiera
// Prezzo pieno di oggi per un'unita' con quelle stelle (almeno 1 ₽).
uint32_t market_price(const farmdata *fd, int res, unsigned stars, const sim_date *d);

unsigned market_sold_today(const farm *f, int res, int64_t now);
// Ricavo per `qty` unita' vendute adesso (tiene conto di quelle gia' vendute oggi).
uint64_t market_quote(const farm *f, const farmdata *fd, int res, unsigned stars, uint32_t qty, int64_t now);
market_status market_sell(farm *f, const farmdata *fd, int res, unsigned stars, uint32_t qty, int64_t now,
                          uint64_t *earned);

uint32_t market_buy_price(const farmdata *fd, int res);
market_status market_buy(farm *f, const farmdata *fd, int res, uint32_t qty, uint64_t *cost);
