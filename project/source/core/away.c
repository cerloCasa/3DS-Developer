#include "away.h"

#include "incident.h"
#include "lab.h"
#include "roster.h"
#include "town.h"

#include <stdio.h>
#include <string.h>

#include "mail.h"
#include "farmrom.h"
#include "pk.h"

// --- Utilita' -------------------------------------------------------------------------

static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static uint32_t next(uint32_t *s) {
    *s = mix(*s + 0x9E3779B9u);
    return *s;
}

static int64_t today_of(int64_t minute) {
    return minute >= 0 ? minute / SIM_MINUTES_PER_DAY : -((-minute + SIM_MINUTES_PER_DAY - 1) / SIM_MINUTES_PER_DAY);
}

uint32_t away_species_types(const gamedata *gd, unsigned species) {
    const gd_species *s = gd ? gd_species_get(gd, species) : NULL;
    if (!s) return 0;
    return (1u << (s->types[0] & 31)) | (1u << (s->types[1] & 31));
}

const char *away_result_str(away_result r) {
    switch (r) {
    case AWAY_OK: return "partiti";
    case AWAY_BAD: return "richiesta non valida";
    case AWAY_LOCKED: return "reputazione troppo bassa";
    case AWAY_HOURS: return "durata non prevista";
    case AWAY_TEAM: return "squadra di 1-3 Pokemon";
    case AWAY_UNAVAILABLE: return "Pokemon non disponibile";
    case AWAY_TYPES: return "manca un Pokemon dei tipi richiesti";
    case AWAY_BUSY: return "troppi viaggi in corso";
    case AWAY_NO_OFFER: return "nessuna missione oggi";
    case AWAY_TAKEN: return "missione gia' accettata";
    case AWAY_REQUIREMENT: return "la squadra non va bene per la missione";
    }
    return "?";
}

// Pokemon che possono partire: interni o della banca, non uova, non gia' in viaggio, diversi.
static bool team_ok(const farm *f, const unsigned mons[], unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        if (mons[i] >= f->mon_count) return false;
        const farm_mon *m = &f->mons[mons[i]];
        if (farm_mon_is_egg(m) || farm_mon_is_away(m) || m->origin == MON_LOAN) return false;
        for (unsigned j = 0; j < i; j++)
            if (mons[j] == mons[i]) return false;
    }
    return true;
}

static int free_trip(const farm *f, farm_trip_kind kind) {
    unsigned same = 0;
    int slot = -1;
    for (unsigned k = 0; k < FARM_TRIPS; k++) {
        if (f->trips[k].kind == kind) same++;
        else if (f->trips[k].kind == TRIP_NONE && slot < 0) slot = (int)k;
    }
    unsigned max = kind == TRIP_EXPLORE ? AWAY_EXPLORE_MAX : 1;
    return same >= max ? -1 : slot;
}

static void depart(farm *f, int k, const unsigned mons[], unsigned n) {
    farm_trip *t = &f->trips[k];
    t->n = (uint8_t)n;
    for (unsigned i = 0; i < n; i++) {
        farm_mon *m = &f->mons[mons[i]];
        farm_unassign(f, mons[i]);
        m->trip = (int8_t)k;
        t->mon[i] = m->id;
    }
}

// --- Esplorazioni ---------------------------------------------------------------------

