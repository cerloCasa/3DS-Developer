// notify.h - notifiche precalcolate (fase 8, blocco 1).
//
// La console puo' avvisare quando l'app e' chiusa solo con notifiche gia' programmate:
// qui si calcola cosa annunciare e quando, simulando una copia della partita.
//   - deposito pieno: l'ora in cui ogni campo con lavoratori riempie il deposito (entro 24 ore);
//   - cliente speciale: il giorno (alle 9) in cui puo' arrivare questo mese o il prossimo.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

#define NOTIFY_MAX 24
#define NOTIFY_HOURS 24

typedef enum { NOTIFY_DEPOSIT_FULL = 0, NOTIFY_SPECIAL_CLIENT } notify_kind;

typedef struct {
    uint8_t kind;   // notify_kind
    int16_t place;  // NOTIFY_DEPOSIT_FULL
    int64_t t;      // minuto in cui succede
} notify_item;

// Riempie `out` in ordine di tempo; restituisce quante notifiche.
unsigned notify_plan(const farm *f, const farmdata *fd, const gamedata *gd, int64_t now, notify_item *out, unsigned max);
// Minuto del prossimo cliente speciale possibile (-1 = reputazione troppo bassa).
int64_t notify_special_client(const farm *f, const farmdata *fd, int64_t now);
