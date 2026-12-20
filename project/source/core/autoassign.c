// autoassign.c - assegnazione automatica (vedi autoassign.h).
#include "autoassign.h"

#include <stdlib.h>
#include <string.h>

#include "build.h"
#include "sim.h"

// Un materiale che manca ai prossimi potenziamenti dei luoghi posseduti vale di piu': se no
// Fucina, Telaio e Vetreria (che rendono poco all'ora) restano vuoti e la fattoria non cresce.
#define AUTOASSIGN_NEED_MULT 3.0f

// Unita' di res che servono ai prossimi potenziamenti dei luoghi posseduti.
static uint32_t upgrade_need(const farm *f, const farmdata *fd, int res) {
    uint32_t need = 0;
    for (unsigned p = 0; p < f->place_count; p++) {
        if (!f->places[p].owned || f->places[p].level >= FD_MAX_LEVEL) continue;
        const fd_upgrade *u = build_upgrade_needs(fd, (int)p, f->places[p].level + 1u);
        for (unsigned k = 0; u && k < u->n; k++)
            if (u->res[k] == res) need += u->qty[k];
    }
    return need;
}

// Manca res a un potenziamento, o manca come ingrediente di un materiale che manca
// (un passo solo: il minerale per i lingotti, la lana per la stoffa)?
static bool material_missing(const farm *f, const farmdata *fd, int res) {
    uint32_t have = farm_stock_count(&f->stock, res);
    uint32_t need = upgrade_need(f, fd, res);
    if (need > have) return true;
    for (unsigned c = 0; c < fd->recipe_count; c++) {
        const fd_recipe *r = &fd->recipes[c];
        if (r->secret >= 0 || !f->places[r->place].owned) continue;
        for (unsigned i = 0; i < r->n_in; i++) {
            if (r->in[i].res != res) continue;
            uint32_t pn = upgrade_need(f, fd, r->product), ph = farm_stock_count(&f->stock, r->product);
            if (pn <= ph) continue;
            uint32_t batches = (pn - ph + (r->qty ? r->qty : 1) - 1) / (r->qty ? r->qty : 1);
            need += batches * r->in[i].qty;
        }
    }
    return need > have;
}

// Ci sono gli ingredienti per almeno una partita (se no chi ci lavora sta fermo)?
static bool has_batch(const farm *f, const fd_recipe *r) {
    for (unsigned i = 0; i < r->n_in; i++)
        if (farm_stock_count(&f->stock, r->in[i].res) < r->in[i].qty) return false;
    return true;
}

bool farm_slot_locked(const farm *f, int place, unsigned slot) {
    return place >= 0 && (unsigned)place < f->place_count && slot < 8 && (f->places[place].locked >> slot & 1);
}

void farm_lock_slot(farm *f, int place, unsigned slot, bool locked) {
    if (place < 0 || (unsigned)place >= f->place_count || slot >= 8) return;
    if (locked) f->places[place].locked |= (uint8_t)(1u << slot);
    else f->places[place].locked &= (uint8_t)~(1u << slot);
}

float autoassign_place_value(const farm *f, const farmdata *fd, int place) {
    if (place < 0 || (unsigned)place >= f->place_count || !f->places[place].owned) return 0.0f;
    const fd_place *pd = &fd->places[place];
    int choice = f->places[place].choice;
    if (choice < 0) return 0.0f;
    if (pd->kind == PLACE_FIELD) {
        float v = (float)fd->res[choice].price;
        return material_missing(f, fd, choice) ? v * AUTOASSIGN_NEED_MULT : v;
    }
    if (pd->kind != PLACE_LAB) return 0.0f;
    const fd_recipe *r = &fd->recipes[choice];
    if (fd->res[r->product].cat == RES_POKEMON || r->hours <= 0.0f) return 0.0f;
    if (!f->places[place].batch && !has_batch(f, r)) return 0.0f; // nessuna partita avviata o possibile
    float gross = (float)fd->res[r->product].price * (float)r->qty, net = gross;
    for (unsigned i = 0; i < r->n_in; i++) net -= (float)fd->res[r->in[i].res].price * (float)r->in[i].qty;
    // Per un materiale che manca conta quanto vale, non quanto ci si guadagna rivendendolo.
    if (material_missing(f, fd, r->product)) return gross * AUTOASSIGN_NEED_MULT / r->hours;
    return net > 0.0f ? net / r->hours : 0.0f;
}

