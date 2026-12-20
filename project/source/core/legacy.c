// legacy.c - migliorie, Rifondazione, Semi d'oro e sfide (vedi legacy.h).
#include "legacy.h"

#include <stdlib.h>
#include <string.h>

#include "sim.h"

// --- Migliorie ----------------------------------------------------------------------------

static bool tier_owned(const farm *f, const farmdata *fd, unsigned branch, unsigned tier) {
    for (unsigned k = 0; k < fd->perk_count; k++)
        if (fd->perks[k].branch == branch && fd->perks[k].tier == tier) return farm_perk(f, fd->perks[k].fx);
    return true; // riga assente: non blocca
}

perk_result perk_can_buy(const farm *f, const farmdata *fd, unsigned k) {
    if (k >= fd->perk_count) return PERK_ERR_ARGS;
    const fd_perk *p = &fd->perks[k];
    if (farm_perk(f, p->fx)) return PERK_OWNED;
    if (p->tier && !tier_owned(f, fd, p->branch, p->tier - 1u)) return PERK_LOCKED;
    if (f->money < (int64_t)p->money) return PERK_NO_MONEY;
    for (unsigned i = 0; i < p->n; i++)
        if (farm_stock_count(&f->stock, p->res[i]) < p->qty[i]) return PERK_NO_STOCK;
    return PERK_OK;
}

perk_result perk_buy(farm *f, const farmdata *fd, unsigned k) {
    perk_result r = perk_can_buy(f, fd, k);
    if (r != PERK_OK) return r;
    const fd_perk *p = &fd->perks[k];
    for (unsigned i = 0; i < p->n; i++) farm_stock_take(&f->stock, p->res[i], p->qty[i]);
    f->money -= p->money;
    f->legacy.perks |= (uint16_t)(1u << p->fx);
    return PERK_OK;
}

unsigned perk_owned(const farm *f) {
    unsigned n = 0;
    for (unsigned k = 0; k < PERK_COUNT; k++) n += farm_perk(f, k);
    return n;
}

unsigned legacy_lab_queue(const farm *f) { return FARM_LAB_QUEUE_BASE + (farm_perk(f, PERK_QUEUE) ? 1u : 0u); }
unsigned legacy_orders(const farm *f) { return FARM_ORDERS_BASE + (farm_perk(f, PERK_ORDER) ? 1u : 0u); }

// --- Semi d'oro e sfide -------------------------------------------------------------------

unsigned legacy_seeds(const farm *f) {
    unsigned base = f->legacy.refounds < FARM_SEEDS_BASE ? f->legacy.refounds : FARM_SEEDS_BASE;
    unsigned n = base + f->legacy.seeds_bonus;
    return n > FARM_SEEDS_MAX ? FARM_SEEDS_MAX : n;
}

float legacy_seed_mult(const farm *f) { return 1.0f + LEGACY_SEED_BONUS * (float)legacy_seeds(f); }

unsigned legacy_challenge_seeds(unsigned bit) { return bit == CHAL_BANK_ONLY ? 2u : (bit & CHAL_ALL) ? 1u : 0u; }

unsigned legacy_offline_days(const farm *f) { return farm_challenge(f, CHAL_NO_RECOVERY) ? 1u : SIM_MAX_OFFLINE_DAYS; }

unsigned legacy_inc_chance(const farm *f, const farmdata *fd) {
    unsigned c = fd->cfg.inc_chance;
    if (f && farm_challenge(f, CHAL_HARD_YEAR)) c *= 2u;
    return c > 100u ? 100u : c;
}

bool legacy_challenge_quit(farm *f, unsigned bit) {
    if (!(bit & CHAL_ALL) || (bit & (bit - 1u)) || !(f->legacy.challenges & bit)) return false;
    f->legacy.challenges &= (uint8_t)~bit;
    f->legacy.quit |= (uint8_t)bit;
    return true;
}

// --- Amuleto cromatico --------------------------------------------------------------------

bool legacy_is_charm(const farmdata *fd, int res) {
    return res >= 0 && (unsigned)res < fd->res_count && !strcmp(fd->res[res].key, "amuleto");
}

bool legacy_charm_allowed(const farm *f, const farmdata *fd, int res) {
    return !legacy_is_charm(fd, res) || (f->legacy.refounds > 0 && !f->legacy.charm);
}

unsigned legacy_shiny_mult(const farm *f) { return f->legacy.charm ? LEGACY_CHARM_MULT : 1u; }

// --- Rifondazione -------------------------------------------------------------------------

refound_result refound_check(const farm *f, const farmdata *fd) {
    if (f->reputation < FARM_REP_MAX) return REFOUND_REP;
    for (unsigned p = 0; p < f->place_count && p < fd->place_count; p++)
        if (fd->places[p].kind == PLACE_FIELD && (!f->places[p].owned || f->places[p].level < FD_MAX_LEVEL))
            return REFOUND_FIELDS;
    for (unsigned i = 0; i < f->mon_count; i++)
        if (f->mons[i].origin == MON_BANK) return REFOUND_BANK;
    return REFOUND_OK;
}

static bool keep_ok(const farm *f, const uint32_t *keep, unsigned n, unsigned max) {
    if (n > max || (n && !keep)) return false;
    for (unsigned k = 0; k < n; k++) {
        int i = farm_mon_find(f, keep[k]);
        if (i < 0 || f->mons[i].origin != MON_INTERNAL || farm_mon_is_away(&f->mons[i])) return false;
        for (unsigned j = 0; j < k; j++)
            if (keep[j] == keep[k]) return false;
    }
    return true;
}

