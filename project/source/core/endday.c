// endday.c - Fine giornata (vedi endday.h).
#include "endday.h"

#include <stdlib.h>
#include <string.h>

#include "lab.h"
#include "legacy.h"
#include "lists.h"
#include "market.h"

int eod_keep_index(const farm *f, int res) {
    for (unsigned k = 0; k < f->eod.surplus_n; k++)
        if (f->eod.surplus[k].res == res) return (int)k;
    return -1;
}

bool eod_set_keep(farm *f, const farmdata *fd, int res, uint32_t keep) {
    if (!market_sells(fd, res)) return false;
    int k = eod_keep_index(f, res);
    if (k < 0) {
        if (f->eod.surplus_n >= FARM_SURPLUS_MAX) return false;
        k = f->eod.surplus_n++;
    }
    f->eod.surplus[k] = (farm_surplus){(int16_t)res, keep};
    return true;
}

void eod_clear_keep(farm *f, int res) {
    int k = eod_keep_index(f, res);
    if (k < 0) return;
    memmove(&f->eod.surplus[k], &f->eod.surplus[k + 1], (f->eod.surplus_n - (unsigned)k - 1) * sizeof(farm_surplus));
    f->eod.surplus_n--;
}

static void add_line(eod_line *v, unsigned *n, int res, uint32_t qty, uint64_t money) {
    for (unsigned k = 0; k < *n; k++)
        if (v[k].res == res) {
            v[k].qty += qty;
            v[k].money += money;
            return;
        }
    if (*n < EOD_LINES) v[(*n)++] = (eod_line){(int16_t)res, qty, money};
}

// Ingredienti gia' impegnati dal laboratorio: la ricetta scelta (se la partita non e'
// ancora partita) e quelle in coda.
static uint32_t committed(const farm *f, const farmdata *fd, int place, int res) {
    const farm_place *fp = &f->places[place];
    uint32_t n = 0;
    int list[1 + FARM_LAB_QUEUE];
    unsigned c = 0;
    if (!fp->batch && fp->choice >= 0) list[c++] = fp->choice;
    for (unsigned q = 0; q < FARM_LAB_QUEUE; q++)
        if (fp->queue[q] >= 0) list[c++] = fp->queue[q];
    for (unsigned k = 0; k < c; k++) {
        const fd_recipe *r = &fd->recipes[list[k]];
        for (unsigned i = 0; i < r->n_in; i++)
            if (r->in[i].res == res) n += r->in[i].qty;
    }
    return n;
}

// Unita' gia' promesse a tutti i laboratori (partite da iniziare e code).
static uint32_t committed_all(const farm *f, const farmdata *fd, int res) {
    uint32_t n = 0;
    for (unsigned q = 0; q < f->place_count; q++)
        if (f->places[q].owned && fd->places[q].kind == PLACE_LAB) n += committed(f, fd, (int)q, res);
    return n;
}

static unsigned fill_queues(farm *f, const farmdata *fd) {
    unsigned added = 0;
    for (unsigned p = 0; p < f->place_count; p++) {
        farm_place *fp = &f->places[p];
        if (!fp->owned || fd->places[p].kind != PLACE_LAB || fp->choice < 0) continue;
        const fd_recipe *r = &fd->recipes[fp->choice];
        if (fd->res[r->product].cat == RES_POKEMON || legacy_is_charm(fd, r->product)) continue;
        for (;;) {
            bool ok = r->n_in > 0;
            // Contano anche gli altri laboratori, per non promettere due volte le stesse unita'.
            for (unsigned i = 0; i < r->n_in && ok; i++) {
                uint32_t busy = committed_all(f, fd, r->in[i].res);
                ok = farm_stock_count(&f->stock, r->in[i].res) >= busy + r->in[i].qty;
            }
            if (!ok || lab_queue_add(f, fd, (int)p, fp->choice) != LAB_OK) break;
            added++;
        }
    }
    return added;
}

// Cibo con il sapore preferito (il piu' economico); se manca, un cibo neutro, poi uno
// qualsiasi che non sia sgradito. Per le nature neutre va bene qualsiasi cibo.
static int liked_food(const farm *f, const farmdata *fd, const farm_mon *m) {
    fd_flavor like = farm_liked_flavor(m), hate = farm_disliked_flavor(m);
    for (int pass = 0; pass < 3; pass++) {
        int best = -1;
        for (unsigned r = 0; r < fd->res_count; r++) {
            const fd_res *x = &fd->res[r];
            if (x->cat != RES_FOOD || !farm_stock_count(&f->stock, (int)r)) continue;
            bool ok = like == FLAVOR_NONE || (pass == 0   ? x->flavor == like
                                              : pass == 1 ? x->flavor == FLAVOR_NEUTRAL
                                                          : hate == FLAVOR_NONE || x->flavor != hate);
            if (!ok) continue;
            if (best < 0 || x->price < fd->res[best].price) best = (int)r;
        }
        if (best >= 0) return best;
    }
    return -1;
}

unsigned eod_feed(farm *f, const farmdata *fd, eod_report *r) {
    unsigned fed = 0;
    for (unsigned i = 0; i < f->mon_count; i++) {
        farm_mon *m = &f->mons[i];
        if (farm_mon_is_egg(m) || farm_mon_is_away(m) || m->energy >= EOD_FEED_BELOW) continue;
        bool ate = false;
        for (unsigned k = 0; k < EOD_FEED_MAX && m->energy < EOD_FEED_UPTO; k++) {
            int food = liked_food(f, fd, m);
            if (food < 0 || farm_feed(f, fd, i, food) != ACT_OK) break;
            ate = true;
            if (r) add_line(r->food, &r->food_n, food, 1, 0);
        }
        fed += ate;
    }
    if (r) r->fed += fed;
    return fed;
}

void eod_run(farm *f, const farmdata *fd, const gamedata *gd, int64_t now, unsigned steps, eod_report *r) {
    (void)gd;
    eod_report dummy;
    if (!r) r = &dummy;
    memset(r, 0, sizeof(*r));
    if (steps & EOD_COLLECT) r->collected = farm_collect_all(f);
    if (steps & EOD_QUEUE) r->queued = fill_queues(f, fd);
    if (steps & EOD_SELL) {
        for (unsigned k = 0; k < f->eod.surplus_n; k++) {
            int res = f->eod.surplus[k].res;
            uint32_t have = farm_stock_count(&f->stock, res);
            uint32_t hold = f->eod.surplus[k].keep + stock_needed(f, fd, res, now, NULL) + committed_all(f, fd, res);
            if (have <= hold) continue;
            uint32_t qty = have - hold;
            for (unsigned s = 1; s <= 3 && qty; s++) {
                uint32_t n = farm_stock_count_stars(&f->stock, res, s);
                if (n > qty) n = qty;
                uint64_t got = 0;
                if (!n || market_sell(f, fd, res, s, n, now, &got) != MARKET_OK) continue;
                qty -= n;
                r->sold_units += n;
                r->money += got;
                add_line(r->sold, &r->sold_n, res, n, got);
            }
        }
    }
    if (steps & EOD_FEED) eod_feed(f, fd, r);
}

bool eod_preview(const farm *f, const farmdata *fd, const gamedata *gd, int64_t now, unsigned steps, eod_report *r) {
    farm *copy = farm_clone(f, fd);
    if (!copy) return false;
    eod_run(copy, fd, gd, now, steps, r);
    farm_free(copy);
    free(copy);
    return true;
}
