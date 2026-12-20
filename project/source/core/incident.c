#include "incident.h"

#include <string.h>

#include "away.h"
#include "decor.h"
#include "events.h"
#include "legacy.h"
#include "mail.h"
#include "roster.h"
#include "stats.h"

#define SALT_PLAN 0x494E4331u    // "INC1": se, quando e di che tipo
#define SALT_WHAT 0x494E4332u    // "INC2": i dettagli
#define SALT_JIRACHI 0x4A495241u // "JIRA": sorpresa garantita dell'aura

static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static uint32_t next(uint32_t *s) {
    *s = mix(*s + 0x9E3779B9u);
    return *s;
}

static void log_incident(farm *f, sim_report *rep, const sim_incident *x) {
    farm_event e = {.t = x->t, .kind = EV_INCIDENT, .param = x->kind, .place = x->place, .res = x->res,
                    .qty = x->qty, .species = x->species, .money = x->money};
    events_add(f, &e); // registro degli eventi
    if (!rep) return;
    rep->incident_total++;
    if (rep->incident_count < SIM_INCIDENT_LOG) rep->incidents[rep->incident_count++] = *x;
}

// --- Bestiario --------------------------------------------------------------------------

int bestiary_find(const farm *f, unsigned species) {
    for (unsigned k = 0; k < f->beast_count; k++)
        if (f->beasts[k].species == species) return (int)k;
    return -1;
}

static void bump(uint16_t *v) {
    if (*v < 0xFFFF) (*v)++;
}

void bestiary_note(farm *f, const farmdata *fd, unsigned species, beast_event ev, int64_t t, sim_report *rep) {
    static const struct {
        unsigned count, qty;
    } MILESTONES[] = {{10, 2}, {25, 5}, {50, 10}};
    if (!species) return;
    int k = bestiary_find(f, species);
    if (k < 0) {
        if (f->beast_count >= FARM_BESTIARY_MAX) return;
        k = (int)f->beast_count++;
        memset(&f->beasts[k], 0, sizeof(f->beasts[k]));
        f->beasts[k].species = (uint16_t)species;
        f->money += BESTIARY_NEW_MONEY;
        stats_income(f, INCOME_OTHER, BESTIARY_NEW_MONEY, t);
        if (rep) {
            rep->beasts_new++;
            rep->beast_money += BESTIARY_NEW_MONEY;
        }
        int candy = fd_res_find(fd, "caramella");
        for (unsigned m = 0; m < sizeof(MILESTONES) / sizeof(MILESTONES[0]); m++) {
            if (f->beast_count != MILESTONES[m].count) continue;
            farm_mail x = {.kind = MAIL_BESTIARY, .client = -1, .param = (uint8_t)MILESTONES[m].count, .time = t,
                           .res = (int16_t)candy, .stars = 1, .qty = (uint16_t)(candy >= 0 ? MILESTONES[m].qty : 0)};
            mail_post(f, &x);
        }
    }
    farm_beast *b = &f->beasts[k];
    if (ev == BEAST_SEEN) bump(&b->seen);
    else if (ev == BEAST_CHASED) bump(&b->chased), f->stats.chased++;
    else bump(&b->kept);
}

// --- Guasti ---------------------------------------------------------------------------

unsigned incident_repair_cost(const farm *f, int place) {
    if (place < 0 || (unsigned)place >= f->place_count) return 0;
    return f->places[place].level <= 2 ? 1 : 2;
}

repair_result incident_repair(farm *f, const farmdata *fd, int place) {
    if (place < 0 || (unsigned)place >= f->place_count) return REPAIR_ARGS;
    farm_place *p = &f->places[place];
    if (!p->broken) return REPAIR_NOT_BROKEN;
    int tools = fd_res_find(fd, "attrezzi");
    if (tools < 0 || !farm_stock_take(&f->stock, tools, incident_repair_cost(f, place))) return REPAIR_NO_STOCK;
    p->broken = false;
    return REPAIR_OK;
}

// --- Pianificazione ---------------------------------------------------------------------

