#include "stats.h"

#include <string.h>

#include "diary.h"
#include "festival.h"
#include "guide.h"
#include "mail.h"

static int32_t day_of(int64_t t) { return (int32_t)(t >= 0 ? t / SIM_MINUTES_PER_DAY : (t - SIM_MINUTES_PER_DAY + 1) / SIM_MINUTES_PER_DAY); }

farm_day *stats_day(farm *f, int64_t t) {
    farm_stats *s = &f->stats;
    int32_t day = day_of(t);
    farm_day *h = &s->days[s->head];
    if (h->day == day) return h;
    if (h->day && day < h->day) return h; // il tempo non torna indietro: va sull'ultimo giorno
    if (!h->day || day - h->day >= FARM_STATS_DAYS) {
        memset(s->days, 0, sizeof(s->days));
        s->head = 0;
        s->days[0].day = day;
        return &s->days[0];
    }
    for (int32_t d = h->day + 1; d <= day; d++) {
        s->head = (s->head + 1) % FARM_STATS_DAYS;
        memset(&s->days[s->head], 0, sizeof(farm_day));
        s->days[s->head].day = d;
    }
    return &s->days[s->head];
}

const farm_day *stats_day_get(const farm *f, int64_t t, unsigned days_ago) {
    int32_t want = day_of(t) - (int32_t)days_ago;
    for (unsigned k = 0; k < FARM_STATS_DAYS; k++)
        if (f->stats.days[k].day && f->stats.days[k].day == want) return &f->stats.days[k];
    return NULL;
}

static uint32_t add32(uint32_t a, uint64_t b) { return a + b > UINT32_MAX ? UINT32_MAX : (uint32_t)(a + b); }

void stats_income(farm *f, farm_income src, uint64_t money, int64_t t) {
    if (src >= INCOME_COUNT || !money) return;
    farm_day *d = stats_day(f, t);
    d->income[src] = add32(d->income[src], money);
    f->stats.income[src] += money;
}

void stats_move_income(farm *f, farm_income from, farm_income to, uint64_t money, int64_t t) {
    if (from >= INCOME_COUNT || to >= INCOME_COUNT || !money) return;
    farm_day *d = stats_day(f, t);
    uint64_t m = money < d->income[from] ? money : d->income[from];
    d->income[from] -= (uint32_t)m;
    d->income[to] = add32(d->income[to], m);
    m = money < f->stats.income[from] ? money : f->stats.income[from];
    f->stats.income[from] -= m;
    f->stats.income[to] += m;
}

void stats_produced(farm *f, const farmdata *fd, int res, uint32_t qty, int64_t t) {
    if (res < 0 || res >= FARM_STATS_RES || !qty) return;
    fest_kind fk = festival_at(t);
    if (fk != FEST_NONE && festival_product(fd, fk, res)) f->stats.festival[fk] += qty;
    farm_day *d = stats_day(f, t);
    d->produced[res] = add32(d->produced[res], qty);
    f->stats.produced[res] += qty;
    tasks_note(f, TASK_PRODUCE, res, qty, t);
}

void stats_coins(farm *f, int coins, int64_t t) {
    if (!coins) return;
    farm_day *d = stats_day(f, t);
    if (coins > 0) {
        d->coins_bought = (uint16_t)(d->coins_bought + coins > 0xFFFF ? 0xFFFF : d->coins_bought + coins);
        f->stats.coins_bought += (uint32_t)coins;
    } else {
        d->coins_sold = (uint16_t)(d->coins_sold - coins > 0xFFFF ? 0xFFFF : d->coins_sold - coins);
        f->stats.coins_sold += (uint32_t)-coins;
    }
}

void stats_work(farm *f, int place, int64_t t) {
    if (place < 0 || place >= FD_MAX_PLACES) return;
    farm_day *d = stats_day(f, t);
    d->work_min[place]++;
    f->stats.work_min++;
}

