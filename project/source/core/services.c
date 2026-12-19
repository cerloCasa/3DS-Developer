// services.c - servizi della fattoria (vedi services.h).
#include "services.h"

#include <string.h>

#include "legacy.h"
#include "market.h"
#include "orders.h"
#include "town.h"
#include "stats.h"

const char *serv_status_str(serv_status s) {
    switch (s) {
    case SERV_OK: return "OK";
    case SERV_ARGS: return "Argomenti non validi";
    case SERV_NOT_OWNED: return "Servizio non comprato";
    case SERV_NO_STOCK: return "Niente in magazzino";
    case SERV_NOT_ALLOWED: return "Non si puo' con questa risorsa";
    case SERV_LIMIT: return "Limite raggiunto";
    case SERV_FULL: return "Nessun posto libero";
    }
    return "?";
}

static int32_t day_of(int64_t t) {
    int64_t d = t >= 0 ? t / SIM_MINUTES_PER_DAY : -((-t + SIM_MINUTES_PER_DAY - 1) / SIM_MINUTES_PER_DAY);
    return (int32_t)d;
}

static bool valid_res(const farmdata *fd, int res) { return res >= 0 && (unsigned)res < fd->res_count; }

unsigned services_level(const farm *f, const farmdata *fd, const char *key) {
    int p = fd_place_find(fd, key);
    if (p < 0 || (unsigned)p >= f->place_count || !f->places[p].owned) return 0;
    return f->places[p].level;
}

unsigned services_forecast_days(const farm *f, const farmdata *fd) {
    if (farm_challenge(f, CHAL_HARD_YEAR)) return 0; // "Anno difficile": niente Torre meteo
    unsigned l = services_level(f, fd, "torre");
    return l > 3 ? 3 : l;
}

// --- Terme e Palestra -----------------------------------------------------------------------

bool services_spa_paid(farm *f, const farmdata *fd, bool aura_spa, int64_t t) {
    int32_t day = day_of(t);
    if (f->sv.spa_day == day) return true;
    if (!aura_spa) {
        int coal = fd_res_find(fd, "carbone");
        if (coal < 0 || !farm_stock_take(&f->stock, coal, SERVICES_SPA_COAL)) return false;
    }
    f->sv.spa_day = day;
    return true;
}

// Cibo piu' economico in magazzino (a parita', quello che viene prima nei TSV).
static int cheapest_food(const farm *f, const farmdata *fd) {
    int best = -1;
    for (unsigned r = 0; r < fd->res_count; r++) {
        if (fd->res[r].cat != RES_FOOD || !farm_stock_count(&f->stock, (int)r)) continue;
        if (best < 0 || fd->res[r].price < fd->res[best].price) best = (int)r;
    }
    return best;
}

bool services_gym_fed(farm *f, const farmdata *fd, unsigned slot, int64_t t, int *food) {
    if (food) *food = -1;
    if (slot >= FD_MAX_LEVEL) return false;
    if (t < f->sv.gym_fed[slot]) return true;
    int r = cheapest_food(f, fd);
    if (r < 0) return false;
    farm_stock_take(&f->stock, r, 1);
    f->sv.gym_fed[slot] = t + SERVICES_GYM_FOOD_MIN;
    if (food) *food = r;
    return true;
}

// --- Scuola e Bancarella --------------------------------------------------------------------

serv_status services_school_set(farm *f, const farmdata *fd, unsigned pair, int place) {
    unsigned lvl = services_level(f, fd, "scuola");
    if (!lvl) return SERV_NOT_OWNED;
    if (pair >= lvl) return SERV_ARGS;
    if (place >= 0 && ((unsigned)place >= fd->place_count || fd->places[place].kind == PLACE_SERVICE)) return SERV_ARGS;
    f->sv.school_place[pair] = (int16_t)(place < 0 ? -1 : place);
    return SERV_OK;
}