away_result away_explore(farm *f, const farmdata *fd, const gamedata *gd, int region, unsigned hours,
                         const unsigned mons[], unsigned n) {
    if (region < 0 || (unsigned)region >= fd->region_count) return AWAY_BAD;
    const fd_region *r = &fd->regions[region];
    if (f->reputation < r->reputation) return AWAY_LOCKED;
    if (hours != 4 && hours != 8 && hours != 24) return AWAY_HOURS;
    if (n < 1 || n > FARM_TRIP_TEAM) return AWAY_TEAM;
    if (!team_ok(f, mons, n)) return AWAY_UNAVAILABLE;
    bool typed = false;
    for (unsigned i = 0; i < n; i++) typed |= (away_species_types(gd, f->mons[mons[i]].species) & r->types) != 0;
    if (!typed) return AWAY_TYPES;
    int k = free_trip(f, TRIP_EXPLORE);
    if (k < 0) return AWAY_BUSY;
    farm_trip *t = &f->trips[k];
    memset(t, 0, sizeof(*t));
    t->kind = TRIP_EXPLORE;
    t->region = (int16_t)region;
    t->start = f->last_seen;
    // Ponte sul fiume: il viaggio dura meno, il bottino resta quello delle ore scelte (in qty).
    town_fx fx;
    town_effects(f, fd, &fx);
    t->end = f->last_seen + (int64_t)((float)hours * 60.0f * fx.explore + 0.5f);
    t->qty = (uint16_t)hours;
    t->res = -1;
    t->job_place = -1;
    depart(f, k, mons, n);
    return AWAY_OK;
}

// --- Soccorso -------------------------------------------------------------------------

#define SALT_RESCUE 0x52455343u

void away_rescue_refresh(farm *f, const farmdata *fd) {
    int64_t today = today_of(f->last_seen);
    if (f->rescue.day == today) return;
    farm_rescue *r = &f->rescue;
    memset(r, 0, sizeof(*r));
    r->day = today;
    r->place = -1;
    r->res = -1;
    if (f->reputation < AWAY_RESCUE_REPUTATION) return; // count 0: nessuna missione
    sim_date d;
    sim_date_from_minutes(f->last_seen, &d);
    uint32_t s = sim_day_seed(d.year, d.month, d.day, SALT_RESCUE);
    // Luoghi di lavoro posseduti, per le missioni di mestiere.
    int owned[FD_MAX_PLACES];
    unsigned no = 0;
    for (unsigned p = 0; p < fd->place_count && p < FD_MAX_PLACES; p++)
        if (f->places[p].owned && fd->places[p].kind != PLACE_SERVICE) owned[no++] = (int)p;
    r->hours = next(&s) % 2 ? 24 : 12;
    if (no && next(&s) % 100 < 40) {
        r->kind = RESCUE_JOB;
        r->place = (int16_t)owned[next(&s) % no];
        r->job_level = (uint8_t)(3 + next(&s) % 4);
        r->count = 1;
        r->rep = 2;
    } else {
        unsigned types[32], nt = 0;
        for (unsigned t = 0; t < 32; t++)
            if (strcmp(pk_type_name((uint8_t)t), "???")) types[nt++] = t;
        r->kind = RESCUE_TYPE;
        r->type = (uint8_t)(nt ? types[next(&s) % nt] : 0);
        r->count = (uint8_t)(1 + next(&s) % 2);
        r->rep = 1;
    }
    if (r->hours == 24) r->rep++;
    r->money = 800u * r->count * r->hours / 12u;
    // Un prodotto o un cibo come regalo in piu'.
    int cand[128];
    unsigned nc = 0;
    for (unsigned i = 0; i < fd->res_count && nc < 128; i++)
        if ((fd->res[i].cat == RES_PRODUCT || fd->res[i].cat == RES_FOOD) && fd->res[i].price) cand[nc++] = (int)i;
    if (nc) {
        r->res = (int16_t)cand[next(&s) % nc];
        uint32_t q = 600u / fd->res[r->res].price;
        r->qty = (uint16_t)(q ? q : 1);
    }
}

bool away_rescue_fits(const farm *f, const farmdata *fd, const gamedata *gd, const unsigned mons[], unsigned n) {
    const farm_rescue *r = &f->rescue;
    if (!r->count || n != r->count || !team_ok(f, mons, n)) return false;
    (void)fd;
    for (unsigned i = 0; i < n; i++) {
        const farm_mon *m = &f->mons[mons[i]];
        if (r->kind == RESCUE_TYPE && !(away_species_types(gd, m->species) >> r->type & 1)) return false;
        if (r->kind == RESCUE_JOB && farm_job_level(farm_job_points(f, m->pid, m->otid, r->place)) < r->job_level)
            return false;
    }
    return true;
}