void stats_add_report(farm *f, const sim_report *rep) {
    farm_stats *s = &f->stats;
    s->stars3 += rep->stars[1];
    s->batches += rep->batches;
    s->hatched += rep->hatched;
    s->fossils += rep->fossils;
    s->trips += rep->trips;
    s->rescues += rep->rescues;
    s->levelups += rep->levelups;
}

uint64_t stats_income_total(const farm *f) {
    uint64_t n = 0;
    for (unsigned k = 0; k < INCOME_COUNT; k++) n += f->stats.income[k];
    return n;
}

// --- Registro dei mestieri ---------------------------------------------------------------

int registry_find(const farm *f, unsigned species) {
    for (unsigned k = 0; k < f->registry_count; k++)
        if (f->registry[k].species == species) return (int)k;
    return -1;
}

int registry_index(farm *f, unsigned species) {
    int k = registry_find(f, species);
    if (k >= 0 || !species || f->registry_count >= FARM_REGISTRY_MAX) return k;
    k = (int)f->registry_count++;
    memset(&f->registry[k], 0, sizeof(f->registry[k]));
    f->registry[k].species = (uint16_t)species;
    f->registry[k].best_place = -1;
    return k;
}

void registry_work(farm *f, int k, unsigned level, int place) {
    if (k < 0 || (unsigned)k >= f->registry_count) return;
    farm_registry *r = &f->registry[k];
    r->minutes++;
    if (level > r->best_level) {
        r->best_level = (uint8_t)level;
        r->best_place = (int16_t)place;
    }
}

// --- Pokemon del mese --------------------------------------------------------------------

int stats_main_place(const farm *f, const farm_mon *m) {
    int best = -1;
    uint32_t pts = 0;
    for (unsigned k = 0; k < f->job_count; k++) {
        const farm_job *j = &f->jobs[k];
        if (j->pid != m->pid || j->otid != m->otid || j->place < 0) continue;
        if (j->points > pts) pts = j->points, best = j->place;
    }
    return best;
}

void stats_minute(farm *f, const farmdata *fd, int64_t t, sim_report *rep) {
    (void)rep;
    if (t % 60 == 0) {
        guide_check(f, fd, t); // guida e obiettivi a ogni ora piena
        diary_check(f, fd, t);
    }
    if (t % SIM_MINUTES_PER_DAY) return;
    sim_date d;
    sim_date_from_minutes(t, &d);
    if (d.day != 1) return;
    int win = -1;
    for (unsigned i = 0; i < f->mon_count; i++) {
        const farm_mon *m = &f->mons[i];
        if (farm_mon_is_egg(m) || m->month_value <= 0.0f) continue;
        if (win < 0 || m->month_value > f->mons[win].month_value) win = (int)i;
    }
    if (win >= 0) {
        farm_mon *m = &f->mons[win];
        int month = d.year * 12 + d.month - 2; // il mese passato
        int place = stats_main_place(f, m);
        if (f->plaque_count >= FARM_PLAQUES) {
            memmove(&f->plaques[0], &f->plaques[1], (FARM_PLAQUES - 1) * sizeof(farm_plaque));
            f->plaque_count--;
        }
        f->plaques[f->plaque_count++] = (farm_plaque){m->pid, m->otid, m->species, month, (int16_t)place,
                                                      (uint32_t)m->month_value};
        int k = registry_index(f, m->species);
        if (k >= 0 && f->registry[k].plaques < 0xFFFF) f->registry[k].plaques++;
        if (place >= 0) {
            unsigned lvl = farm_job_level(farm_job_points(f, m->pid, m->otid, place));
            if (lvl < FARM_JOB_MAX) {
                int j = farm_job_index(f, m->pid, m->otid, place, true);
                if (j >= 0) f->jobs[j].points = farm_job_points_for(lvl + 1);
            }
        }
        farm_mail x = {.kind = MAIL_MONTH_MON, .client = -1, .param = (uint8_t)(month % 12 + 1), .time = t, .res = -1,
                       .species = m->species, .pid = m->pid};
        mail_post(f, &x);
    }
    for (unsigned i = 0; i < f->mon_count; i++) f->mons[i].month_value = 0.0f;
}
