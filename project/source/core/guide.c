#include "guide.h"

#include <string.h>

#include "orders.h"
#include "sim.h"
#include "stats.h"

// --- Guida ------------------------------------------------------------------------------

bool guide_done(const farm *f, const farmdata *fd) { return f->guide.skipped || f->guide.step >= fd->guide_count; }

void guide_event(farm *f, uint32_t ev) { f->guide.events |= ev; }

void guide_skip(farm *f) { f->guide.skipped = true; }

bool guide_step_ok(const farm *f, const farmdata *fd, unsigned k) {
    if (k >= fd->guide_count) return false;
    const fd_guide_step *g = &fd->guide[k];
    switch ((fd_guide_cond)g->cond) {
    case GUIDE_ASSIGN:
        for (unsigned i = 0; i < f->mon_count; i++) {
            const farm_mon *m = &f->mons[i];
            if (m->place == g->param && !farm_mon_is_guard(m) && !farm_mon_is_egg(m)) return true;
        }
        return false;
    case GUIDE_COLLECT: return (f->guide.events & GUIDE_EV_COLLECT) != 0;
    case GUIDE_SELL: return f->stats.income[INCOME_MARKET] + f->stats.income[INCOME_STALL] > 0;
    case GUIDE_FEED: return (f->guide.events & GUIDE_EV_FEED) != 0;
    case GUIDE_BUY: return g->param >= 0 && (unsigned)g->param < f->place_count && f->places[g->param].owned;
    case GUIDE_PRODUCE: return g->param >= 0 && g->param < FARM_STATS_RES && f->stats.produced[g->param] >= g->qty;
    case GUIDE_ORDER: return f->orders_done >= g->qty;
    case GUIDE_HIRE: return (f->guide.events & GUIDE_EV_HIRE) != 0;
    case GUIDE_BANK:
        if (f->guide.events & GUIDE_EV_BANK) return true;
        for (unsigned i = 0; i < f->mon_count; i++)
            if (f->mons[i].origin == MON_BANK) return true;
        return false;
    case GUIDE_LEVEL:
        return g->param >= 0 && (unsigned)g->param < f->place_count && f->places[g->param].owned &&
               f->places[g->param].level >= g->qty;
    default: return false;
    }
}

unsigned guide_check(farm *f, const farmdata *fd, int64_t t) {
    unsigned n = 0;
    while (!guide_done(f, fd) && guide_step_ok(f, fd, f->guide.step)) {
        uint32_t money = fd->guide[f->guide.step].money;
        f->money += money;
        stats_income(f, INCOME_OTHER, money, t);
        f->guide.step++;
        n++;
    }
    return n;
}

// --- Incarichi del giorno ------------------------------------------------------------------

#define SALT_TASKS 0x5441534Bu // "TASK"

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

static int32_t day_of(int64_t t) {
    return (int32_t)(t >= 0 ? t / SIM_MINUTES_PER_DAY : (t - SIM_MINUTES_PER_DAY + 1) / SIM_MINUTES_PER_DAY);
}

bool tasks_refresh(farm *f, const farmdata *fd, int64_t now) {
    int32_t day = day_of(now);
    if (f->tasks.day == day) return false;
    sim_date d;
    sim_date_from_minutes(now, &d);
    uint32_t s = sim_day_seed(d.year, d.month, d.day, SALT_TASKS);
    farm_tasks *k = &f->tasks;
    uint32_t total = k->done_total;
    memset(k, 0, sizeof(*k));
    k->day = day;
    k->done_total = total;
    k->bonus_res = -1;

    // Candidati: prodotti che la fattoria sa fare e campi comprati.
    int16_t prod[256], fields[FD_MAX_PLACES];
    unsigned np = 0, nf = 0;
    for (unsigned r = 0; r < fd->res_count && np < 256; r++)
        if (orders_can_make(f, fd, (int)r)) prod[np++] = (int16_t)r;
    for (unsigned p = 0; p < f->place_count && nf < FD_MAX_PLACES; p++)
        if (f->places[p].owned && fd->places[p].kind == PLACE_FIELD) fields[nf++] = (int16_t)p;
    bool open = false;
    for (unsigned c = 0; c < fd->client_count && !open; c++) open = orders_client_open(f, fd, (int)c);
    uint8_t kinds[TASK_KIND_COUNT];
    unsigned nk = 0;
    for (unsigned t = 0; t < TASK_KIND_COUNT; t++) {
        if (t == TASK_PRODUCE && !np) continue;
        if (t == TASK_COLLECT && !nf) continue;
        if (t == TASK_ORDER && !open) continue;
        kinds[nk++] = (uint8_t)t;
    }
    unsigned rep = f->reputation;
    for (unsigned j = 0; j < FARM_TASKS && nk; j++) {
        unsigned pick = next(&s) % nk;
        farm_task *x = &k->t[j];
        x->kind = kinds[pick];
        kinds[pick] = kinds[--nk];
        x->param = -1;
        switch ((farm_task_kind)x->kind) {
        case TASK_PRODUCE:
            x->param = prod[next(&s) % np];
            x->target = (uint16_t)(fd->res[x->param].cat == RES_RAW ? 20 + next(&s) % 21 : 2 + next(&s) % 4);
            break;
        case TASK_SELL: x->target = (uint16_t)(10 + next(&s) % 21); break;
        case TASK_COLLECT:
            x->param = fields[next(&s) % nf];
            x->target = 1;
            break;
        case TASK_FEED: x->target = (uint16_t)(1 + next(&s) % 3); break;
        default: x->target = 1; break;
        }
        x->money = 150 + 50 * rep + next(&s) % 101;
    }
    static const char *const BONUS[] = {"concime", "batteria", "esca", "semi", "repellente", "kit"};
    k->bonus_money = 500 + 100 * rep;
    k->bonus_res = (int16_t)fd_res_find(fd, BONUS[next(&s) % (sizeof(BONUS) / sizeof(BONUS[0]))]);
    return true;
}

unsigned tasks_done_today(const farm *f) {
    unsigned n = 0;
    for (unsigned j = 0; j < FARM_TASKS; j++) n += f->tasks.t[j].done;
    return n;
}

void tasks_note(farm *f, farm_task_kind kind, int param, uint32_t qty, int64_t t) {
    farm_tasks *k = &f->tasks;
    if (!k->day || k->day != day_of(t) || !qty) return;
    bool any = false;
    for (unsigned j = 0; j < FARM_TASKS; j++) {
        farm_task *x = &k->t[j];
        if (x->done || !x->target || x->kind != kind || (x->param >= 0 && x->param != param)) continue;
        uint32_t p = x->progress + qty;
        x->progress = (uint16_t)(p > x->target ? x->target : p);
        if (x->progress < x->target) continue;
        x->done = true;
        f->money += x->money;
        stats_income(f, INCOME_OTHER, x->money, t);
        k->done_total++;
        any = true;
    }
    if (any && !k->bonus && tasks_done_today(f) == FARM_TASKS) {
        k->bonus = true;
        f->money += k->bonus_money;
        stats_income(f, INCOME_OTHER, k->bonus_money, t);
        if (k->bonus_res >= 0) farm_stock_add(&f->stock, k->bonus_res, 1, 1);
    }
}