away_result away_rescue_accept(farm *f, const farmdata *fd, const gamedata *gd, const unsigned mons[], unsigned n) {
    farm_rescue *r = &f->rescue;
    if (r->day != today_of(f->last_seen) || !r->count) return AWAY_NO_OFFER;
    if (r->taken) return AWAY_TAKEN;
    if (!team_ok(f, mons, n)) return AWAY_UNAVAILABLE;
    if (!away_rescue_fits(f, fd, gd, mons, n)) return AWAY_REQUIREMENT;
    int k = free_trip(f, TRIP_RESCUE);
    if (k < 0) return AWAY_BUSY;
    farm_trip *t = &f->trips[k];
    memset(t, 0, sizeof(*t));
    t->kind = TRIP_RESCUE;
    t->region = -1;
    t->start = f->last_seen;
    t->end = f->last_seen + (int64_t)r->hours * 60;
    t->money = r->money;
    t->res = r->res;
    t->qty = r->qty;
    t->rep = r->rep;
    t->job_place = r->kind == RESCUE_JOB ? r->place : -1;
    r->taken = true;
    depart(f, k, mons, n);
    return AWAY_OK;
}

// --- Regali ---------------------------------------------------------------------------

// Una specie a caso tra le forme base allevabili con almeno uno dei tipi (0 = nessuna).
// max_tier >= 0: solo le specie delle fasce dell'Agenzia fino a quella.
static unsigned gift_species_tier(const farmdata *fd, const gamedata *gd, uint32_t types, int max_tier, uint32_t seed) {
    const farmrom *r = (const farmrom *)fd->rom;
    if (!r) return 0;
    static uint8_t seen[2048];
    unsigned count = 0, pick = 0;
    for (unsigned pass = 0; pass < 2; pass++) {
        memset(seen, 0, sizeof(seen));
        unsigned k = 0;
        for (unsigned id = 1; id < gd->species_count; id++) {
            unsigned dex = gd->species[id].dex;
            if (!dex || dex >= sizeof(seen) || seen[dex]) continue;
            seen[dex] = 1; // la prima forma del numero
            if (r->prevo[id] || fd_is_legend(fd, id) || farmrom_undiscovered(r, id) || !farmrom_has(r, id) ||
                (gd->egg_exclude && gd->egg_exclude[id]) || !(away_species_types(gd, id) & types))
                continue;
            if (max_tier >= 0) {
                int tier = roster_tier_of(r->bst[id]);
                if (tier < 0 || tier > max_tier) continue;
            }
            if (pass == 1 && k == pick) return id;
            k++;
        }
        if (pass == 0) {
            count = k;
            if (!count) return 0;
            pick = seed % count;
        }
    }
    return 0;
}

static unsigned gift_species(const farmdata *fd, const gamedata *gd, uint32_t types, uint32_t seed) {
    return gift_species_tier(fd, gd, types, -1, seed);
}

static void add_gift(farm *f, farm_gift_kind kind, unsigned species, unsigned level, uint32_t *s, int64_t t,
                     sim_report *rep) {
    for (unsigned k = 0; k < FARM_GIFTS; k++) {
        farm_gift *g = &f->gifts[k];
        if (g->kind != GIFT_NONE) continue;
        g->kind = (uint8_t)kind;
        g->species = (uint16_t)species;
        g->level = (uint8_t)level;
        g->pid = next(s);
        uint32_t iv = next(s);
        for (int i = 0; i < 6; i++) g->ivs[i] = (uint8_t)((iv >> (5 * i)) & 31);
        g->expires = t + AWAY_GIFT_HOURS * 60;
        rep->gifts++;
        return;
    }
    rep->gifts_lost++; // nessun posto: il regalo va perso
}

