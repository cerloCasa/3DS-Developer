#include "roster.h"

#include <stdlib.h>
#include <string.h>

#include "orders.h"
#include "aura.h"
#include "farmrom.h"
#include "legacy.h"
#include "sim.h"
#include "guide.h"
#include "stats.h"

// --- Fasce ------------------------------------------------------------------------------

static const struct {
    unsigned bst_min, bst_max;   // estremi usati per scalare il prezzo
    unsigned reputation;
    unsigned weight;             // probabilita' per offerta, in millesimi
    uint32_t price_min, price_max;
    const char *name;
} TIERS[TIER_COUNT] = {
    {180, 399, 0, 700, 300, 1500, "Comuni"},
    {400, 499, 1, 220, 2000, 8000, "Non comuni"},
    {500, 579, 3, 70, 15000, 40000, "Rari"},
    {580, 720, 5, 10, 80000, 150000, "Rarissimi"},
};

int roster_tier_of(unsigned bst) {
    if (!bst) return -1;
    if (bst < 400) return TIER_COMMON;
    if (bst < 500) return TIER_UNCOMMON;
    if (bst < 580) return TIER_RARE;
    return TIER_VERY_RARE;
}

unsigned roster_tier_reputation(roster_tier t) { return t < TIER_COUNT ? TIERS[t].reputation : 99; }

const char *roster_tier_name(roster_tier t) { return t < TIER_COUNT ? TIERS[t].name : "?"; }

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

uint32_t roster_price(unsigned bst, unsigned level, bool shiny) {
    int t = roster_tier_of(bst);
    if (t < 0) return 0;
    float fb = clamp01((float)((int)bst - (int)TIERS[t].bst_min) / (float)(TIERS[t].bst_max - TIERS[t].bst_min));
    float fl = clamp01((float)((int)level - ROSTER_LEVEL_MIN) / (float)(ROSTER_LEVEL_MAX - ROSTER_LEVEL_MIN));
    float frac = 0.7f * fb + 0.3f * fl;
    uint32_t price = TIERS[t].price_min + (uint32_t)((TIERS[t].price_max - TIERS[t].price_min) * frac + 0.5f);
    price = (price + 50) / 100 * 100; // cifre tonde
    return shiny ? price * ROSTER_SHINY_PRICE : price;
}

// --- Specie disponibili -------------------------------------------------------------------

unsigned roster_bst(const roster_pool *pool, unsigned species) {
    return species < pool->bst_count ? pool->bst[species] : 0;
}

bool roster_pool_build(roster_pool *pool, const gamedata *gd, const farmdata *fd, const uint16_t *bst,
                       unsigned bst_count) {
    memset(pool, 0, sizeof(*pool));
    pool->bst = bst;
    pool->bst_count = bst_count;
    // Forma base di ogni numero nazionale: la prima specie (ID piu' basso) con quel numero.
    unsigned max_dex = 0;
    for (unsigned id = 1; id < gd->species_count; id++)
        if (gd->species[id].dex > max_dex) max_dex = gd->species[id].dex;
    uint16_t *first = calloc(max_dex + 1, sizeof(uint16_t));
    if (!first) return false;
    for (unsigned id = 1; id < gd->species_count; id++) {
        unsigned dex = gd->species[id].dex;
        if (dex && !first[dex]) first[dex] = (uint16_t)id;
    }
    for (int t = 0; t < TIER_COUNT; t++) {
        pool->ids[t] = calloc(max_dex + 1, sizeof(uint16_t));
        if (!pool->ids[t]) {
            free(first);
            roster_pool_free(pool);
            return false;
        }
    }
    for (unsigned dex = 1; dex <= max_dex; dex++) {
        unsigned id = first[dex];
        if (!id || fd_is_legend(fd, id) || (gd->egg_exclude && gd->egg_exclude[id])) continue;
        int t = roster_tier_of(roster_bst(pool, id));
        if (t >= 0) pool->ids[t][pool->n[t]++] = (uint16_t)id;
    }
    free(first);
    return true;
}

void roster_pool_free(roster_pool *pool) {
    for (int t = 0; t < TIER_COUNT; t++) free(pool->ids[t]);
    memset(pool, 0, sizeof(*pool));
}

// --- Offerte ------------------------------------------------------------------------------

#define SALT_AGENCY 0x4147454Eu

