// lists.c - filtri, ricerca e ordinamenti delle liste (vedi lists.h).
#include "lists.h"

#include <stdlib.h>
#include <string.h>

#include "market.h"
#include "orders.h"
#include "sim.h"
#include "town.h"

// --- Pokemon ------------------------------------------------------------------------------

void monlist_filter_none(monlist_filter *flt) {
    memset(flt, 0, sizeof(*flt));
    flt->job_place = -1;
    flt->boredom_max = 255;
}

bool monlist_match(const farm *f, const farmdata *fd, const gamedata *gd, const monlist_filter *flt, unsigned mon,
                   int64_t now) {
    (void)fd;
    if (mon >= f->mon_count) return false;
    const farm_mon *m = &f->mons[mon];
    if (flt->no_eggs && farm_mon_is_egg(m)) return false;
    if (flt->only_free && (m->place >= 0 || farm_mon_is_away(m))) return false;
    if (flt->types) {
        const gd_species *sp = gd ? gd_species_get(gd, m->species) : NULL;
        uint32_t t = sp ? (1u << (sp->types[0] & 31)) | (1u << (sp->types[1] & 31)) : 0;
        if (!(t & flt->types)) return false;
    }
    if (flt->traits && (farm_traits(m->pid) & flt->traits) != flt->traits) return false;
    if (flt->job_place >= 0 && farm_job_level(farm_job_points(f, m->pid, m->otid, flt->job_place)) < flt->job_min)
        return false;
    unsigned e = (unsigned)(m->energy + 0.5f), emax = flt->energy_max ? flt->energy_max : 100;
    if (e < flt->energy_min || e > emax) return false;
    if (flt->boredom_max != 255 && farm_mon_boredom(m, now) > flt->boredom_max) return false;
    return true;
}

typedef struct {
    uint16_t idx;
    float key;      // piu' alto = piu' in alto
    bool fav;
} mon_key;

static int cmp_mon(const void *a, const void *b) {
    const mon_key *x = a, *y = b;
    if (x->fav != y->fav) return x->fav ? -1 : 1;
    if (x->key != y->key) return x->key > y->key ? -1 : 1;
    return x->idx < y->idx ? -1 : x->idx > y->idx;
}

float monlist_rate_in(farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int place, int64_t now) {
    if (mon >= f->mon_count || place < 0 || (unsigned)place >= f->place_count) return 0;
    farm_mon *m = &f->mons[mon];
    if (m->place == place) return sim_mon_rate(f, fd, gd, mon, now);
    // Resa se lavorasse nel luogo, nel primo posto (come durante il trascinamento).
    int16_t op = m->place;
    uint8_t os = m->slot;
    int8_t trip = m->trip;
    m->place = (int16_t)place;
    m->slot = 0;
    m->trip = -1;
    float r = sim_mon_rate(f, fd, gd, mon, now);
    m->place = op;
    m->slot = os;
    m->trip = trip;
    return r;
}

unsigned monlist_build(farm *f, const farmdata *fd, const gamedata *gd, const monlist_filter *flt, monlist_sort sort,
                       int place, bool favorites_first, int64_t now, uint16_t *out, unsigned max) {
    mon_key *v = calloc(f->mon_count + 1, sizeof(*v));
    if (!v) return 0;
    unsigned n = 0;
    for (unsigned i = 0; i < f->mon_count; i++) {
        if (!monlist_match(f, fd, gd, flt, i, now)) continue;
        farm_mon *m = &f->mons[i];
        float key = 0.0f;
        switch (sort) {
        case MON_SORT_RATE:
            if (!farm_mon_is_egg(m)) key = monlist_rate_in(f, fd, gd, i, place, now);
            break;
        case MON_SORT_LEVEL: key = (float)m->level; break;
        case MON_SORT_JOB:
            key = place >= 0 ? (float)farm_job_points(f, m->pid, m->otid, place) : 0.0f;
            break;
        case MON_SORT_ENERGY: key = m->energy; break;
        case MON_SORT_MOOD: key = -(float)farm_mon_boredom(m, now); break;
        default: key = 0.0f; break;
        }
        v[n++] = (mon_key){(uint16_t)i, key, favorites_first && (m->flags & FARM_MON_FAVORITE)};
    }
    qsort(v, n, sizeof(*v), cmp_mon);
    if (n > max) n = max;
    for (unsigned k = 0; k < n; k++) out[k] = v[k].idx;
    free(v);
    return n;
}

// --- Magazzino ----------------------------------------------------------------------------