static bool candidate(const farm_mon *m) {
    return m->place < 0 && !farm_mon_is_egg(m) && !farm_mon_is_away(m) && !(m->flags & FARM_MON_FAVORITE);
}

// Primo posto libero e senza lucchetto del luogo, oltre a quelli gia' presi nel piano.
static int free_slot(const farm *f, const farmdata *fd, int place, const uint8_t *taken) {
    unsigned n = farm_place_slots(f, fd, place);
    for (unsigned s = 0; s < n && s < 8; s++)
        if (!farm_slot_locked(f, place, s) && farm_slot_mon(f, place, s) < 0 && !(taken[place] >> s & 1)) return (int)s;
    return -1;
}

unsigned autoassign_plan(farm *f, const farmdata *fd, const gamedata *gd, int64_t now, autoassign_move *out,
                         unsigned max, float *gain) {
    if (gain) *gain = 0.0f;
    unsigned np = f->place_count, nm = f->mon_count;
    float *val = calloc((size_t)nm * np + 1, sizeof(float));
    float *unit = calloc(np + 1, sizeof(float));
    uint8_t *taken = calloc(np + 1, 1);
    bool *used = calloc(nm + 1, sizeof(bool));
    unsigned n = 0;
    if (!val || !unit || !taken || !used) goto done;
    for (unsigned p = 0; p < np; p++) unit[p] = autoassign_place_value(f, fd, (int)p);
    // Valore di ogni Pokemon libero in ogni luogo: lo si mette nel primo posto libero e
    // si misura la resa con la formula della simulazione (squadra e compagni compresi).
    for (unsigned i = 0; i < nm; i++) {
        farm_mon *m = &f->mons[i];
        if (!candidate(m)) continue;
        for (unsigned p = 0; p < np; p++) {
            if (unit[p] <= 0.0f) continue;
            int s = free_slot(f, fd, (int)p, taken);
            if (s < 0) continue;
            m->place = (int16_t)p;
            m->slot = (uint8_t)s;
            val[(size_t)i * np + p] = sim_mon_rate(f, fd, gd, i, now) * unit[p];
            m->place = -1;
            m->slot = 0;
        }
    }
    // Il migliore fra tutte le coppie, finche' ci sono posti e Pokemon.
    while (n < max) {
        float best = 0.0f;
        int bi = -1, bp = -1;
        for (unsigned i = 0; i < nm; i++) {
            if (used[i] || !candidate(&f->mons[i])) continue;
            for (unsigned p = 0; p < np; p++) {
                float v = val[(size_t)i * np + p];
                if (v > best && free_slot(f, fd, (int)p, taken) >= 0) best = v, bi = (int)i, bp = (int)p;
            }
        }
        if (bi < 0) break;
        int s = free_slot(f, fd, bp, taken);
        taken[bp] |= (uint8_t)(1u << s);
        used[bi] = true;
        out[n++] = (autoassign_move){f->mons[bi].id, (int16_t)bp, (uint8_t)s, best};
        if (gain) *gain += best;
    }
done:
    free(val);
    free(unit);
    free(taken);
    free(used);
    return n;
}

unsigned autoassign_apply(farm *f, const farmdata *fd, const autoassign_move *moves, unsigned n) {
    unsigned done = 0;
    for (unsigned k = 0; k < n; k++) {
        int i = farm_mon_find(f, moves[k].mon);
        if (i < 0 || !candidate(&f->mons[i]) || farm_slot_locked(f, moves[k].place, moves[k].slot)) continue;
        if (farm_assign(f, fd, (unsigned)i, moves[k].place, moves[k].slot) == ASSIGN_OK) done++;
    }
    return done;
}