typedef struct {
    uint32_t s;
} rng;

static uint32_t rng_next(rng *r) {
    // xorshift32: piccolo e deterministico su ogni piattaforma.
    uint32_t x = r->s ? r->s : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->s = x;
    return x;
}

void roster_offers_for_day(const roster_pool *pool, int year, int month, int day, unsigned reputation,
                           unsigned count, farm_offer out[]) {
    if (count > FARM_OFFERS_MAX) count = FARM_OFFERS_MAX;
    unsigned total = 0;
    for (int t = 0; t < TIER_COUNT; t++)
        if (reputation >= TIERS[t].reputation && pool->n[t]) total += TIERS[t].weight;
    for (unsigned k = 0; k < count; k++) {
        farm_offer *o = &out[k];
        memset(o, 0, sizeof(*o));
        rng r = {sim_day_seed(year, month, day, SALT_AGENCY + k * 0x9E37u)};
        if (!total) continue; // nessuna specie: offerta vuota
        // Fascia: le probabilita' delle fasce sbloccate, in proporzione.
        unsigned roll = rng_next(&r) % total;
        int tier = TIER_COMMON;
        for (int t = 0; t < TIER_COUNT; t++) {
            if (reputation < TIERS[t].reputation || !pool->n[t]) continue;
            if (roll < TIERS[t].weight) {
                tier = t;
                break;
            }
            roll -= TIERS[t].weight;
        }
        o->species = pool->ids[tier][rng_next(&r) % pool->n[tier]];
        o->level = (uint8_t)(ROSTER_LEVEL_MIN + rng_next(&r) % (ROSTER_LEVEL_MAX - ROSTER_LEVEL_MIN + 1));
        o->pid = rng_next(&r);
        uint32_t iv = rng_next(&r);
        for (int s = 0; s < 6; s++) o->ivs[s] = (uint8_t)((iv >> (s * 5)) & 31);
        o->shiny = rng_next(&r) % 1000 < ROSTER_SHINY_PERMILLE;
        o->price = roster_price(roster_bst(pool, o->species), o->level, o->shiny);
    }
}

void roster_refresh(farm *f, const farmdata *fd, const roster_pool *pool) {
    int64_t today = f->last_seen >= 0 ? f->last_seen / SIM_MINUTES_PER_DAY
                                      : -((-f->last_seen + SIM_MINUTES_PER_DAY - 1) / SIM_MINUTES_PER_DAY);
    if (f->agency_day == today && f->offer_count) return;
    sim_date d;
    sim_date_from_minutes(f->last_seen, &d);
    farm_aura_state au;
    farm_auras(f, fd, &au);
    f->agency_day = today;
    if (farm_challenge(f, CHAL_NO_AGENCY)) {
        f->offer_count = 0; // sfida "Senza Agenzia"
        return;
    }
    f->offer_count = ROSTER_OFFERS + (farm_aura_on(&au, AURA_AGENCY) ? 1 : 0) + (farm_perk(f, PERK_AGENCY) ? 1 : 0);
    roster_offers_for_day(pool, d.year, d.month, d.day, f->reputation, f->offer_count, f->offers);
    // Amuleto cromatico: probabilita' x3 (un secondo numero per le offerte non cromatiche).
    unsigned extra = (legacy_shiny_mult(f) - 1u) * ROSTER_SHINY_PERMILLE;
    for (unsigned k = 0; extra && k < f->offer_count; k++) {
        farm_offer *o = &f->offers[k];
        if (!o->species || o->shiny) continue;
        if (sim_day_seed(d.year, d.month, d.day, SALT_AGENCY ^ 0x43484D00u ^ k) % 1000u < extra) {
            o->shiny = true;
            o->price = roster_price(roster_bst(pool, o->species), o->level, true);
        }
    }
}