// f = NULL: senza le sfide della partita.
static bool plan_of(const farm *f, const farmdata *fd, const sim_date *d, unsigned half, incident_type *type,
                    unsigned *offset) {
    const fd_cfg *c = &fd->cfg;
    unsigned wsum = c->inc_weight[0] + c->inc_weight[1] + c->inc_weight[2];
    uint32_t h = sim_day_seed(d->year, d->month, d->day, SALT_PLAN ^ half);
    if (!wsum || h % 100 >= legacy_inc_chance(f, fd)) return false; // x2 con "Anno difficile"
    *offset = (h >> 8) % INCIDENT_WINDOW;
    unsigned roll = (h >> 20) % wsum, k = 0;
    while (roll >= c->inc_weight[k]) roll -= c->inc_weight[k++];
    *type = (incident_type)k;
    return true;
}

bool incident_planned(const farm *f, const farmdata *fd, int64_t t, incident_type *type, int64_t *at) {
    sim_date d;
    sim_date_from_minutes(t, &d);
    unsigned half = d.hour >= 12, offset;
    incident_type ty;
    if (!plan_of(f, fd, &d, half, &ty, &offset)) return false;
    if (type) *type = ty;
    if (at) *at = sim_minutes_from_date(d.year, d.month, d.day, 0, 0) + half * INCIDENT_WINDOW + offset;
    return true;
}

// --- Selvatici --------------------------------------------------------------------------

static bool wild_target(const farm *f, const farmdata *fd, int p, int64_t t) {
    const farm_place *fp = &f->places[p];
    const fd_place *pd = &fd->places[p];
    if (!fp->owned || pd->kind != PLACE_FIELD || pd->greenhouse || t < fp->repel_until) return false;
    if (!farm_stock_total(&fp->deposit)) return false;
    for (unsigned k = 0; k < fd->wild_count; k++)
        if (fd->wilds[k].place == p) return true;
    return false;
}

// Toglie qty unita' dal deposito, partendo dalle stelle piu' basse.
static void eat(farm_stock *dep, uint32_t qty) {
    for (unsigned stars = 1; stars <= 3 && qty; stars++)
        for (unsigned i = 0; i < dep->n && qty;) {
            farm_stack *st = &dep->v[i];
            if (st->stars != stars || !st->qty) {
                i++;
                continue;
            }
            uint32_t take = st->qty < qty ? st->qty : qty;
            farm_stock_take_stars(dep, st->res, stars, take); // puo' compattare: si riparte da i
            qty -= take;
        }
}

