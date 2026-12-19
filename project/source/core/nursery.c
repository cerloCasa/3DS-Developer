#include "nursery.h"

#include <stdio.h>
#include <string.h>

#include "legacy.h"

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

static uint32_t seed_of(int64_t t, uint32_t a, uint32_t b, uint32_t salt) {
    return mix((uint32_t)t ^ mix((uint32_t)(t >> 32) ^ salt) ^ mix(a * 31u + b));
}

static const farmrom *rom_of(const farmdata *fd) { return (const farmrom *)fd->rom; }

static int res_key(const farmdata *fd, const char *key) { return fd_res_find(fd, key); }

static bool holds(const farmdata *fd, const farm_mon *m, const char *key) {
    return m->tool >= 0 && m->tool == res_key(fd, key);
}

// PID con la natura voluta, il piu' vicino possibile a quello di partenza.
static uint32_t pid_with_nature(uint32_t pid, unsigned nature) {
    uint32_t p = pid - pid % 25 + nature;
    if (p < pid - pid % 25) p -= 25; // traboccato oltre 2^32
    return p;
}

static void set_species_name(farm_mon *m, const gamedata *gd) {
    if (m->flags & FARM_MON_NICKNAMED) return;
    const char *name = gd ? gd_species_name(gd, m->species) : NULL;
    snprintf(m->nickname, sizeof(m->nickname), "%s", name ? name : "");
}

static uint8_t growth_of(const gamedata *gd, unsigned species) {
    const gd_species *s = gd ? gd_species_get(gd, species) : NULL;
    return s ? s->growth : 0;
}

// --- Pensione -----------------------------------------------------------------------

const char *nursery_check_str(breed_check c) {
    switch (c) {
    case BREED_OK: return "compatibili";
    case BREED_NO_ROM: return "servono i dati della ROM";
    case BREED_EGG: return "un uovo non alleva";
    case BREED_LEGEND: return "i leggendari non si allevano";
    case BREED_UNDISCOVERED: return "non alleva (gruppo Sconosciuto)";
    case BREED_DITTOS: return "due Ditto non allevano";
    case BREED_GENDER: return "sesso non compatibile";
    case BREED_GROUP: return "nessun gruppo uova in comune";
    }
    return "?";
}

breed_check nursery_compatible(const farm *f, const farmdata *fd, const gamedata *gd, unsigned a, unsigned b) {
    const farmrom *r = rom_of(fd);
    if (!r) return BREED_NO_ROM;
    if (a >= f->mon_count || b >= f->mon_count || a == b) return BREED_GENDER;
    const farm_mon *A = &f->mons[a], *B = &f->mons[b];
    if (farm_mon_is_egg(A) || farm_mon_is_egg(B)) return BREED_EGG;
    if (fd_is_legend(fd, A->species) || fd_is_legend(fd, B->species)) return BREED_LEGEND;
    if (!farmrom_has(r, A->species) || !farmrom_has(r, B->species) || farmrom_undiscovered(r, A->species) ||
        farmrom_undiscovered(r, B->species))
        return BREED_UNDISCOVERED;
    bool da = farmrom_is_ditto(r, A->species), db = farmrom_is_ditto(r, B->species);
    if (da && db) return BREED_DITTOS;
    if (da || db) return BREED_OK;
    char ga = farm_mon_gender(A, gd), gb = farm_mon_gender(B, gd);
    if (ga == 'N' || gb == 'N' || ga == gb) return BREED_GENDER;
    const uint8_t *ea = r->egg_groups[A->species], *eb = r->egg_groups[B->species];
    for (int i = 0; i < 2; i++)
        for (int j = 0; j < 2; j++)
            if (ea[i] == eb[j]) return BREED_OK;
    return BREED_GROUP;
}

// Genitore che decide la specie (e l'abilita' nascosta): la madre, o chi non e' Ditto.
static unsigned mother_of(const farm *f, const farmdata *fd, const gamedata *gd, unsigned a, unsigned b) {
    const farmrom *r = rom_of(fd);
    if (farmrom_is_ditto(r, f->mons[a].species)) return b;
    if (farmrom_is_ditto(r, f->mons[b].species)) return a;
    return farm_mon_gender(&f->mons[a], gd) == 'F' ? a : b;
}