roster_hire_result roster_hire(farm *f, const farmdata *fd, const gamedata *gd, unsigned offer, int *mon) {
    if (farm_challenge(f, CHAL_NO_AGENCY) || farm_challenge(f, CHAL_BANK_ONLY)) return HIRE_CLOSED;
    if (offer >= f->offer_count || !f->offers[offer].species) return HIRE_BAD_OFFER;
    farm_offer *o = &f->offers[offer];
    if (o->taken) return HIRE_TAKEN;
    if (f->money < (int64_t)o->price) return HIRE_NO_MONEY;
    if (farm_beds_used(f) >= farm_beds(f, fd)) return HIRE_NO_BED;
    int m = farm_add_internal(f, gd, o->species, o->level, o->pid, o->ivs);
    if (m < 0) return HIRE_BAD_OFFER;
    if (o->shiny) f->mons[m].flags |= FARM_MON_SHINY;
    f->money -= o->price;
    o->taken = true;
    guide_event(f, GUIDE_EV_HIRE);
    if (mon) *mon = m;
    return HIRE_OK;
}

// --- Congedo ------------------------------------------------------------------------------

#define SALT_DISMISS 0x44495353u

roster_dismiss_result roster_dismiss(farm *f, const farmdata *fd, const roster_pool *pool, unsigned mon,
                                     roster_dismiss_gain *gain) {
    roster_dismiss_gain g = {0, -1, 0};
    if (mon >= f->mon_count) return DISMISS_BAD;
    const farm_mon *m = &f->mons[mon];
    if (m->origin != MON_INTERNAL) return DISMISS_NOT_INTERNAL;
    if (m->flags & FARM_MON_FAVORITE) return DISMISS_FAVORITE;
    if (farm_mon_is_away(m)) return DISMISS_AWAY;

    g.money = roster_price(roster_bst(pool, m->species), m->level, m->flags & FARM_MON_SHINY) *
              ROSTER_DISMISS_PERCENT / 100;
    // Luogo con piu' punti di mestiere.
    int best = -1;
    uint32_t best_pts = 0;
    for (unsigned i = 0; i < f->job_count; i++) {
        const farm_job *j = &f->jobs[i];
        if (j->pid == m->pid && j->otid == m->otid && j->points > best_pts) best = j->place, best_pts = j->points;
    }
    if (best >= 0) {
        // Una risorsa a caso fra quelle che il luogo sa fare al suo livello.
        int cand[64];
        unsigned n = 0;
        unsigned lvl = f->places[best].level;
        if (fd->places[best].kind == PLACE_FIELD) {
            for (unsigned r = 0; r < fd->res_count && n < 64; r++)
                if (fd->res[r].place == best && fd->res[r].level <= lvl) cand[n++] = (int)r;
        } else {
            for (unsigned r = 0; r < fd->recipe_count && n < 64; r++)
                if (fd->recipes[r].place == best && fd->recipes[r].level <= lvl) cand[n++] = fd->recipes[r].product;
        }
        if (n) {
            sim_date d;
            sim_date_from_minutes(f->last_seen, &d);
            g.res = cand[sim_day_seed(d.year, d.month, d.day, SALT_DISMISS ^ m->pid) % n];
            g.qty = ROSTER_DISMISS_QTY;
        }
    }
    f->money += g.money;
    stats_income(f, INCOME_OTHER, g.money, f->last_seen);
    if (g.res >= 0) farm_stock_add(&f->stock, g.res, 1, g.qty);
    farm_remove_mon(f, mon);
    if (gain) *gain = g;
    return DISMISS_OK;
}

// --- Prestiti -----------------------------------------------------------------------------

#define SALT_LOAN 0x4C4F414Eu

