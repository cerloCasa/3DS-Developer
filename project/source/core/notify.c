// notify.c - notifiche precalcolate (vedi notify.h).
#include "notify.h"

#include <stdlib.h>
#include <string.h>

#include "orders.h"
#include "sim.h"

static bool field_full(const farm *f, const farmdata *fd, int p) {
    return farm_stock_total(&f->places[p].deposit) >= farm_capacity(f, fd, p);
}

static bool field_working(const farm *f, int p) {
    for (unsigned i = 0; i < f->mon_count; i++)
        if (f->mons[i].place == p && !farm_mon_is_away(&f->mons[i]) && !farm_mon_is_egg(&f->mons[i])) return true;
    return false;
}

static int special_client(const farmdata *fd) {
    for (unsigned c = 0; c < fd->client_count; c++)
        if (fd->clients[c].special) return (int)c;
    return -1;
}

int64_t notify_special_client(const farm *f, const farmdata *fd, int64_t now) {
    int sc = special_client(fd);
    if (sc < 0 || f->reputation < fd->clients[sc].reputation) return -1;
    sim_date d;
    sim_date_from_minutes(now, &d);
    int64_t midnight = now - (now % 1440);
    for (int m = 0; m < 2; m++) {
        int year = d.year + (d.month + m - 1) / 12, month = (d.month + m - 1) % 12 + 1;
        if (f->legend_month == year * 12 + (month - 1)) continue;
        unsigned day = orders_legend_day(year, month);
        int64_t t;
        if (m == 0) {
            t = midnight + (int64_t)((int)day - d.day) * 1440 + 9 * 60;
            if (t <= now) { // giorno gia' passato: arriva domani alle 9 (o oggi, se non sono ancora le 9)
                t = midnight + 9 * 60;
                if (t <= now) t += 1440;
                sim_date nd;
                sim_date_from_minutes(t, &nd);
                if (nd.month != d.month) continue;
            }
        } else {
            int dim = 0; // giorni rimasti nel mese corrente
            sim_date x = d;
            int64_t probe = midnight;
            while (x.month == d.month) {
                probe += 1440;
                dim++;
                sim_date_from_minutes(probe, &x);
            }
            t = midnight + (int64_t)(dim + (int)day - 1) * 1440 + 9 * 60;
        }
        return t;
    }
    return -1;
}

static void sort_items(notify_item *v, unsigned n) {
    for (unsigned i = 1; i < n; i++)
        for (unsigned j = i; j > 0 && v[j].t < v[j - 1].t; j--) {
            notify_item x = v[j];
            v[j] = v[j - 1];
            v[j - 1] = x;
        }
}

unsigned notify_plan(const farm *f, const farmdata *fd, const gamedata *gd, int64_t now, notify_item *out,
                     unsigned max) {
    unsigned n = 0;
    bool pending[FD_MAX_PLACES] = {0};
    unsigned left = 0;
    for (unsigned p = 0; p < f->place_count && p < FD_MAX_PLACES; p++) {
        if (!f->places[p].owned || fd->places[p].kind != PLACE_FIELD || !field_working(f, (int)p)) continue;
        if (field_full(f, fd, (int)p)) {
            if (n < max) out[n++] = (notify_item){NOTIFY_DEPOSIT_FULL, (int16_t)p, now};
            continue;
        }
        pending[p] = true;
        left++;
    }
    if (left) {
        farm *copy = farm_clone(f, fd);
        if (copy) {
            sim_report rep;
            for (unsigned h = 1; h <= NOTIFY_HOURS && left; h++) {
                int64_t t = now + (int64_t)h * 60;
                memset(&rep, 0, sizeof(rep));
                sim_advance(copy, fd, gd, t, &rep);
                for (unsigned p = 0; p < copy->place_count && p < FD_MAX_PLACES; p++) {
                    if (!pending[p] || !field_full(copy, fd, (int)p)) continue;
                    pending[p] = false;
                    left--;
                    if (n < max) out[n++] = (notify_item){NOTIFY_DEPOSIT_FULL, (int16_t)p, t};
                }
            }
            farm_free(copy);
            free(copy);
        }
    }
    int64_t sc = notify_special_client(f, fd, now);
    if (sc >= 0 && n < max) out[n++] = (notify_item){NOTIFY_SPECIAL_CLIENT, -1, sc};
    sort_items(out, n);
    return n;
}
