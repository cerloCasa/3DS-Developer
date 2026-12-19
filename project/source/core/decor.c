// decor.c - Falegname e decorazioni (vedi decor.h).
#include "decor.h"

#include <string.h>

#include "town.h"

const char *decor_status_str(decor_status s) {
    switch (s) {
    case DECOR_OK: return "OK";
    case DECOR_ARGS: return "Argomenti non validi";
    case DECOR_CLOSED: return "Il Falegname apre con il Villaggio";
    case DECOR_NOT_SOLD: return "Si costruisce in laboratorio";
    case DECOR_NO_MONEY: return "₽ insufficienti";
    case DECOR_NO_STOCK: return "Non ce l'hai in magazzino";
    case DECOR_NOT_OWNED: return "Luogo non comprato";
    case DECOR_TAKEN: return "Posto non disponibile";
    case DECOR_FULL: return "Troppe decorazioni";
    }
    return "?";
}

decor_status decor_buy(farm *f, const farmdata *fd, int res, uint32_t qty) {
    const fd_decor *d = fd_decor_of(fd, res);
    if (!d || !qty) return DECOR_ARGS;
    if (town_level(f, fd) < DECOR_TOWN_LEVEL) return DECOR_CLOSED;
    if (!d->price) return DECOR_NOT_SOLD;
    uint64_t cost = (uint64_t)d->price * qty;
    if (f->money < (int64_t)cost) return DECOR_NO_MONEY;
    f->money -= (int64_t)cost;
    farm_stock_add(&f->stock, res, 1, qty);
    return DECOR_OK;
}

unsigned decor_slots(const farm *f, const farmdata *fd, int place) {
    if (place < 0 || (unsigned)place >= fd->place_count || (unsigned)place >= f->place_count) return 0;
    return f->places[place].owned ? f->places[place].level : 0;
}

int decor_at(const farm *f, int place, unsigned slot) {
    for (unsigned k = 0; k < f->decor_count; k++)
        if (f->decor[k].place == place && f->decor[k].slot == slot) return (int)k;
    return -1;
}

static decor_status check_spot(const farm *f, const farmdata *fd, int place, unsigned slot, int self) {
    if (place < 0 || (unsigned)place >= fd->place_count) return DECOR_ARGS;
    if (!f->places[place].owned) return DECOR_NOT_OWNED;
    int other = decor_at(f, place, slot);
    if (slot >= decor_slots(f, fd, place) || (other >= 0 && other != self)) return DECOR_TAKEN;
    return DECOR_OK;
}

decor_status decor_place(farm *f, const farmdata *fd, int res, int place, unsigned slot) {
    if (!fd_decor_of(fd, res)) return DECOR_ARGS;
    decor_status st = check_spot(f, fd, place, slot, -1);
    if (st != DECOR_OK) return st;
    if (f->decor_count >= FARM_DECOR_MAX) return DECOR_FULL;
    if (!farm_stock_take(&f->stock, res, 1)) return DECOR_NO_STOCK;
    f->decor[f->decor_count++] = (farm_decor){(int16_t)res, (int16_t)place, (uint8_t)slot};
    return DECOR_OK;
}

decor_status decor_remove(farm *f, unsigned idx) {
    if (idx >= f->decor_count) return DECOR_ARGS;
    farm_stock_add(&f->stock, f->decor[idx].res, 1, 1);
    memmove(&f->decor[idx], &f->decor[idx + 1], (f->decor_count - idx - 1) * sizeof(farm_decor));
    f->decor_count--;
    return DECOR_OK;
}

decor_status decor_move(farm *f, const farmdata *fd, unsigned idx, int place, unsigned slot) {
    if (idx >= f->decor_count) return DECOR_ARGS;
    decor_status st = check_spot(f, fd, place, slot, (int)idx);
    if (st != DECOR_OK) return st;
    f->decor[idx].place = (int16_t)place;
    f->decor[idx].slot = (uint8_t)slot;
    return DECOR_OK;
}

unsigned decor_attraction(const farm *f, const farmdata *fd) {
    unsigned a = 0;
    for (unsigned k = 0; k < f->decor_count; k++) {
        const fd_decor *d = fd_decor_of(fd, f->decor[k].res);
        if (d) a += d->attract;
    }
    return a;
}

bool decor_near(const farm *f, int place) {
    for (unsigned k = 0; k < f->decor_count; k++)
        if (f->decor[k].place == place) return true;
    return false;
}

bool decor_has_fx(const farm *f, const farmdata *fd, int place, fd_decor_fx fx) {
    for (unsigned k = 0; k < f->decor_count; k++) {
        if (f->decor[k].place != place) continue;
        const fd_decor *d = fd_decor_of(fd, f->decor[k].res);
        if (d && d->fx == fx) return true;
    }
    return false;
}