unsigned nursery_egg_species(const farm *f, const farmdata *fd, const gamedata *gd, unsigned a, unsigned b) {
    if (nursery_compatible(f, fd, gd, a, b) != BREED_OK) return 0;
    const farmrom *r = rom_of(fd);
    unsigned sp = farmrom_base(r, f->mons[mother_of(f, fd, gd, a, b)].species);
    // Forme che la ROM non distingue (egg_exclude.tsv): si passa alla prima forma del numero.
    if (gd->egg_exclude && sp < gd->species_count && gd->egg_exclude[sp]) {
        unsigned dex = gd->species[sp].dex;
        for (unsigned id = 1; dex && id < gd->species_count; id++)
            if (gd->species[id].dex == dex && !gd->egg_exclude[id]) return id;
        return 0;
    }
    return sp;
}

unsigned nursery_chain_mult(unsigned chain) {
    if (chain >= 30) return 6;
    if (chain >= 15) return 4;
    if (chain >= 5) return 2;
    return 1;
}

// Mestiere del piccolo: un terzo del livello migliore dei genitori (massimo 3),
// +1 se entrambi sono esperti in quel luogo.
static void inherit_job(farm *f, const farm_mon *A, const farm_mon *B, uint32_t pid, uint32_t otid) {
    unsigned best = 0;
    int place = -1;
    for (unsigned j = 0; j < f->job_count; j++) {
        const farm_job *job = &f->jobs[j];
        bool mine = (job->pid == A->pid && job->otid == A->otid) || (job->pid == B->pid && job->otid == B->otid);
        if (!mine) continue;
        unsigned lvl = farm_job_level(job->points);
        if (lvl > best) best = lvl, place = job->place;
    }
    if (place < 0) return;
    unsigned lvl = best / 3;
    if (farm_job_level(farm_job_points(f, A->pid, A->otid, place)) >= NURSERY_EXPERT_JOB &&
        farm_job_level(farm_job_points(f, B->pid, B->otid, place)) >= NURSERY_EXPERT_JOB)
        lvl++;
    if (lvl > NURSERY_JOB_INHERIT_MAX) lvl = NURSERY_JOB_INHERIT_MAX;
    if (lvl >= 2) farm_job_add(f, pid, otid, place, farm_job_points_for(lvl));
}

static int lay_egg(farm *f, const farmdata *fd, const gamedata *gd, unsigned a, unsigned b, unsigned chain,
                   uint32_t seed) {
    const farmrom *r = rom_of(fd);
    unsigned sp = nursery_egg_species(f, fd, gd, a, b);
    if (!sp) return -1;
    farm_mon A = f->mons[a], B = f->mons[b]; // copie: l'aggiunta sposta l'array
    const farm_mon *mother = mother_of(f, fd, gd, a, b) == a ? &A : &B;

    uint32_t s = seed;
    uint32_t pid = next(&s);
    // Natura: dalla Pietrastante (a caso se la tengono tutti e due).
    unsigned natures[2], nn = 0;
    if (holds(fd, &A, "pietrastante")) natures[nn++] = farm_mon_nature(&A);
    if (holds(fd, &B, "pietrastante")) natures[nn++] = farm_mon_nature(&B);
    if (nn) pid = pid_with_nature(pid, natures[next(&s) % nn]);
    // IV: 3 dai genitori (5 con il Filo Rosso), su statistiche diverse.
    uint8_t ivs[6];
    for (int k = 0; k < 6; k++) ivs[k] = (uint8_t)(next(&s) & 31);
    unsigned idx[6] = {0, 1, 2, 3, 4, 5};
    for (int k = 5; k > 0; k--) {
        unsigned j = next(&s) % (unsigned)(k + 1), t = idx[k];
        idx[k] = idx[j];
        idx[j] = t;
    }
    unsigned inherit = holds(fd, &A, "filorosso") || holds(fd, &B, "filorosso") ? 5 : 3;
    for (unsigned k = 0; k < inherit; k++) ivs[idx[k]] = (next(&s) & 1 ? &A : &B)->ivs[idx[k]];
    bool hidden = farm_mon_has_hidden(mother) && next(&s) % 100 < NURSERY_HIDDEN_PERCENT;
    bool shiny = next(&s) % NURSERY_SHINY_ODDS < nursery_chain_mult(chain) * legacy_shiny_mult(f); // Amuleto x3

    int m = farm_add_internal(f, gd, (uint16_t)sp, 1, pid, ivs);
    if (m < 0) return -1;
    farm_mon *egg = &f->mons[m];
    egg->flags |= FARM_MON_EGG | (hidden ? FARM_MON_HIDDEN : 0) | (shiny ? FARM_MON_SHINY : 0);
    unsigned cycles = r->egg_cycles[sp] ? r->egg_cycles[sp] : 1;
    egg->egg_left = (uint16_t)(cycles * 60u);
    inherit_job(f, &A, &B, egg->pid, egg->otid);
    return m;
}