static void wild_incident(farm *f, const farmdata *fd, uint32_t *s, int64_t t, sim_report *rep) {
    unsigned n = 0;
    for (unsigned p = 0; p < f->place_count; p++) n += wild_target(f, fd, (int)p, t);
    if (!n) return;
    unsigned pick = next(s) % n;
    int place = -1;
    for (unsigned p = 0; p < f->place_count && place < 0; p++)
        if (wild_target(f, fd, (int)p, t) && pick-- == 0) place = (int)p;
    unsigned wsum = 0;
    for (unsigned k = 0; k < fd->wild_count; k++)
        if (fd->wilds[k].place == place) wsum += fd->wilds[k].weight;
    unsigned roll = next(s) % wsum;
    const fd_wild *w = NULL;
    for (unsigned k = 0; k < fd->wild_count && !w; k++) {
        if (fd->wilds[k].place != place) continue;
        if (roll < fd->wilds[k].weight) w = &fd->wilds[k];
        else roll -= fd->wilds[k].weight;
    }
    unsigned level = w->level_min + next(s) % (unsigned)(w->level_max - w->level_min + 1);
    bestiary_note(f, fd, w->species, BEAST_SEEN, t, rep);
    sim_incident x = {.place = (int16_t)place, .species = w->species, .level = (uint8_t)level, .res = -1, .t = t};

    if (decor_has_fx(f, fd, place, DECOR_FX_SCARECROW) && next(s) % 100 < INCIDENT_SCARECROW) {
        x.kind = INC_WILD_SCARED;
        log_incident(f, rep, &x);
        return;
    }
    int g = farm_guard_of(f, place);
    x.kind = INC_WILD_ATE;
    if (g >= 0) {
        const farm_mon *m = &f->mons[g];
        int eff = (int)m->level + ((farm_traits(m->pid) & TRAIT_BRAVE) ? INCIDENT_BRAVE_LEVELS : 0);
        int win = INCIDENT_GUARD_BASE + INCIDENT_GUARD_STEP * (eff - (int)level);
        win = win < INCIDENT_GUARD_MIN ? INCIDENT_GUARD_MIN : win > INCIDENT_GUARD_MAX ? INCIDENT_GUARD_MAX : win;
        x.mon = m->id;
        if ((int)(next(s) % 100) < win) {
            x.kind = INC_WILD_CHASED;
            bestiary_note(f, fd, w->species, BEAST_CHASED, t, rep);
            away_add_gift(f, GIFT_WILD, w->species, level, next(s), t, rep); // si puo' tenere
            log_incident(f, rep, &x);
            return;
        }
        x.kind = INC_WILD_LOST;
    }
    farm_stock *dep = &f->places[place].deposit;
    uint32_t total = farm_stock_total(dep);
    uint32_t qty = total * (INCIDENT_EAT_MIN + next(s) % (INCIDENT_EAT_MAX - INCIDENT_EAT_MIN + 1)) / 100;
    if (!qty) qty = 1;
    // La risorsa piu' presente nel deposito, per il riepilogo.
    uint32_t best = 0;
    for (unsigned i = 0; i < dep->n; i++)
        if (dep->v[i].qty > best) best = dep->v[i].qty, x.res = dep->v[i].res;
    eat(dep, qty);
    x.qty = (uint16_t)(qty > 0xFFFF ? 0xFFFF : qty);
    if (rep) rep->eaten += qty;
    log_incident(f, rep, &x);
}

// --- Guasti -----------------------------------------------------------------------------

static bool break_target(const farm *f, const farmdata *fd, int p, int64_t t) {
    const farm_place *fp = &f->places[p];
    return fp->owned && fd->places[p].kind == PLACE_LAB && fp->choice >= 0 && !fp->broken &&
           fp->level < FD_MAX_LEVEL && t >= fp->kit_until;
}

static void breakdown_incident(farm *f, const farmdata *fd, uint32_t *s, int64_t t, sim_report *rep) {
    unsigned n = 0;
    for (unsigned p = 0; p < f->place_count; p++) n += break_target(f, fd, (int)p, t);
    if (!n) return;
    unsigned pick = next(s) % n;
    int place = -1;
    for (unsigned p = 0; p < f->place_count && place < 0; p++)
        if (break_target(f, fd, (int)p, t) && pick-- == 0) place = (int)p;
    // Probabilita' (5 - livello) / 4: certo al livello 1, mai al 5.
    unsigned lvl = f->places[place].level;
    if (next(s) % 4 >= FD_MAX_LEVEL - lvl) return;
    if (farm_perk(f, PERK_BREAKDOWN) && next(s) % 100u < LEGACY_BREAK_SKIP) return; // miglioria "Manutenzione"
    f->places[place].broken = true;
    sim_incident x = {.kind = INC_BREAKDOWN, .place = (int16_t)place, .res = -1, .t = t};
    log_incident(f, rep, &x);
}

// --- Sorprese ---------------------------------------------------------------------------

static bool rare_target(const farm *f, const farmdata *fd, int p) {
    const fd_place *pd = &fd->places[p];
    return f->places[p].owned && pd->kind == PLACE_FIELD && !pd->greenhouse && pd->rare_n;
}

static int max_tier(const farm *f) {
    int best = -1;
    for (int k = 0; k < TIER_COUNT; k++)
        if (roster_tier_reputation((roster_tier)k) <= f->reputation) best = k;
    return best;
}