unsigned away_base_species(const farmdata *fd, const gamedata *gd, uint32_t types, uint32_t seed) {
    return gift_species(fd, gd, types, seed);
}

unsigned away_base_species_tier(const farmdata *fd, const gamedata *gd, int max_tier, uint32_t seed) {
    return gift_species_tier(fd, gd, 0xFFFFFFFFu, max_tier, seed);
}

void away_add_gift(farm *f, farm_gift_kind kind, unsigned species, unsigned level, uint32_t seed, int64_t t,
                   sim_report *rep) {
    uint32_t s = seed;
    add_gift(f, kind, species, level, &s, t, rep);
}

int away_new_egg(farm *f, const farmdata *fd, const gamedata *gd, unsigned species, uint32_t pid, const uint8_t ivs[6]) {
    const farmrom *r = (const farmrom *)fd->rom;
    int m = farm_add_internal(f, gd, (uint16_t)species, 1, pid, ivs);
    if (m < 0) return -1;
    farm_mon *x = &f->mons[m];
    x->flags |= FARM_MON_EGG;
    unsigned cycles = r && r->egg_cycles[species] ? r->egg_cycles[species] : 20;
    x->egg_left = (uint16_t)(cycles * 60u);
    return m;
}

farm_action away_gift_accept(farm *f, const farmdata *fd, const gamedata *gd, unsigned k, int *mon) {
    if (k >= FARM_GIFTS || f->gifts[k].kind == GIFT_NONE) return ACT_WRONG_ITEM;
    const farmrom *r = (const farmrom *)fd->rom;
    if (farm_beds_used(f) >= farm_beds(f, fd)) return ACT_NO_BED;
    farm_gift g = f->gifts[k];
    int m = g.kind == GIFT_EGG ? away_new_egg(f, fd, gd, g.species, g.pid, g.ivs)
                               : farm_add_internal(f, gd, g.species, g.level, g.pid, g.ivs);
    if (m < 0) return ACT_WRONG_ITEM;
    // Mosse dalla ROM; senza, quelle di farm_add_internal (i selvatici delle guardie non la chiedono).
    if (g.kind != GIFT_EGG && r) farmrom_initial_moves(r, g.species, g.level, f->mons[m].moves);
    if (g.kind == GIFT_WILD) bestiary_note(f, fd, g.species, BEAST_KEPT, f->last_seen, NULL);
    memset(&f->gifts[k], 0, sizeof(f->gifts[k]));
    if (mon) *mon = m;
    return ACT_OK;
}

void away_gift_decline(farm *f, unsigned k) {
    if (k < FARM_GIFTS) memset(&f->gifts[k], 0, sizeof(f->gifts[k]));
}

// --- Ritorni --------------------------------------------------------------------------

#define SALT_TRIP 0x54524950u