refound_result refound(farm *f, const farmdata *fd, const gamedata *gd, const uint32_t *keep, unsigned n,
                       uint8_t challenges, refound_info *info) {
    refound_info dummy;
    if (!info) info = &dummy;
    memset(info, 0, sizeof(*info));
    refound_result r = refound_check(f, fd);
    if (r != REFOUND_OK) return r;
    challenges &= CHAL_ALL;
    bool bank_only = (challenges & CHAL_BANK_ONLY) != 0;
    if (!keep_ok(f, keep, n, bank_only ? 3u : FARM_KEEP_MAX)) return REFOUND_KEEP;

    farm *nf = malloc(sizeof(*nf));
    if (!nf) return REFOUND_NO_MEM;
    int64_t t = f->last_seen;
    if (!farm_new(nf, fd, gd, t)) {
        farm_free(nf);
        free(nf);
        return REFOUND_NO_MEM;
    }
    // Lavoratori iniziali nuovi: PID diversi da quelli delle partite prima, stessa natura.
    // Con "Solo banca" i Pokemon tenuti prendono il posto dei primi.
    for (unsigned i = 0; i < nf->mon_count; i++) {
        farm_mon *m = &nf->mons[i];
        uint32_t base = m->pid + (uint32_t)(f->legacy.refounds + 1u) * 0x10000u;
        m->pid = base - base % 25u + m->pid % 25u;
        m->id = f->next_mon_id++;
    }
    while (bank_only && nf->mon_count && nf->mon_count + n > 3) farm_remove_mon(nf, nf->mon_count - 1);
    farm_mon *v = realloc(nf->mons, (nf->mon_count + n) * sizeof(*v) + 1);
    if (!v) {
        farm_free(nf);
        free(nf);
        return REFOUND_NO_MEM;
    }
    nf->mons = v;
    for (unsigned k = 0; k < n; k++) {
        farm_mon m = f->mons[farm_mon_find(f, keep[k])];
        m.place = -1;
        m.slot = 0;
        m.trip = -1;
        m.mood_place = m.mood_other = -1;
        m.mood_since = 0;
        m.mood_other_min = 0;
        m.energy = FARM_ENERGY_MAX;
        nf->mons[nf->mon_count++] = m;
    }
    for (unsigned i = 0; i < f->mon_count; i++) info->loans += f->mons[i].origin == MON_LOAN;
    info->kept = n;

    // Sfide completate: quelle ancora attive arrivando fin qui.
    for (unsigned b = 1; b & CHAL_ALL; b <<= 1)
        if (f->legacy.challenges & b) {
            info->completed |= (uint8_t)b;
            info->seeds_won += legacy_challenge_seeds(b);
        }

    // Cio' che resta.
    nf->created = f->created;
    nf->next_mon_id = f->next_mon_id;
    nf->trainer = f->trainer;
    nf->exchange_seq = f->exchange_seq;
    nf->legend_month = f->legend_month;
    memcpy(nf->clients, f->clients, sizeof(nf->clients));
    memcpy(nf->mail, f->mail, sizeof(nf->mail));
    nf->mail_count = f->mail_count;
    memcpy(nf->legends_got, f->legends_got, sizeof(nf->legends_got));
    nf->legends_got_n = f->legends_got_n;
    nf->orders_done = f->orders_done;
    memcpy(nf->medals, f->medals, sizeof(nf->medals));
    nf->town = f->town;
    memcpy(nf->sv.museum, f->sv.museum, sizeof(nf->sv.museum));
    nf->sv.museum_n = f->sv.museum_n;
    nf->sv.museum_value = f->sv.museum_value;
    nf->secrets_known = f->secrets_known;
    memcpy(nf->secret_hints, f->secret_hints, sizeof(nf->secret_hints));
    memcpy(nf->beasts, f->beasts, sizeof(nf->beasts));
    nf->beast_count = f->beast_count;
    nf->stats = f->stats;
    memcpy(nf->registry, f->registry, sizeof(nf->registry));
    nf->registry_count = f->registry_count;
    memcpy(nf->plaques, f->plaques, sizeof(nf->plaques));
    nf->plaque_count = f->plaque_count;
    nf->goals_done = f->goals_done;
    nf->guide = f->guide;
    nf->tasks = f->tasks;
    nf->story = f->story;
    nf->almanac = f->almanac;
    // Le scelte di Fine giornata restano (le soglie sono per risorsa, valide anche nella fattoria nuova).
    nf->eod = f->eod;
    nf->events = f->events;
    nf->legacy = f->legacy;
    nf->legacy.refounds++;
    unsigned bonus = nf->legacy.seeds_bonus + info->seeds_won;
    nf->legacy.seeds_bonus = (uint8_t)(bonus > FARM_SEEDS_MAX ? FARM_SEEDS_MAX : bonus);
    nf->legacy.challenges = challenges;
    nf->legacy.quit = 0;
    nf->legacy.founded = t;
    // Mestieri e coppie passano interi (legati a PID e ID allenatore).
    free(nf->jobs);
    free(nf->pairs);
    nf->jobs = f->jobs;
    nf->job_count = f->job_count;
    nf->pairs = f->pairs;
    nf->pair_count = f->pair_count;
    f->jobs = NULL;
    f->pairs = NULL;
    f->job_count = f->pair_count = 0;

    farm_free(f);
    *f = *nf;
    free(nf);
    return REFOUND_OK;
}
