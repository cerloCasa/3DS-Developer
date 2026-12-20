#include "market.h"

#include "town.h"
#include "festival.h"
#include "guide.h"
#include "events.h"
#include "legacy.h"
#include "stats.h"

#include <stdlib.h>
#include <string.h>

#define SALT_PRICE 0x50524943u
#define SALT_OFFER 0x4F464652u

const char *market_status_str(market_status s) {
    switch (s) {
    case MARKET_OK: return "Fatto";
    case MARKET_NOT_TRADED: return "Il mercato non la tratta";
    case MARKET_NO_STOCK: return "Non ce n'e' abbastanza";
    case MARKET_NO_MONEY: return "Pokedollari insufficienti";
    case MARKET_ARGS: return "Quantita' non valida";
    }
    return "?";
}

float market_star_mult(unsigned stars) { return stars >= 3 ? 1.6f : stars == 2 ? 1.25f : 1.0f; }

bool market_sells(const farmdata *fd, int res) {
    return res >= 0 && (unsigned)res < fd->res_count && fd->res[res].price > 0 && fd->res[res].cat != RES_POKEMON &&
           fd->res[res].cat != RES_DECOR; // le decorazioni non si vendono
}

bool market_buys(const farmdata *fd, int res) { return market_sells(fd, res) && fd->res[res].cat != RES_ITEM; }

int market_offer(const farmdata *fd, const sim_date *d) {
    unsigned n = 0;
    for (unsigned r = 0; r < fd->res_count; r++) n += market_sells(fd, (int)r);
    if (!n) return -1;
    unsigned k = sim_day_seed(d->year, d->month, d->day, SALT_OFFER) % n;
    for (unsigned r = 0; r < fd->res_count; r++)
        if (market_sells(fd, (int)r) && !k--) return (int)r;
    return -1;
}

float market_factor(const farmdata *fd, int res, const sim_date *d) {
    // Il seme dipende dalla chiave, non dall'indice: aggiungere una riga al TSV non
    // cambia l'andamento delle altre risorse.
    uint32_t h = 2166136261u;
    for (const char *k = fd->res[res].key; *k; k++) h = (h ^ (uint8_t)*k) * 16777619u;
    uint32_t roll = sim_day_seed(d->year, d->month, d->day, SALT_PRICE ^ h) % 1001u;
    float f = MARKET_DAY_MIN + (MARKET_DAY_MAX - MARKET_DAY_MIN) * (float)roll / 1000.0f;
    if (market_offer(fd, d) == res) f *= MARKET_OFFER;
    if (sim_is_fair_day(d)) f *= MARKET_FAIR;
    f *= festival_price_mult(fd, festival_on(d), res);
    return f;
}

static uint32_t unit_price(float price) {
    uint32_t p = (uint32_t)(price + 0.5f);
    return p ? p : 1;
}

uint32_t market_price(const farmdata *fd, int res, unsigned stars, const sim_date *d) {
    if (!market_sells(fd, res)) return 0;
    return unit_price((float)fd->res[res].price * market_factor(fd, res, d) * market_star_mult(stars));
}

static int32_t day_of(int64_t now) {
    int64_t d = now >= 0 ? now / SIM_MINUTES_PER_DAY : -((-now + SIM_MINUTES_PER_DAY - 1) / SIM_MINUTES_PER_DAY);
    return (int32_t)d;
}

unsigned market_sold_today(const farm *f, int res, int64_t now) {
    if (f->market_day != day_of(now) || res < 0 || (unsigned)res >= f->sold_n || !f->sold) return 0;
    return f->sold[res];
}

static uint64_t quote_from(const farm *f, const farmdata *fd, int res, unsigned stars, uint32_t qty, unsigned sold,
                           int64_t now) {
    sim_date d;
    sim_date_from_minutes(now, &d);
    float full = (float)fd->res[res].price * market_factor(fd, res, &d) * market_star_mult(stars);
    if (farm_challenge(f, CHAL_HALF_MARKET)) full *= LEGACY_HALF_MARKET; // sfida "Mercato a meta'"
    unsigned demand = town_market_demand(f, fd, res, now); // mercato coperto del paese
    uint64_t total = 0;
    for (uint32_t k = 0; k < qty; k++) {
        unsigned n = sold + k; // unita' gia' vendute oggi prima di questa
        float mult = 1.0f;
        if (n >= demand) {
            mult = 1.0f - MARKET_OVER_STEP * (float)(n - demand + 1);
            if (mult < MARKET_OVER_FLOOR) mult = MARKET_OVER_FLOOR;
        }
        total += unit_price(full * mult);
    }
    return total;
}

uint64_t market_quote(const farm *f, const farmdata *fd, int res, unsigned stars, uint32_t qty, int64_t now) {
    if (!market_sells(fd, res)) return 0;
    return quote_from(f, fd, res, stars, qty, market_sold_today(f, res, now), now);
}

market_status market_sell(farm *f, const farmdata *fd, int res, unsigned stars, uint32_t qty, int64_t now,
                          uint64_t *earned) {
    if (earned) *earned = 0;
    if (!market_sells(fd, res)) return MARKET_NOT_TRADED;
    if (!qty || stars < 1 || stars > 3) return MARKET_ARGS;
    if (farm_stock_count_stars(&f->stock, res, stars) < qty) return MARKET_NO_STOCK;
    // Nuovo giorno: la domanda si rinnova.
    int32_t day = day_of(now);
    if (!f->sold || f->sold_n != fd->res_count) {
        uint16_t *v = calloc(fd->res_count, sizeof(*v));
        if (!v) return MARKET_ARGS;
        free(f->sold);
        f->sold = v;
        f->sold_n = fd->res_count;
        f->market_day = day;
    }
    if (f->market_day != day) {
        memset(f->sold, 0, f->sold_n * sizeof(*f->sold));
        f->market_day = day;
    }
    uint64_t got = quote_from(f, fd, res, stars, qty, f->sold[res], now);
    farm_stock_take_stars(&f->stock, res, stars, qty);
    uint32_t s = f->sold[res] + qty;
    f->sold[res] = (uint16_t)(s > UINT16_MAX ? UINT16_MAX : s);
    f->money += (int64_t)got;
    stats_income(f, INCOME_MARKET, got, now);
    tasks_note(f, TASK_SELL, res, qty, now);
    farm_event e = {.t = now, .kind = EV_SELL, .param = (uint8_t)stars, .place = -1, .res = (int16_t)res,
                    .qty = (uint16_t)(qty > 0xFFFF ? 0xFFFF : qty), .money = (uint32_t)(got > UINT32_MAX ? UINT32_MAX : got)};
    events_add(f, &e);
    if (earned) *earned = got;
    return MARKET_OK;
}

uint32_t market_buy_price(const farmdata *fd, int res) {
    if (!market_buys(fd, res)) return 0;
    return (uint32_t)((float)fd->res[res].price * MARKET_BUY + 0.999f);
}

market_status market_buy(farm *f, const farmdata *fd, int res, uint32_t qty, uint64_t *cost) {
    if (cost) *cost = 0;
    if (!market_buys(fd, res)) return MARKET_NOT_TRADED;
    if (!qty || qty > 9999) return MARKET_ARGS;
    uint64_t c = (uint64_t)market_buy_price(fd, res) * qty;
    if (f->money < 0 || (uint64_t)f->money < c) return MARKET_NO_MONEY;
    if (!farm_stock_add(&f->stock, res, 1, qty)) return MARKET_ARGS;
    f->money -= (int64_t)c;
    if (cost) *cost = c;
    return MARKET_OK;
}