uint32_t stock_needed(const farm *f, const farmdata *fd, int res, int64_t now, uint8_t *why) {
    uint8_t w = 0;
    uint32_t n = 0;
    for (unsigned k = 0; k < FARM_ORDER_SLOTS; k++) {
        const farm_order *o = &f->orders[k];
        if (!o->kind || now >= o->expires) continue;
        for (unsigned j = 0; j < o->n && j < FARM_ORDER_ITEMS; j++)
            if (o->res[j] == res) n += o->qty[j], w |= NEED_ORDER;
    }
    const farm_contract *c = &f->contract;
    if (c->active && c->res == res) {
        int32_t idx = orders_week(now) - c->week;
        if (idx >= 0 && idx == (int32_t)c->delivered) n += c->qty, w |= NEED_CONTRACT;
    }
    int wk = town_current_work(f, fd);
    if (wk >= 0) {
        const fd_work *wd = &fd->works[wk];
        for (unsigned j = 0; j < wd->n; j++) {
            if (wd->res[j] != res) continue;
            uint32_t given = f->town.work == wk && j < FARM_WORK_NEEDS ? f->town.given[j] : 0;
            if (given < wd->qty[j]) n += wd->qty[j] - given, w |= NEED_WORK;
        }
    }
    if (why) *why = w;
    return n;
}

static bool recipe_uses(const farmdata *fd, int recipe, int res) {
    if (recipe < 0 || (unsigned)recipe >= fd->recipe_count) return false;
    const fd_recipe *r = &fd->recipes[recipe];
    for (unsigned i = 0; i < r->n_in; i++)
        if (r->in[i].res == res) return true;
    return false;
}

bool stock_in_use(const farm *f, const farmdata *fd, int res) {
    for (unsigned p = 0; p < f->place_count; p++) {
        const farm_place *fp = &f->places[p];
        if (!fp->owned || fd->places[p].kind != PLACE_LAB) continue;
        if (recipe_uses(fd, fp->choice, res)) return true;
        for (unsigned q = 0; q < FARM_LAB_QUEUE; q++)
            if (recipe_uses(fd, fp->queue[q], res)) return true;
    }
    return false;
}

bool stock_idle(const farm *f, const farmdata *fd, int res, int64_t now) {
    return farm_stock_count(&f->stock, res) > 0 && !stock_in_use(f, fd, res) && !stock_needed(f, fd, res, now, NULL);
}

static fd_lang SORT_LANG;
static const farmdata *SORT_FD;
static stock_sort SORT_BY;

static int use_rank(const stock_entry *e) { return e->why ? 0 : e->in_use ? 1 : e->idle ? 3 : 2; }

static int cmp_stock(const void *a, const void *b) {
    const stock_entry *x = a, *y = b;
    switch (SORT_BY) {
    case STOCK_SORT_VALUE:
        if (x->value != y->value) return x->value > y->value ? -1 : 1;
        break;
    case STOCK_SORT_QTY:
        if (x->qty != y->qty) return x->qty > y->qty ? -1 : 1;
        break;
    case STOCK_SORT_TREND:
        if (x->trend != y->trend) return x->trend > y->trend ? -1 : 1;
        break;
    case STOCK_SORT_USE: {
        int rx = use_rank(x), ry = use_rank(y);
        if (rx != ry) return rx - ry;
        if (SORT_FD->res[x->res].cat != SORT_FD->res[y->res].cat)
            return (int)SORT_FD->res[x->res].cat - (int)SORT_FD->res[y->res].cat;
        break;
    }
    default: break;
    }
    int c = strcmp(SORT_FD->res[x->res].name[SORT_LANG], SORT_FD->res[y->res].name[SORT_LANG]);
    return c ? c : x->res - y->res;
}

unsigned stock_list(const farm *f, const farmdata *fd, int64_t now, uint32_t cats, stock_sort sort, fd_lang lang,
                    stock_entry *out, unsigned max) {
    sim_date d;
    sim_date_from_minutes(now, &d);
    unsigned n = 0;
    for (unsigned r = 0; r < fd->res_count && n < max; r++) {
        uint32_t qty = farm_stock_count(&f->stock, (int)r);
        if (!qty || (cats && !(cats >> fd->res[r].cat & 1))) continue;
        stock_entry *e = &out[n++];
        memset(e, 0, sizeof(*e));
        e->res = (int16_t)r;
        e->qty = qty;
        uint32_t price = market_price(fd, (int)r, 1, &d);
        e->value = (uint64_t)price * qty;
        e->trend = fd->res[r].price && price ? (float)price / (float)fd->res[r].price : 0.0f;
        e->need = stock_needed(f, fd, (int)r, now, &e->why);
        e->missing = e->need > qty ? e->need - qty : 0;
        e->in_use = stock_in_use(f, fd, (int)r);
        e->idle = !e->in_use && !e->need;
    }
    SORT_LANG = lang < LANG_COUNT ? lang : LANG_IT;
    SORT_FD = fd;
    SORT_BY = sort;
    qsort(out, n, sizeof(*out), cmp_stock);
    return n;
}