serv_status services_stall_set(farm *f, const farmdata *fd, unsigned k, int res, uint32_t keep) {
    unsigned lvl = services_stall_slots(f, fd);
    if (!lvl) return SERV_NOT_OWNED;
    if (k >= lvl || k >= FARM_STALLS) return SERV_ARGS;
    if (res >= 0 && (!valid_res(fd, res) || !market_sells(fd, res))) return SERV_NOT_ALLOWED;
    f->sv.stalls[k].res = (int16_t)(res < 0 ? -1 : res);
    f->sv.stalls[k].keep = res < 0 ? 0 : keep;
    return SERV_OK;
}

unsigned services_stall_slots(const farm *f, const farmdata *fd) {
    unsigned lvl = services_level(f, fd, "bancarella");
    return lvl ? lvl + (farm_perk(f, PERK_STALL) ? 1u : 0u) : 0u; // miglioria "Bancarella grande"
}

// Vende una parte della domanda rimasta: le ore che restano fino alla chiusura se la dividono.
static void stall_hour(farm *f, const farmdata *fd, int64_t t, int hour, sim_report *rep) {
    unsigned lvl = services_stall_slots(f, fd);
    for (unsigned k = 0; k < lvl && k < FARM_STALLS; k++) {
        const farm_stall *st = &f->sv.stalls[k];
        if (st->res < 0 || !market_sells(fd, st->res)) continue;
        unsigned demand = town_market_demand(f, fd, st->res, t), sold = market_sold_today(f, st->res, t);
        if (sold >= demand) continue;
        uint32_t left = demand - sold, hours = (uint32_t)(SERVICES_STALL_CLOSE - hour);
        uint32_t qty = (left + hours - 1) / hours;
        uint32_t have = farm_stock_count(&f->stock, st->res);
        if (have <= st->keep) continue;
        if (qty > have - st->keep) qty = have - st->keep;
        // Prima le unita' con meno stelle.
        for (unsigned s = 1; s <= 3 && qty; s++) {
            uint32_t n = farm_stock_count_stars(&f->stock, st->res, s);
            if (n > qty) n = qty;
            if (!n) continue;
            uint64_t earned = 0;
            if (market_sell(f, fd, st->res, s, n, t, &earned) == MARKET_OK) {
                qty -= n;
                stats_move_income(f, INCOME_MARKET, INCOME_STALL, earned, t);
                if (rep) rep->stall_money += (uint32_t)earned;
            }
        }
    }
}

// --- Museo ----------------------------------------------------------------------------------

bool services_museum_accepts(const farmdata *fd, int res) {
    if (!valid_res(fd, res)) return false;
    const fd_res *r = &fd->res[res];
    return r->cat == RES_ITEM || (r->cat == RES_RAW && r->price >= SERVICES_MUSEUM_MIN_PRICE);
}

bool services_museum_has(const farm *f, int res) {
    for (unsigned k = 0; k < f->sv.museum_n; k++)
        if (f->sv.museum[k] == res) return true;
    return false;
}

serv_status services_museum_donate(farm *f, const farmdata *fd, int res, uint32_t qty, unsigned *rep) {
    if (rep) *rep = 0;
    if (!services_level(f, fd, "museo")) return SERV_NOT_OWNED;
    if (!qty || !valid_res(fd, res)) return SERV_ARGS;
    if (!services_museum_accepts(fd, res)) return SERV_NOT_ALLOWED;
    if (farm_stock_count(&f->stock, res) < qty) return SERV_NO_STOCK;
    farm_stock_take(&f->stock, res, qty);
    unsigned pts = 0;
    uint32_t price = fd->res[res].price;
    if (!services_museum_has(f, res) && f->sv.museum_n < FARM_MUSEUM_MAX) {
        f->sv.museum[f->sv.museum_n++] = (int16_t)res; // vetrina nuova
        pts += 2 + price / 100;
        qty--;
    }
    f->sv.museum_value += qty * price;
    pts += f->sv.museum_value / SERVICES_MUSEUM_VALUE;
    f->sv.museum_value %= SERVICES_MUSEUM_VALUE;
    if (pts) farm_rep_add(f, pts);
    if (rep) *rep = pts;
    return SERV_OK;
}

