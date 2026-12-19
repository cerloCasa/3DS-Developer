// town.c - paese, opere del paese e fattoria didattica (vedi town.h).
#include "town.h"

#include <string.h>

#include "decor.h"
#include "festival.h"
#include "legacy.h"
#include "farmrom.h"
#include "mail.h"
#include "market.h"
#include "orders.h"
#include "roster.h"
#include "stats.h"
#include "unbound.h"

#define SALT_MARKET_HALL 0x48414C4Cu

const char *town_status_str(town_status s) {
    switch (s) {
    case TOWN_OK: return "OK";
    case TOWN_NO_WORK: return "Nessuna opera da fare";
    case TOWN_ARGS: return "Argomenti non validi";
    case TOWN_NO_STOCK: return "Niente in magazzino";
    case TOWN_FULL: return "Ne hanno gia' abbastanza";
    }
    return "?";
}

static uint32_t next(uint32_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

static int32_t day_of(int64_t t) {
    int64_t d = t >= 0 ? t / SIM_MINUTES_PER_DAY : -((-t + SIM_MINUTES_PER_DAY - 1) / SIM_MINUTES_PER_DAY);
    return (int32_t)d;
}

// --- Livello e opere ----------------------------------------------------------------------

bool town_work_done(const farm *f, int work) { return work >= 0 && work < 32 && (f->town.done >> work & 1); }

unsigned town_works_done(const farm *f, const farmdata *fd) {
    unsigned n = 0;
    for (unsigned w = 0; w < fd->work_count; w++) n += town_work_done(f, (int)w);
    return n;
}

unsigned town_level(const farm *f, const farmdata *fd) {
    static const uint8_t REP[TOWN_LEVELS] = {0, 2, 4, 7, 10}, WORKS[TOWN_LEVELS] = {0, 0, 1, 3, 5};
    unsigned works = town_works_done(f, fd), level = 1;
    for (unsigned l = 1; l < TOWN_LEVELS; l++)
        if (f->reputation >= REP[l] && works >= WORKS[l]) level = l + 1;
    return level;
}

int town_current_work(const farm *f, const farmdata *fd) {
    int w = f->town.work;
    if (w >= 0 && (unsigned)w < fd->work_count && !town_work_done(f, w)) return w;
    for (unsigned k = 0; k < fd->work_count; k++)
        if (!town_work_done(f, (int)k)) return (int)k;
    return -1;
}

// Donazioni gia' fatte all'opera `w` (quelle salvate valgono solo per l'opera iniziata).
static uint32_t given_for(const farm *f, int w, unsigned need) {
    return f->town.work == w && need < FARM_WORK_NEEDS ? f->town.given[need] : 0;
}

unsigned town_work_percent(const farm *f, const farmdata *fd) {
    int w = town_current_work(f, fd);
    if (w < 0) return 100;
    const fd_work *x = &fd->works[w];
    uint64_t need = 0, got = 0;
    for (unsigned k = 0; k < x->n; k++) {
        uint32_t price = fd->res[x->res[k]].price ? fd->res[x->res[k]].price : 1;
        need += (uint64_t)x->qty[k] * price;
        got += (uint64_t)given_for(f, w, k) * price;
    }
    return need ? (unsigned)(got * 100 / need) : 100;
}

void town_effects(const farm *f, const farmdata *fd, town_fx *out) {
    out->explore = 1.0f;
    out->dock = 0;
    out->attract = 0;
    out->health = 1.0f;
    for (unsigned p = 0; p < FD_MAX_PLACES; p++) out->prod[p] = out->sun[p] = 1.0f;
    for (unsigned w = 0; w < fd->work_count; w++) {
        if (!town_work_done(f, (int)w)) continue;
        const fd_work *x = &fd->works[w];
        switch (x->fx) {
        case WORK_FX_EXPLORE: out->explore *= x->value; break;
        case WORK_FX_DOCK: out->dock += (unsigned)(x->value + 0.5f); break;
        case WORK_FX_ATTRACT: out->attract += (unsigned)(x->value + 0.5f); break;
        case WORK_FX_HEALTH: out->health *= x->value; break;
        case WORK_FX_PROD:
        case WORK_FX_SUN:
            for (unsigned p = 0; p < FD_MAX_PLACES; p++)
                if (x->places >> p & 1) (x->fx == WORK_FX_PROD ? out->prod : out->sun)[p] *= x->value;
            break;
        default: break;
        }
    }
}

static void post(farm *f, uint8_t kind, uint8_t param, int64_t t) {
    farm_mail m = {.kind = kind, .client = -1, .param = param, .time = t, .res = -1};
    mail_post(f, &m);
}

void town_check_level(farm *f, const farmdata *fd, int64_t t) {
    unsigned level = town_level(f, fd);
    if (f->town.level < 1) f->town.level = 1;
    while (f->town.level < level) post(f, MAIL_TOWN_LEVEL, ++f->town.level, t);
}

town_status town_donate(farm *f, const farmdata *fd, unsigned need, uint32_t qty, int64_t now, uint32_t *given) {
    if (given) *given = 0;
    int w = town_current_work(f, fd);
    if (w < 0) return TOWN_NO_WORK;
    const fd_work *x = &fd->works[w];
    if (need >= x->n || !qty) return TOWN_ARGS;
    if (f->town.work != w) { // opera nuova: si riparte da zero
        f->town.work = (int8_t)w;
        memset(f->town.given, 0, sizeof(f->town.given));
    }
    uint32_t left = x->qty[need] - f->town.given[need];
    if (!left) return TOWN_FULL;
    uint32_t have = farm_stock_count(&f->stock, x->res[need]);
    if (!have) return TOWN_NO_STOCK;
    if (qty > left) qty = left;
    if (qty > have) qty = have;
    farm_stock_take(&f->stock, x->res[need], qty);
    f->town.given[need] = (uint16_t)(f->town.given[need] + qty);
    if (given) *given = qty;
    // Reputazione: un punto ogni TOWN_REP_VALUE ₽ donati (meno di un ordine con le stesse risorse).
    f->town.rep_value += qty * fd->res[x->res[need]].price;
    if (f->town.rep_value >= TOWN_REP_VALUE) {
        farm_rep_add(f, f->town.rep_value / TOWN_REP_VALUE);
        f->town.rep_value %= TOWN_REP_VALUE;
    }
    bool complete = true;
    for (unsigned k = 0; k < x->n; k++) complete &= f->town.given[k] >= x->qty[k];
    if (complete) {
        f->town.done |= 1u << w;
        f->town.work = -1;
        memset(f->town.given, 0, sizeof(f->town.given));
        post(f, MAIL_WORK_DONE, (uint8_t)w, now);
    }
    town_check_level(f, fd, now);
    return TOWN_OK;
}

// --- Mercato coperto, grande fiera, cliente speciale ----------------------------------------

unsigned town_market_boosted(const farmdata *fd, int64_t now, int16_t out[TOWN_MARKET_BOOSTED]) {
    sim_date d;
    sim_date_from_minutes(now, &d);
    int16_t cand[256];
    unsigned nc = 0;
    for (unsigned r = 0; r < fd->res_count && nc < 256; r++)
        if (market_sells(fd, (int)r) && fd->res[r].demand) cand[nc++] = (int16_t)r;
    uint32_t s = sim_day_seed(d.year, d.month, d.day, SALT_MARKET_HALL);
    unsigned n = 0;
    while (n < TOWN_MARKET_BOOSTED && nc) {
        unsigned i = next(&s) % nc;
        out[n++] = cand[i];
        cand[i] = cand[--nc];
    }
    return n;
}

unsigned town_market_demand(const farm *f, const farmdata *fd, int res, int64_t now) {
    float mult = festival_demand_mult(fd, festival_at(now), res);
    if (farm_perk(f, PERK_DEMAND)) mult *= LEGACY_DEMAND_MULT; // miglioria "Insegna al mercato"
    unsigned demand = (unsigned)((float)fd->res[res].demand * mult + 0.5f);
    if (town_level(f, fd) < 3) return demand;
    int16_t b[TOWN_MARKET_BOOSTED];
    unsigned n = town_market_boosted(fd, now, b);
    for (unsigned k = 0; k < n; k++)
        if (b[k] == res) return (unsigned)((float)demand * TOWN_MARKET_BOOST + 0.5f);
    return demand;
}

bool town_grand_fair(const farm *f, const farmdata *fd, const sim_date *d) {
    return d->wday == 0 && d->day <= 7 && town_level(f, fd) >= 5;
}

unsigned town_legend_day2(int year, int month) {
    // Nell'altra meta' del mese rispetto alla prima visita (orders_legend_day: 1..28).
    unsigned d1 = orders_legend_day(year, month);
    return d1 <= 14 ? d1 + 14 : d1 - 14;
}

// --- Fattoria didattica ---------------------------------------------------------------------

bool town_mon_shiny(const farm_mon *m) {
    if (m->origin == MON_INTERNAL) return (m->flags & FARM_MON_SHINY) != 0;
    uint32_t v = (m->otid >> 16) ^ (m->otid & 0xFFFF) ^ (m->pid >> 16) ^ (m->pid & 0xFFFF);
    return v < UNBOUND_SHINY_THRESHOLD;
}

unsigned town_mon_points(const farm *f, const farmdata *fd, unsigned mon) {
    static const uint8_t TIER_PTS[TIER_COUNT] = {1, 2, 4, 8};
    if (mon >= f->mon_count) return 0;
    const farm_mon *m = &f->mons[mon];
    if (m->place < 0 || fd->places[m->place].kind == PLACE_SERVICE || farm_mon_is_egg(m) || farm_mon_is_away(m) ||
        farm_mon_is_guard(m))
        return 0;
    unsigned pts = 1;
    if (fd_is_legend(fd, m->species)) {
        pts = 15;
    } else if (fd->rom && m->species < fd->rom->species_count) {
        int tier = roster_tier_of(fd->rom->bst[m->species]);
        if (tier >= 0) pts = TIER_PTS[tier];
    }
    return town_mon_shiny(m) ? pts * 3 : pts;
}

unsigned town_attraction(const farm *f, const farmdata *fd) {
    unsigned pts = 0;
    for (unsigned i = 0; i < f->mon_count; i++) pts += town_mon_points(f, fd, i);
    town_fx fx;
    town_effects(f, fd, &fx);
    return pts + fx.attract + decor_attraction(f, fd);
}

unsigned town_attraction_cap(unsigned level) { return level ? 30 * (level > 5 ? 5 : level) : 0; }
unsigned town_ticket_price(unsigned level) { return level ? 6 + 2 * (level > 5 ? 5 : level) : 0; }

unsigned town_ticket_level(const farm *f, const farmdata *fd) {
    int p = fd_place_find(fd, "biglietteria");
    if (p < 0 || !f->places[p].owned) return 0;
    return f->places[p].level;
}

void town_minute(farm *f, const farmdata *fd, int64_t t, sim_report *rep) {
    if (t % 60) return;
    town_check_level(f, fd, t);
    unsigned lvl = town_ticket_level(f, fd);
    if (!lvl) return;
    sim_date d;
    sim_date_from_minutes(t, &d);
    int32_t day = day_of(t);
    if (d.hour >= TOWN_OPEN_HOUR && d.hour < TOWN_CLOSE_HOUR) {
        if (f->town.visit_day != day) f->town.visit_day = day, f->town.visit_points = 0;
        unsigned a = town_attraction(f, fd), cap = town_attraction_cap(lvl);
        if (festival_on(&d) != FEST_NONE) // durante le feste: +2 per Pokemon al lavoro
            for (unsigned i = 0; i < f->mon_count; i++) a += town_mon_points(f, fd, i) ? FEST_ATTRACTION : 0;
        f->town.visit_points += a < cap ? a : cap;
    } else if (d.hour == TOWN_CLOSE_HOUR && f->town.visit_day == day && f->town.ticket_day != day) {
        unsigned percent = town_level(f, fd) >= 4 ? TOWN_STATION_PERCENT : 100;
        uint64_t money = (uint64_t)f->town.visit_points * town_ticket_price(lvl) * percent /
                         (100u * (TOWN_CLOSE_HOUR - TOWN_OPEN_HOUR));
        f->money += (int64_t)money;
        stats_income(f, INCOME_TICKETS, money, t);
        f->town.ticket_day = day;
        f->town.ticket_last = (uint32_t)money;
        f->town.ticket_total += money;
        if (rep) rep->tickets += (uint32_t)money;
    }
}
