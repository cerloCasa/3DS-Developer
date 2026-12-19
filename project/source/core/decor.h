// decor.h - Falegname e decorazioni (fase 6, blocco 3).
//
// Il Falegname del paese (dal livello 2) vende le decorazioni con un prezzo in
// decorazioni.tsv; il Lampione e la Fontana si costruiscono in Fucina e Vetreria.
// Una decorazione si mette accanto a un luogo comprato, in uno dei suoi posti (uno per
// livello del luogo), e si puo' togliere o spostare gratis: tolta, torna in magazzino.
// Non si vendono.
//
// Effetti: attrattiva per la fattoria didattica; chi lavora in un luogo con almeno una
// decorazione si annoia un giorno piu' tardi; il Lampione toglie il -10% notturno ai tipi
// non notturni del luogo; lo Spaventapasseri dimezza i selvatici (fase 6, blocco 4).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"

#define DECOR_TOWN_LEVEL 2

typedef enum {
    DECOR_OK = 0,
    DECOR_ARGS,
    DECOR_CLOSED,       // il paese non ha ancora il Falegname
    DECOR_NOT_SOLD,     // si costruisce soltanto
    DECOR_NO_MONEY,
    DECOR_NO_STOCK,
    DECOR_NOT_OWNED,    // luogo non comprato
    DECOR_TAKEN,        // posto occupato o fuori dal livello
    DECOR_FULL,         // troppe decorazioni
} decor_status;
const char *decor_status_str(decor_status s);

decor_status decor_buy(farm *f, const farmdata *fd, int res, uint32_t qty);
unsigned decor_slots(const farm *f, const farmdata *fd, int place);  // posti accanto al luogo
int decor_at(const farm *f, int place, unsigned slot);              // indice in f->decor, -1 = libero
decor_status decor_place(farm *f, const farmdata *fd, int res, int place, unsigned slot);
decor_status decor_remove(farm *f, unsigned idx);
// Sposta una decorazione gia' messa (gratis).
decor_status decor_move(farm *f, const farmdata *fd, unsigned idx, int place, unsigned slot);

unsigned decor_attraction(const farm *f, const farmdata *fd);
bool decor_near(const farm *f, int place);                          // almeno una decorazione
bool decor_has_fx(const farm *f, const farmdata *fd, int place, fd_decor_fx fx);
