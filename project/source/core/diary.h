// diary.h - Diario: obiettivi (obiettivi.tsv) e collezioni.
//
// Gli obiettivi si controllano a ogni ora piena della simulazione e dopo le azioni
// del fattore (l'interfaccia chiama diary_check). Un obiettivo completato da' subito
// i punti reputazione e manda una lettera con ₽ e risorse da ritirare. Restano
// completati per sempre, anche dopo la Rifondazione.
//
// Collezioni: leggendari arrivati, vetrine del Museo, Bestiario, registro dei mestieri,
// targhe del Pokemon del mese, obiettivi.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "sim.h"

// Valore attuale dell'obiettivo k (da confrontare con fd->goals[k].target).
uint64_t diary_progress(const farm *f, const farmdata *fd, unsigned k);
bool diary_done(const farm *f, unsigned k);
// Valore attuale di una condizione (fd_goal_type, parametro): obiettivi, titoli, capitoli.
uint64_t diary_value(const farm *f, const farmdata *fd, unsigned type, int param);
// Completa gli obiettivi raggiunti. Restituisce quanti ne ha completati ora.
unsigned diary_check(farm *f, const farmdata *fd, int64_t t);

typedef struct {
    unsigned got, total;    // total = 0: senza un massimo noto
} diary_count;
typedef struct {
    diary_count legends;    // specie leggendarie (una per nome)
    diary_count museum;     // vetrine (risorse accettate dal Museo)
    diary_count bestiary;   // specie dei selvatici dei campi + quelle delle esplorazioni (senza massimo)
    diary_count registry;   // specie che hanno lavorato
    diary_count plaques;    // targhe del Pokemon del mese
    diary_count goals;
} diary_collections;
void diary_collect(const farm *f, const farmdata *fd, const gamedata *gd, diary_collections *out);
bool diary_has_legend(const farm *f, unsigned species);