// --- Molo -----------------------------------------------------------------------------------

unsigned services_ships_week(const farm *f, const farmdata *fd) {
    unsigned lvl = services_level(f, fd, "molo");
    if (!lvl) return 0;
    town_fx fx;
    town_effects(f, fd, &fx);
    return lvl + fx.dock + (farm_perk(f, PERK_SHIP) ? 1u : 0u); // miglioria "Gru del Molo"
}

unsigned services_ships_left(const farm *f, const farmdata *fd, int64_t now) {
    unsigned max = services_ships_week(f, fd), used = f->sv.ship_week == orders_week(now) ? f->sv.ships_week_n : 0;
    return max > used ? max - used : 0;
}

uint32_t services_ship_cap(unsigned days) { return days == 1 ? 40 : days == 2 ? 100 : days == 3 ? 200 : 0; }

uint32_t services_ship_pay(const farmdata *fd, int res, unsigned stars, uint32_t qty) {
    if (!valid_res(fd, res)) return 0;
    float v = (float)fd->res[res].price * SERVICES_SHIP_PAY * market_star_mult(stars) * (float)qty;
    return (uint32_t)(v + 0.5f);
}

serv_status services_ship(farm *f, const farmdata *fd, int res, unsigned stars, uint32_t qty, unsigned days,
                          int64_t now) {
    if (!services_level(f, fd, "molo")) return SERV_NOT_OWNED;
    if (!valid_res(fd, res) || stars < 1 || stars > 3 || !qty || days < 1 || days > 3) return SERV_ARGS;
    if (!market_sells(fd, res)) return SERV_NOT_ALLOWED;
    if (qty > services_ship_cap(days) || !services_ships_left(f, fd, now)) return SERV_LIMIT;
    int slot = -1;
    for (unsigned k = 0; k < FARM_SHIPS && slot < 0; k++)
        if (f->sv.ships[k].res < 0) slot = (int)k;
    if (slot < 0) return SERV_FULL;
    if (farm_stock_count_stars(&f->stock, res, stars) < qty) return SERV_NO_STOCK;
    farm_stock_take_stars(&f->stock, res, stars, qty);
    int32_t week = orders_week(now);
    if (f->sv.ship_week != week) f->sv.ship_week = week, f->sv.ships_week_n = 0;
    f->sv.ships_week_n++;
    uint32_t pay = services_ship_pay(fd, res, stars, qty);
    if (farm_challenge(f, CHAL_HALF_MARKET)) pay = (uint32_t)((float)pay * LEGACY_HALF_MARKET + 0.5f);
    f->sv.ships[slot] = (farm_ship){(int16_t)res, (uint8_t)stars, (uint16_t)qty, pay, now, now + (int64_t)days * SIM_MINUTES_PER_DAY};
    return SERV_OK;
}

void services_minute(farm *f, const farmdata *fd, int64_t t, sim_report *rep) {
    for (unsigned k = 0; k < FARM_SHIPS; k++) {
        farm_ship *s = &f->sv.ships[k];
        if (s->res < 0 || t < s->end) continue;
        f->money += s->money;
        stats_income(f, INCOME_SHIPS, s->money, t);
        if (rep) rep->ship_money += s->money, rep->ships++;
        memset(s, 0, sizeof(*s));
        s->res = -1;
    }
    if (t % 60) return;
    sim_date d;
    sim_date_from_minutes(t, &d);
    if (d.hour >= SERVICES_STALL_OPEN && d.hour < SERVICES_STALL_CLOSE) stall_hour(f, fd, t, d.hour, rep);
}
