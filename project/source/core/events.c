// events.c - registro degli eventi (vedi events.h).
#include "events.h"

#include "gazette.h"

void events_add(farm *f, const farm_event *e) {
    farm_events *l = &f->events;
    l->head = l->n ? (l->head + 1) % FARM_EVENTS : 0;
    l->v[l->head] = *e;
    if (l->n < FARM_EVENTS) l->n++;
}

const farm_event *events_get(const farm *f, unsigned k) {
    const farm_events *l = &f->events;
    if (k >= l->n) return NULL;
    return &l->v[(l->head + FARM_EVENTS - k) % FARM_EVENTS];
}

unsigned events_recent(const farm *f, int64_t now) {
    unsigned n = 0;
    const farm_event *e;
    while ((e = events_get(f, n)) && now - e->t <= (int64_t)EVENTS_DAYS * SIM_MINUTES_PER_DAY) n++;
    return n;
}

void events_minute(farm *f, int64_t t) {
    if (t % SIM_MINUTES_PER_DAY != GAZETTE_HOUR * 60) return;
    farm_event e = {.t = t, .kind = EV_GAZETTE, .place = -1, .res = -1};
    events_add(f, &e);
}
