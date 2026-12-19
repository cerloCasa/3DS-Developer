// trade.h - asta della domenica, venditore ambulante, baratto e concorsi settimanali.
//
// Asta: ogni domenica 3 lotti rari (risorse a 3 stelle, pietre, Caramelle Rare, un uovo
// cromatico garantito). Le offerte sono segrete e si fanno la domenica fino alle 20:
// i ₽ si tolgono subito e tornano per posta se si perde. Gli NPC offrono fra 0,9 e
// 1,5 volte il valore del lotto, mai mostrato prima: vince l'offerta piu' alta.
// Venditore ambulante: 1 o 2 visite a settimana, di 4 ore, con 4-6 cose che non si
// trovano al mercato (strumenti, consumabili, oggetti, Cristalli, a volte un uovo), in
// quantita' limitata e a prezzi da x3,6 a x4,5: non si rivendono mai con profitto.
// Baratto: ogni giorno 2-3 scambi di risorse; si riceve il 90% del valore che si da'.
// Concorso: ogni lunedi' un prodotto; entro domenica alle 21 si consegnano 5 unita'
// (le migliori del magazzino). Punteggio = stelle x 20 + livello del luogo x 10,
// contro 3 rivali dal seme della settimana: oro, argento o bronzo per posta.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "sim.h"

#define TRADE_AUCTION_END_HOUR 20
#define TRADE_CONTEST_END_HOUR 21
#define TRADE_CONTEST_UNITS 5
#define TRADE_VENDOR_HOURS 4
#define TRADE_BARTER_SHARE 0.9f

typedef enum {
    TRADE_OK = 0,
    TRADE_CLOSED,       // fuori orario o niente da fare oggi
    TRADE_ARGS,
    TRADE_NO_MONEY,
    TRADE_NO_STOCK,
    TRADE_LOW_BID,      // l'offerta deve superare quella gia' fatta
    TRADE_SOLD_OUT,     // il venditore non ne ha piu'
    TRADE_DONE,         // gia' fatto (scambio preso, consegna del concorso fatta)
} trade_status;

const char *trade_status_str(trade_status s);

// Ogni minuto della simulazione (lavora all'ora piena): offerte del giorno, lotti e
// concorso della settimana, chiusura di asta e concorso la domenica sera.
void trade_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep);

// --- Asta --------------------------------------------------------------------------------
// Lotti della settimana `week` (orders_week): sempre gli stessi, anche per la Gazzetta.
void trade_auction_lots(const farmdata *fd, const gamedata *gd, int32_t week, farm_lot out[FARM_LOTS]);
trade_status trade_bid(farm *f, const farmdata *fd, const gamedata *gd, unsigned lot, uint32_t amount, int64_t now);

// --- Venditore ambulante ----------------------------------------------------------------
typedef enum { VENDOR_RES = 0, VENDOR_EGG, VENDOR_NOTE } vendor_kind; // NOTE: appunti di una ricetta segreta
#define TRADE_NOTE_PERCENT 30
typedef struct {
    uint8_t kind;
    int16_t res;
    uint16_t species;
    uint8_t limit;      // quante se ne possono comprare nella visita
    uint32_t price;     // a unita'
} vendor_item;
typedef struct {
    bool present;
    int64_t start, end;
    unsigned n;
    vendor_item items[FARM_VENDOR_ITEMS];
} vendor_view;
// Inizio delle visite della settimana che contiene `minute`. Restituisce quante (1 o 2,
// una in piu' con `extra`: la stazione del paese, dal livello 4).
#define TRADE_VENDOR_VISITS 3
unsigned trade_vendor_visits(int64_t minute, bool extra, int64_t starts[TRADE_VENDOR_VISITS]);
// Il venditore adesso (present = false se non c'e').
void trade_vendor(const farm *f, const farmdata *fd, const gamedata *gd, int64_t now, vendor_view *out);
// Compra; un uovo arriva per posta (si accoglie dalla lettera quando c'e' un letto).
trade_status trade_vendor_buy(farm *f, const farmdata *fd, const gamedata *gd, unsigned item, unsigned qty, int64_t now);
unsigned trade_vendor_left(const farm *f, const vendor_view *v, unsigned item);

// --- Baratto ---------------------------------------------------------------------------
void trade_barter_refresh(farm *f, const farmdata *fd, int64_t now);
trade_status trade_barter_accept(farm *f, const farmdata *fd, unsigned k, int64_t now);

// --- Concorso ------------------------------------------------------------------------------
void trade_contest_refresh(farm *f, const farmdata *fd, int64_t now);
// Punteggio che darebbero le 5 unita' migliori del magazzino (0 se non bastano).
unsigned trade_contest_preview(const farm *f, const farmdata *fd);
trade_status trade_contest_deliver(farm *f, const farmdata *fd, int64_t now);
