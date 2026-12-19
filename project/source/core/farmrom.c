#include "farmrom.h"

#include <stdlib.h>
#include <string.h>

#define LEARN_MAX 128

bool farmrom_load(farmrom *r, const gbarom *rom, const gamedata *gd) {
    memset(r, 0, sizeof(*r));
    unsigned n = gd->species_count;
    if (!rom || !n) return false;
    r->species_count = n;
    r->bst = calloc(n, sizeof(*r->bst));
    r->egg_groups = calloc(n, sizeof(*r->egg_groups));
    r->egg_cycles = calloc(n, 1);
    r->prevo = calloc(n, sizeof(*r->prevo));
    r->evo_start = calloc(n, sizeof(*r->evo_start));
    r->evo_count = calloc(n, 1);
    r->learn_start = calloc(n, sizeof(*r->learn_start));
    r->learn_count = calloc(n, sizeof(*r->learn_count));
    unsigned evo_cap = 1024, learn_cap = 16384, evo_n = 0, learn_n = 0;
    r->evos = malloc(evo_cap * sizeof(*r->evos));
    r->learn = malloc(learn_cap * sizeof(*r->learn));
    if (!r->bst || !r->egg_groups || !r->egg_cycles || !r->prevo || !r->evo_start || !r->evo_count ||
        !r->learn_start || !r->learn_count || !r->evos || !r->learn)
        goto fail;

    for (unsigned s = 1; s < n; s++) {
        gbarom_breeding b;
        if (gbarom_species_breeding(rom, s, &b)) {
            unsigned sum = 0;
            for (int k = 0; k < 6; k++) sum += b.base[k];
            r->bst[s] = (uint16_t)sum;
            r->egg_groups[s][0] = b.egg_groups[0];
            r->egg_groups[s][1] = b.egg_groups[1];
            r->egg_cycles[s] = b.egg_cycles;
        }
        gbarom_evo ev[GBAROM_EVOS_MAX];
        unsigned ne = gbarom_evolutions(rom, s, ev);
        if (evo_n + ne > evo_cap) {
            evo_cap = (evo_n + ne) * 2;
            gbarom_evo *p = realloc(r->evos, evo_cap * sizeof(*p));
            if (!p) goto fail;
            r->evos = p;
        }
        r->evo_start[s] = evo_n;
        r->evo_count[s] = (uint8_t)ne;
        memcpy(r->evos + evo_n, ev, ne * sizeof(*ev));
        evo_n += ne;

        gbarom_learn ls[LEARN_MAX];
        unsigned nl = gbarom_learnset(rom, s, ls, LEARN_MAX);
        if (learn_n + nl > learn_cap) {
            learn_cap = (learn_n + nl) * 2;
            gbarom_learn *p = realloc(r->learn, learn_cap * sizeof(*p));
            if (!p) goto fail;
            r->learn = p;
        }
        r->learn_start[s] = learn_n;
        r->learn_count[s] = (uint16_t)nl;
        memcpy(r->learn + learn_n, ls, nl * sizeof(*ls));
        learn_n += nl;
    }
    // Evoluzione precedente: la prima specie (ID piu' basso) che si evolve in quella.
    for (unsigned s = 1; s < n; s++)
        for (unsigned k = 0; k < r->evo_count[s]; k++) {
            unsigned t = r->evos[r->evo_start[s] + k].target;
            if (t < n && !r->prevo[t] && t != s) r->prevo[t] = (uint16_t)s;
        }
    return true;
fail:
    farmrom_free(r);
    return false;
}

void farmrom_free(farmrom *r) {
    free(r->bst);
    free(r->egg_groups);
    free(r->egg_cycles);
    free(r->prevo);
    free(r->evo_start);
    free(r->evo_count);
    free(r->evos);
    free(r->learn_start);
    free(r->learn_count);
    free(r->learn);
    memset(r, 0, sizeof(*r));
}

bool farmrom_has(const farmrom *r, unsigned species) {
    return r && species && species < r->species_count && r->bst[species];
}

unsigned farmrom_base(const farmrom *r, unsigned species) {
    if (!r || species >= r->species_count) return species;
    for (int guard = 0; guard < 8 && r->prevo[species]; guard++) species = r->prevo[species];
    return species;
}

bool farmrom_undiscovered(const farmrom *r, unsigned species) {
    return farmrom_has(r, species) && r->egg_groups[species][0] == GBAROM_EGG_GROUP_UNDISCOVERED &&
           r->egg_groups[species][1] == GBAROM_EGG_GROUP_UNDISCOVERED;
}

bool farmrom_is_ditto(const farmrom *r, unsigned species) {
    return farmrom_has(r, species) &&
           (r->egg_groups[species][0] == GBAROM_EGG_GROUP_DITTO || r->egg_groups[species][1] == GBAROM_EGG_GROUP_DITTO);
}

static bool knows(const uint16_t m[4], uint16_t move) {
    for (int i = 0; i < 4; i++)
        if (m[i] == move) return true;
    return false;
}

unsigned farmrom_learn_levels(const farmrom *r, unsigned species, unsigned from, unsigned to, uint16_t moves[4],
                              unsigned *skipped) {
    unsigned learned = 0;
    if (skipped) *skipped = 0;
    if (!farmrom_has(r, species)) return 0;
    const gbarom_learn *ls = r->learn + r->learn_start[species];
    for (unsigned i = 0; i < r->learn_count[species]; i++) {
        if (!ls[i].move || ls[i].level <= from || ls[i].level > to || knows(moves, ls[i].move)) continue;
        int k = 0;
        while (k < 4 && moves[k]) k++;
        if (k < 4) {
            moves[k] = ls[i].move;
            learned++;
        } else if (skipped) {
            (*skipped)++;
        }
    }
    return learned;
}

void farmrom_initial_moves(const farmrom *r, unsigned species, unsigned level, uint16_t moves[4]) {
    memset(moves, 0, 4 * sizeof(moves[0]));
    if (!farmrom_has(r, species)) return;
    const gbarom_learn *ls = r->learn + r->learn_start[species];
    for (unsigned i = 0; i < r->learn_count[species] && ls[i].level <= level; i++) {
        if (!ls[i].move || knows(moves, ls[i].move)) continue;
        int k = 0;
        while (k < 4 && moves[k]) k++;
        if (k == 4) {
            memmove(moves, moves + 1, 3 * sizeof(moves[0]));
            k = 3;
        }
        moves[k] = ls[i].move;
    }
}
