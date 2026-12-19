#include "festival.h"

#include <string.h>

typedef struct {
    int m1, d1, m2, d2;
    const char *name;
} fest_def;
static const fest_def FEST[FEST_COUNT] = {
    {3, 20, 4, 3, "Festa dei fiori"},
    {9, 22, 10, 6, "Sagra del raccolto"},
    {10, 24, 10, 31, "Notte delle lanterne"},
    {12, 10, 12, 26, "Mercatino della neve"},
};

fest_kind festival_on(const sim_date *d) {
    int md = d->month * 100 + d->day;
    for (int k = 0; k < FEST_COUNT; k++)
        if (md >= FEST[k].m1 * 100 + FEST[k].d1 && md <= FEST[k].m2 * 100 + FEST[k].d2) return (fest_kind)k;
    return FEST_NONE;
}

fest_kind festival_at(int64_t t) {
    sim_date d;
    sim_date_from_minutes(t, &d);
    return festival_on(&d);
}

const char *festival_name(fest_kind k) { return k >= 0 && k < FEST_COUNT ? FEST[k].name : ""; }

int64_t festival_start(fest_kind k, int year) {
    if (k < 0 || k >= FEST_COUNT) return 0;
    return sim_minutes_from_date(year, FEST[k].m1, FEST[k].d1, 0, 0);
}

static bool res_is(const farmdata *fd, int res, const char *key) {
    return res >= 0 && (unsigned)res < fd->res_count && !strcmp(fd->res[res].key, key);
}

static bool place_is(const farmdata *fd, int place, const char *key) {
    return place >= 0 && (unsigned)place < fd->place_count && !strcmp(fd->places[place].key, key);
}

float festival_prod_mult(const farmdata *fd, fest_kind k, int place, int res) {
    if (k == FEST_FLOWERS && (res_is(fd, res, "fiori") || res_is(fd, res, "nettare"))) return 1.5f;
    if (k == FEST_HARVEST && (place_is(fd, place, "frutteto") || place_is(fd, place, "orto"))) return 1.5f;
    return 1.0f;
}

float festival_price_mult(const farmdata *fd, fest_kind k, int res) {
    if (res < 0 || (unsigned)res >= fd->res_count) return 1.0f;
    if (k == FEST_HARVEST && fd->res[res].cat == RES_FOOD) return 1.3f;
    if (k == FEST_LANTERNS && res_is(fd, res, "lanterna")) return 1.3f;
    if (k == FEST_SNOW && (res_is(fd, res, "gelato") || res_is(fd, res, "sciarpa") || res_is(fd, res, "sciarpacol")))
        return 1.5f;
    return 1.0f;
}

float festival_demand_mult(const farmdata *fd, fest_kind k, int res) {
    return k == FEST_LANTERNS && res_is(fd, res, "lanterna") ? 3.0f : 1.0f;
}

bool festival_night(const farmdata *fd, fest_kind k, int place) { return k == FEST_LANTERNS && place_is(fd, place, "grotta"); }

bool festival_product(const farmdata *fd, fest_kind k, int res) {
    if (res < 0 || (unsigned)res >= fd->res_count) return false;
    switch (k) {
    case FEST_FLOWERS: return res_is(fd, res, "fiori") || res_is(fd, res, "nettare");
    case FEST_HARVEST: {
        int p = fd->res[res].place;
        return place_is(fd, p, "frutteto") || place_is(fd, p, "orto");
    }
    case FEST_LANTERNS: return res_is(fd, res, "lanterna");
    case FEST_SNOW: return res_is(fd, res, "gelato") || res_is(fd, res, "sciarpa") || res_is(fd, res, "sciarpacol");
    default: return false;
    }
}

unsigned festival_order_res(const farmdata *fd, fest_kind k, int16_t *out, unsigned max) {
    if (k != FEST_FLOWERS) return 0;
    unsigned n = 0;
    for (unsigned r = 0; r < fd->res_count && n < max; r++)
        if (res_is(fd, (int)r, "tintura") || res_is(fd, (int)r, "sciarpacol")) out[n++] = (int16_t)r;
    return n;
}