bool nursery_daycare_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep) {
    int dc = fd_place_find(fd, "pensione");
    if (dc < 0 || !rom_of(fd) || (unsigned)dc >= f->place_count || !f->places[dc].owned) return false;
    unsigned pairs = farm_place_slots(f, fd, dc) / 2;
    bool added = false;
    for (unsigned k = 0; k < FARM_DAYCARE_MAX; k++) {
        farm_daycare *d = &f->daycare[k];
        int a = k < pairs ? farm_slot_mon(f, dc, 2 * k) : -1;
        int b = k < pairs ? farm_slot_mon(f, dc, 2 * k + 1) : -1;
        if (a < 0 || b < 0 || nursery_compatible(f, fd, gd, (unsigned)a, (unsigned)b) != BREED_OK) {
            d->active = false;
            continue;
        }
        uint32_t ia = f->mons[a].id, ib = f->mons[b].id;
        // La catena continua solo con gli stessi genitori.
        bool same = (d->mon[0] == ia && d->mon[1] == ib) || (d->mon[0] == ib && d->mon[1] == ia);
        if (!d->active || !same) {
            if (!same) d->chain = 0;
            d->mon[0] = ia;
            d->mon[1] = ib;
            d->active = true;
            d->next_egg = t + NURSERY_EGG_MIN + seed_of(t, ia, ib, k) % (NURSERY_EGG_SPREAD + 1);
            continue;
        }
        if (t < d->next_egg || farm_beds_used(f) >= farm_beds(f, fd)) continue;
        // Cibo per l'uovo: 2 Frullati, oppure 1 Torta.
        int shake = res_key(fd, "frullato"), cake = res_key(fd, "torta");
        bool fed_shake = shake >= 0 && farm_stock_count(&f->stock, shake) >= 2;
        bool fed_cake = !fed_shake && cake >= 0 && farm_stock_count(&f->stock, cake) >= 1;
        if (!fed_shake && !fed_cake) continue;
        if (lay_egg(f, fd, gd, (unsigned)a, (unsigned)b, d->chain, seed_of(t, ia, ib, 0x45474721u ^ k)) < 0) continue;
        farm_stock_take(&f->stock, fed_shake ? shake : cake, fed_shake ? 2 : 1);
        if (d->chain < UINT16_MAX) d->chain++;
        d->next_egg = t + NURSERY_EGG_MIN + seed_of(t, ib, ia, k) % (NURSERY_EGG_SPREAD + 1);
        rep->eggs++;
        added = true;
    }
    return added;
}

bool nursery_egg_minute(farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, sim_report *rep) {
    farm_mon *m = &f->mons[mon];
    const farmrom *r = rom_of(fd);
    if (!farm_mon_is_egg(m) || !r || m->place < 0 || fd->places[m->place].kind == PLACE_SERVICE) return false;
    if (m->egg_left > 1) {
        m->egg_left--;
        return false;
    }
    m->egg_left = 0;
    m->flags &= (uint8_t)~FARM_MON_EGG;
    m->level = 1;
    m->exp = gd_exp_for_level(growth_of(gd, m->species), 1);
    farmrom_initial_moves(r, m->species, 1, m->moves);
    m->friendship = NURSERY_HATCH_FRIENDSHIP;
    m->energy = FARM_ENERGY_MAX;
    set_species_name(m, gd);
    rep->hatched++;
    return true;
}

int nursery_fossil(farm *f, const farmdata *fd, const gamedata *gd, uint32_t seed) {
    const farmrom *r = rom_of(fd);
    if (!r || !fd->fossil_count || farm_beds_used(f) >= farm_beds(f, fd)) return -1;
    uint32_t s = seed;
    unsigned sp = fd->fossils[next(&s) % fd->fossil_count];
    uint32_t pid = next(&s);
    uint8_t ivs[6];
    for (int k = 0; k < 6; k++) ivs[k] = (uint8_t)(next(&s) & 31);
    int m = farm_add_internal(f, gd, (uint16_t)sp, NURSERY_FOSSIL_LEVEL, pid, ivs);
    if (m >= 0) farmrom_initial_moves(r, sp, NURSERY_FOSSIL_LEVEL, f->mons[m].moves);
    return m;
}

// --- Caramelle Rare e pietre ------------------------------------------------------------

unsigned nursery_learn(farm_mon *m, const farmdata *fd, unsigned from, unsigned *skipped) {
    if (skipped) *skipped = 0;
    if (m->origin != MON_INTERNAL || farm_mon_is_egg(m) || !rom_of(fd)) return 0;
    return farmrom_learn_levels(rom_of(fd), m->species, from, m->level, m->moves, skipped);
}