static void surprise(farm *f, const farmdata *fd, const gamedata *gd, uint32_t *s, int64_t t, sim_report *rep) {
    unsigned roll = next(s) % 100;
    sim_incident x = {.place = -1, .res = -1, .t = t};
    if (roll < 45) {
        unsigned n = 0;
        for (unsigned p = 0; p < f->place_count; p++) n += rare_target(f, fd, (int)p);
        if (n) {
            unsigned pick = next(s) % n;
            int place = -1;
            for (unsigned p = 0; p < f->place_count && place < 0; p++)
                if (rare_target(f, fd, (int)p) && pick-- == 0) place = (int)p;
            const fd_place *pd = &fd->places[place];
            unsigned wsum = 0;
            for (unsigned k = 0; k < pd->rare_n; k++) wsum += pd->rare_w[k];
            unsigned r = next(s) % (wsum ? wsum : 1), k = 0;
            while (k + 1 < pd->rare_n && r >= pd->rare_w[k]) r -= pd->rare_w[k++];
            farm_stock_add(&f->places[place].deposit, pd->rare[k], 1, 1);
            x.kind = INC_RARE;
            x.place = (int16_t)place;
            x.res = pd->rare[k];
            x.qty = 1;
            log_incident(f, rep, &x);
            return;
        }
    } else if (roll >= 90 && fd->rom && gd) {
        int tier = max_tier(f);
        unsigned sp = tier >= 0 ? away_base_species_tier(fd, gd, tier, next(s)) : 0;
        if (sp) {
            farm_mail m = {.kind = MAIL_MYSTERY_EGG, .client = -1, .time = t, .res = -1, .species = (uint16_t)sp,
                           .stars = MAIL_FLAG_EGG, .pid = next(s)};
            mail_post(f, &m);
            x.kind = INC_EGG;
            x.species = (uint16_t)sp;
            log_incident(f, rep, &x);
            return;
        }
    }
    // Visitatore (anche quando la rara o l'uovo non sono possibili).
    uint32_t money = INCIDENT_VISITOR_MIN + next(s) % (INCIDENT_VISITOR_MAX - INCIDENT_VISITOR_MIN + 1);
    f->money += money;
    stats_income(f, INCOME_OTHER, money, t);
    if (rep) rep->surprise_money += money;
    x.kind = INC_VISITOR;
    x.money = money;
    log_incident(f, rep, &x);
}

// --- Minuto -----------------------------------------------------------------------------

void incident_minute(farm *f, const farmdata *fd, const gamedata *gd, const farm_aura_state *au, int64_t t,
                     sim_report *rep) {
    sim_date d;
    sim_date_from_minutes(t, &d);
    unsigned minute_of_day = (unsigned)(d.hour * 60 + d.minute), half = d.hour >= 12, offset;
    incident_type type;
    if (plan_of(f, fd, &d, half, &type, &offset) && minute_of_day % INCIDENT_WINDOW == offset) {
        uint32_t s = sim_day_seed(d.year, d.month, d.day, SALT_WHAT ^ half);
        // Miglioria "Recinti robusti": il 20% dei selvatici non arriva (numero a parte, per
        // non cambiare quale campo tocca a quelli che arrivano).
        bool fenced = farm_perk(f, PERK_WILD) && (s >> 7) % 100u < LEGACY_WILD_SKIP;
        if (type == INCIDENT_WILD) {
            if (!fenced) wild_incident(f, fd, &s, t, rep);
        } else if (type == INCIDENT_BREAKDOWN) breakdown_incident(f, fd, &s, t, rep);
        else surprise(f, fd, gd, &s, t, rep);
    }
    // Aura di Jirachi: una sorpresa al giorno, fra le 8 e le 20.
    if (au && farm_aura_on(au, AURA_SURPRISE)) {
        uint32_t h = sim_day_seed(d.year, d.month, d.day, SALT_JIRACHI);
        if (minute_of_day == 8 * 60 + h % (12 * 60)) {
            uint32_t s = h ^ 0x5A5A5A5Au;
            surprise(f, fd, gd, &s, t, rep);
        }
    }
}