static void finish_explore(farm *f, const farmdata *fd, const gamedata *gd, const farm_trip *t, int64_t now,
                           sim_report *rep) {
    const fd_region *r = &fd->regions[t->region];
    uint32_t s = mix((uint32_t)t->start ^ mix((uint32_t)t->region * 977u + t->mon[0]) ^ SALT_TRIP);
    float hours = t->qty ? (float)t->qty : (float)(t->end - t->start) / 60.0f, power = 0.0f;
    unsigned levels = 0, members = 0;
    for (unsigned i = 0; i < t->n; i++) {
        int m = farm_mon_find(f, t->mon[i]);
        if (m < 0) continue;
        const farm_mon *x = &f->mons[m];
        unsigned explorer = farm_job_level(farm_job_points(f, x->pid, x->otid, FARM_JOB_EXPLORER));
        power += (0.5f + x->level / 100.0f) * (1.0f + 0.05f * (float)explorer);
        levels += x->level;
        members++;
    }
    unsigned units = (unsigned)(hours * power * AWAY_LOOT_RATE);
    if (!units && members) units = 1;
    unsigned total = 0;
    for (unsigned k = 0; k < r->loot_count; k++) total += r->weight[k];
    for (unsigned u = 0; u < units && total; u++) {
        unsigned roll = next(&s) % total, k = 0;
        while (roll >= r->weight[k]) roll -= r->weight[k++];
        farm_stock_add(&f->stock, r->loot[k], 1, 1);
        rep->loot++;
    }
    // Uova e selvatici: piu' probabili nei viaggi lunghi.
    unsigned chance = 2 + (unsigned)(hours / 4.0f); // per cento: 3% (4 ore), 4% (8), 8% (24)
    if (next(&s) % 100 < chance) {
        unsigned sp = gift_species(fd, gd, r->egg_types, next(&s));
        if (sp) add_gift(f, GIFT_EGG, sp, 1, &s, now, rep);
    }
    if (next(&s) % 100 < chance && members) {
        unsigned sp = gift_species(fd, gd, r->egg_types, next(&s));
        unsigned lvl = levels / members > 10 ? levels / members - 5 : 5;
        if (sp) {
            add_gift(f, GIFT_WILD, sp, lvl, &s, now, rep);
            bestiary_note(f, fd, sp, BEAST_SEEN, now, rep);
        }
    }
    // Appunti di una ricetta segreta: 2% (4 ore), 4% (8), 12% (24). Seme a parte.
    uint32_t ns = mix(s ^ 0x4E4F5445u);
    if (ns % 1000 < (unsigned)(hours * 5.0f) && lab_secret_discover(f, fd, ns >> 10, SECRET_BY_NOTE, -1, now) >= 0)
        rep->secrets++;
}

static void finish_rescue(farm *f, const farmdata *fd, const gamedata *gd, const farm_trip *t, int64_t now,
                          sim_report *rep) {
    uint32_t s = mix((uint32_t)t->start ^ mix(t->mon[0]) ^ SALT_RESCUE);
    // La ricompensa arriva per posta (i punti reputazione subito).
    farm_rep_add(f, t->rep);
    farm_mail m = {.kind = MAIL_RESCUE, .client = -1, .time = now, .money = t->money, .res = t->res, .stars = 1,
                   .qty = t->res >= 0 ? t->qty : 0};
    mail_post(f, &m);
    if (next(&s) % 100 < 5) {
        unsigned sp = gift_species(fd, gd, 0xFFFFFFFFu, next(&s));
        if (sp) add_gift(f, GIFT_EGG, sp, 1, &s, now, rep);
    }
    rep->rescues++;
}

bool away_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep) {
    bool changed = false;
    for (unsigned k = 0; k < FARM_TRIPS; k++) {
        farm_trip *tr = &f->trips[k];
        if (tr->kind == TRIP_NONE || t < tr->end) continue;
        if (tr->kind == TRIP_EXPLORE) finish_explore(f, fd, gd, tr, t, rep);
        else finish_rescue(f, fd, gd, tr, t, rep);
        for (unsigned i = 0; i < f->mon_count; i++)
            if (f->mons[i].trip == (int)k) f->mons[i].trip = -1; // tornano a riposo
        memset(tr, 0, sizeof(*tr));
        rep->trips++;
        changed = true;
    }
    for (unsigned i = f->mon_count; i-- > 0;)
        if (f->mons[i].origin == MON_LOAN && t >= f->mons[i].loan_until) {
            farm_remove_mon(f, i); // torna dal proprietario
            rep->loans_ended++;
            changed = true;
        }
    for (unsigned k = 0; k < FARM_GIFTS; k++)
        if (f->gifts[k].kind != GIFT_NONE && t >= f->gifts[k].expires) {
            memset(&f->gifts[k], 0, sizeof(f->gifts[k]));
            rep->gifts_lost++;
        }
    return changed;
}