static void diff_moves(const uint16_t before[4], const uint16_t after[4], nursery_result *out) {
    for (int k = 0; k < 4; k++) {
        bool old = false;
        for (int j = 0; j < 4; j++) old |= before[j] == after[k];
        if (after[k] && !old && out->nlearned < 4) out->learned[out->nlearned++] = after[k];
    }
}

static farm_action internal_ok(const farm *f, const farmdata *fd, unsigned mon) {
    if (mon >= f->mon_count) return ACT_WRONG_ITEM;
    if (f->mons[mon].origin != MON_INTERNAL) return ACT_NOT_INTERNAL;
    if (farm_mon_is_egg(&f->mons[mon])) return ACT_EGG;
    if (!rom_of(fd)) return ACT_NO_ROM;
    return ACT_OK;
}

farm_action nursery_use_candy(farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, nursery_result *out) {
    nursery_result dummy;
    if (!out) out = &dummy;
    memset(out, 0, sizeof(*out));
    farm_action a = internal_ok(f, fd, mon);
    if (a != ACT_OK) return a;
    farm_mon *m = &f->mons[mon];
    if (m->level >= 100) return ACT_MAX_LEVEL;
    if (!farm_stock_take(&f->stock, res_key(fd, "caramella"), 1)) return ACT_NO_STOCK;
    uint16_t before[4];
    memcpy(before, m->moves, sizeof(before));
    unsigned from = m->level++;
    m->exp = gd_exp_for_level(growth_of(gd, m->species), m->level);
    nursery_learn(m, fd, from, &out->nskipped);
    diff_moves(before, m->moves, out);
    return ACT_OK;
}

// ID dello strumento del gioco con lo stesso nome inglese della risorsa.
static int game_item(const farmdata *fd, const gamedata *gd, int res) {
    if (res < 0 || (unsigned)res >= fd->res_count || !gd) return -1;
    const char *name = fd->res[res].name[LANG_EN];
    for (unsigned i = 0; i < gd->items.count; i++)
        if (gd->items.names[i] && !strcmp(gd->items.names[i], name)) return (int)i;
    return -1;
}

unsigned nursery_stone_target(const farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int res) {
    if (internal_ok(f, fd, mon) != ACT_OK || fd->res[res].cat != RES_ITEM) return 0;
    int item = game_item(fd, gd, res);
    const farmrom *r = rom_of(fd);
    const farm_mon *m = &f->mons[mon];
    if (item < 0 || !farmrom_has(r, m->species)) return 0;
    for (unsigned k = 0; k < r->evo_count[m->species]; k++) {
        const gbarom_evo *e = &r->evos[r->evo_start[m->species] + k];
        if (e->method != FARMROM_EVO_ITEM || e->param != (unsigned)item) continue;
        if (e->extra == 254 && farm_mon_gender(m, gd) != 'F') continue;
        if (e->extra && e->extra != 254) continue; // altre condizioni: non gestite in fattoria
        return e->target;
    }
    return 0;
}

farm_action nursery_use_stone(farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int res,
                              nursery_result *out) {
    nursery_result dummy;
    if (!out) out = &dummy;
    memset(out, 0, sizeof(*out));
    farm_action a = internal_ok(f, fd, mon);
    if (a != ACT_OK) return a;
    if (res < 0 || (unsigned)res >= fd->res_count || fd->res[res].cat != RES_ITEM) return ACT_WRONG_ITEM;
    unsigned target = nursery_stone_target(f, fd, gd, mon, res);
    if (!target) return ACT_NO_EFFECT;
    if (!farm_stock_take(&f->stock, res, 1)) return ACT_NO_STOCK;
    farm_mon *m = &f->mons[mon];
    out->species_from = m->species;
    m->species = (uint16_t)target;
    // Stesso livello: l'EXP resta dentro il livello anche se la curva cambia.
    uint8_t g = growth_of(gd, target);
    uint32_t lo = gd_exp_for_level(g, m->level);
    uint32_t hi = m->level < 100 ? gd_exp_for_level(g, m->level + 1u) - 1 : lo;
    if (m->exp < lo) m->exp = lo;
    if (m->exp > hi) m->exp = hi;
    set_species_name(m, gd);
    // Mosse della nuova specie al livello attuale.
    uint16_t before[4];
    memcpy(before, m->moves, sizeof(before));
    nursery_learn(m, fd, m->level - 1u, &out->nskipped);
    diff_moves(before, m->moves, out);
    return ACT_OK;
}