void roster_loan_refresh(farm *f, const farmdata *fd, const roster_pool *pool) {
    int64_t today = f->last_seen >= 0 ? f->last_seen / SIM_MINUTES_PER_DAY
                                      : -((-f->last_seen + SIM_MINUTES_PER_DAY - 1) / SIM_MINUTES_PER_DAY);
    if (f->loan.day == today) return;
    farm_loan *l = &f->loan;
    memset(l, 0, sizeof(*l));
    l->client = -1;
    l->day = today;
    l->place = -1;
    l->res = -1;
    sim_date d;
    sim_date_from_minutes(f->last_seen, &d);
    rng r = {sim_day_seed(d.year, d.month, d.day, SALT_LOAN)};
    if (rng_next(&r) % 100 >= ROSTER_LOAN_PERCENT) return; // oggi niente
    // Luogo del mestiere: uno di quelli di lavoro che la fattoria possiede.
    int owned[FD_MAX_PLACES];
    unsigned no = 0;
    for (unsigned p = 0; p < fd->place_count && p < FD_MAX_PLACES; p++)
        if (f->places[p].owned && fd->places[p].kind != PLACE_SERVICE) owned[no++] = (int)p;
    // Specie forti: non comuni o rare.
    unsigned tiers[2], nt = 0;
    if (pool->n[TIER_UNCOMMON]) tiers[nt++] = TIER_UNCOMMON;
    if (pool->n[TIER_RARE]) tiers[nt++] = TIER_RARE;
    if (!no || !nt) return;
    unsigned tier = tiers[rng_next(&r) % nt];
    l->species = pool->ids[tier][rng_next(&r) % pool->n[tier]];
    l->level = (uint8_t)(40 + rng_next(&r) % 31);
    l->pid = rng_next(&r);
    uint32_t iv = rng_next(&r);
    for (int s = 0; s < 6; s++) l->ivs[s] = (uint8_t)(16 + ((iv >> (s * 4)) & 15)); // IV buoni: 16-31
    l->place = (int16_t)owned[rng_next(&r) % no];
    l->job_level = (uint8_t)(5 + rng_next(&r) % 5);
    l->hours = (uint8_t)(24 * (1 + rng_next(&r) % 3));
    uint32_t money = (uint32_t)l->level * 30u * l->hours / 24u;
    money = (money + 50) / 100 * 100;
    // Meta' delle volte si paga in prodotti, per un valore simile.
    int cand[128];
    unsigned nc = 0;
    for (unsigned i = 0; i < fd->res_count && nc < 128; i++)
        if (fd->res[i].cat == RES_PRODUCT && fd->res[i].price) cand[nc++] = (int)i;
    if (nc && rng_next(&r) % 2) {
        l->res = (int16_t)cand[rng_next(&r) % nc];
        uint32_t price = fd->res[l->res].price;
        l->qty = (uint16_t)((money + price - 1) / price);
    } else {
        l->money = money;
    }
    // Il cliente che lo propone (estratto per ultimo: il resto dell'offerta non cambia).
    l->client = -1;
    int cl[FD_CLIENTS_MAX];
    unsigned ncl = 0;
    for (unsigned c = 0; c < fd->client_count; c++)
        if (orders_client_open(f, fd, (int)c)) cl[ncl++] = (int)c;
    if (ncl) l->client = (int8_t)cl[rng_next(&r) % ncl];
}

unsigned roster_loans_active(const farm *f) {
    unsigned n = 0;
    for (unsigned i = 0; i < f->mon_count; i++) n += f->mons[i].origin == MON_LOAN;
    return n;
}

roster_loan_result roster_loan_accept(farm *f, const farmdata *fd, const gamedata *gd, int *mon) {
    farm_loan *l = &f->loan;
    int64_t today = f->last_seen >= 0 ? f->last_seen / SIM_MINUTES_PER_DAY : -1;
    if (l->day != today || !l->species) return LOAN_NONE;
    if (l->taken) return LOAN_TAKEN;
    if (roster_loans_active(f) >= FARM_LOANS_MAX) return LOAN_MAX;
    uint32_t money = l->money, qty = l->qty;
    if (l->client >= 0 && orders_hearts(f, l->client) >= 2) { // sconto del secondo cuore
        money = (uint32_t)((float)money * (1.0f - ORDERS_LOAN_DISCOUNT) + 0.5f);
        qty = (uint32_t)((float)qty * (1.0f - ORDERS_LOAN_DISCOUNT) + 0.999f);
    }
    if (l->res >= 0) {
        if (!farm_stock_take(&f->stock, l->res, qty)) return LOAN_NO_STOCK;
    } else {
        if (f->money < (int64_t)money) return LOAN_NO_MONEY;
        f->money -= money;
    }
    int m = farm_add_internal(f, gd, l->species, l->level, l->pid, l->ivs);
    if (m < 0) return LOAN_NONE;
    farm_mon *x = &f->mons[m];
    x->origin = MON_LOAN;
    x->otid = ROSTER_LOAN_OTID ^ l->pid;
    x->loan_until = f->last_seen + (int64_t)l->hours * 60;
    if (fd->rom) farmrom_initial_moves((const farmrom *)fd->rom, l->species, l->level, x->moves);
    farm_job_add(f, x->pid, x->otid, l->place, farm_job_points_for(l->job_level));
    l->taken = true;
    if (mon) *mon = m;
    return LOAN_OK;
}
