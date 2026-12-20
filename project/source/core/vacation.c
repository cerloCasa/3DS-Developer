// vacation.c - modalita' vacanza (vedi vacation.h).
#include "vacation.h"

#include "sim.h"

#define DAY ((int64_t)SIM_MINUTES_PER_DAY)

bool vacation_active(const farm *f) { return f->vacation.start != 0; }

int64_t vacation_next(const farm *f) {
    return f->vacation.last ? f->vacation.last + (int64_t)FARM_VACATION_DAYS * DAY : 0;
}

vacation_result vacation_start(farm *f, unsigned days) {
    if (!days || days > FARM_VACATION_DAYS) return VAC_ARGS;
    if (vacation_active(f)) return VAC_ACTIVE;
    if (f->vacation.last && f->last_seen < vacation_next(f)) return VAC_TOO_SOON;
    f->vacation.start = f->last_seen;
    f->vacation.until = f->last_seen + (int64_t)days * DAY;
    f->vacation.last = f->last_seen;
    return VAC_OK;
}

static void shift(int64_t *v, int64_t d) {
    if (*v) *v += d;
}

void farm_shift_time(farm *f, int64_t d) {
    if (!d) return;
    f->last_seen += d;
    for (unsigned i = 0; i < f->mon_count; i++) {
        farm_mon *m = &f->mons[i];
        shift(&m->mood_since, d);
        shift(&m->cold_until, d);
        shift(&m->last_cold, d);
        shift(&m->loan_until, d);
    }
    for (unsigned p = 0; p < f->place_count; p++) {
        farm_place *fp = &f->places[p];
        shift(&fp->boost_until, d);
        shift(&fp->rare_until, d);
        shift(&fp->repel_until, d);
        shift(&fp->kit_until, d);
    }
    for (unsigned k = 0; k < f->pair_count; k++) shift(&f->pairs[k].last_together, d);
    for (unsigned k = 0; k < FARM_DAYCARE_MAX; k++) shift(&f->daycare[k].next_egg, d);
    for (unsigned k = 0; k < FARM_TRIPS; k++)
        if (f->trips[k].kind) shift(&f->trips[k].start, d), shift(&f->trips[k].end, d);
    for (unsigned k = 0; k < FARM_GIFTS; k++)
        if (f->gifts[k].kind) shift(&f->gifts[k].expires, d);
    for (unsigned k = 0; k < FARM_ORDER_SLOTS; k++)
        if (f->orders[k].kind) shift(&f->orders[k].posted, d), shift(&f->orders[k].expires, d);
    shift(&f->next_order, d);
    for (unsigned k = 0; k < FD_MAX_LEVEL; k++) shift(&f->sv.gym_fed[k], d);
    for (unsigned k = 0; k < FARM_SHIPS; k++)
        if (f->sv.ships[k].res >= 0) shift(&f->sv.ships[k].start, d), shift(&f->sv.ships[k].end, d);
    // Contratto: settimane intere (le consegne sono legate alla settimana).
    if (f->contract.week) f->contract.week += (int32_t)(d / (7 * DAY));
}

static void finish(farm *f, int64_t at) {
    if (at < f->vacation.start) at = f->vacation.start;
    if (at > f->vacation.until) at = f->vacation.until;
    farm_shift_time(f, at - f->vacation.start);
    for (unsigned i = 0; i < f->mon_count; i++) f->mons[i].energy = FARM_ENERGY_MAX;
    f->vacation.start = f->vacation.until = 0;
}

vacation_result vacation_end(farm *f, int64_t now) {
    if (!vacation_active(f)) return VAC_NONE;
    finish(f, now);
    return VAC_OK;
}

bool vacation_resolve(farm *f, int64_t now) {
    if (!vacation_active(f)) return true;
    if (now < f->vacation.until) return false;
    finish(f, f->vacation.until);
    return true;
}
