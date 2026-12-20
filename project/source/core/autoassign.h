// autoassign.h - assegnazione automatica (fase 8, blocco 1).
//
// Mette ogni Pokemon libero nel posto dove da' piu' ₽ all'ora, con la formula della
// produzione e i prezzi base: nei campi resa x prezzo della risorsa, nei laboratori il
// valore del prodotto meno quello degli ingredienti. Un materiale che manca ai prossimi
// potenziamenti dei luoghi posseduti, o un suo ingrediente, vale x3 (nei laboratori il
// valore pieno del prodotto), cosi' Fucina, Telaio e Vetreria non restano vuoti; un
// laboratorio senza gli ingredienti per una partita vale 0. Salta i posti chiusi con il
// lucchetto, i servizi, uova, Pokemon in viaggio e preferiti (che non si spostano mai).
// Si guarda prima l'anteprima (autoassign_plan), poi si applica.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

#define AUTOASSIGN_MAX 64

typedef struct {
    uint32_t mon;       // id del Pokemon
    int16_t place;
    uint8_t slot;
    float value;        // ₽ all'ora previsti
} autoassign_move;

// Anteprima: al massimo `max` spostamenti, *gain = ₽ all'ora in piu' (puo' essere NULL).
unsigned autoassign_plan(farm *f, const farmdata *fd, const gamedata *gd, int64_t now, autoassign_move *out,
                         unsigned max, float *gain);
// Applica gli spostamenti ancora validi. Restituisce quanti ne ha fatti.
unsigned autoassign_apply(farm *f, const farmdata *fd, const autoassign_move *moves, unsigned n);
// ₽ all'ora del lavoro in un luogo a resa 1 (0 se non conviene o non si lavora).
float autoassign_place_value(const farm *f, const farmdata *fd, int place);

bool farm_slot_locked(const farm *f, int place, unsigned slot);
void farm_lock_slot(farm *f, int place, unsigned slot, bool locked);
