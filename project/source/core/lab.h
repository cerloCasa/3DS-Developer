// lab.h - ricette segrete e coda dei laboratori (fase 6, blocco 3).
//
// Ricette segrete (ricette_segrete.tsv): si usano solo dopo averle scoperte, e restano
// scoperte per sempre. Si scoprono:
//   - con la Prova: si mettono in un laboratorio degli ingredienti, che si consumano. Se
//     sono esattamente quelli di una ricetta segreta del laboratorio (almeno nelle
//     quantita' giuste) la ricetta e' scoperta; altrimenti, se almeno uno e' giusto,
//     un indizio svela un ingrediente di quella che ne ha di piu' in comune;
//   - con gli appunti trovati nelle esplorazioni, comprati dal venditore ambulante o
//     ricevuti con il terzo cuore di un cliente (una ricetta a caso fra quelle mancanti).
//
// Coda: ogni laboratorio tiene fino a FARM_LAB_QUEUE ricette dopo quella in corso. Finita
// una partita, la prima della coda diventa la ricetta del laboratorio (parte quando ci
// sono gli ingredienti); a coda vuota l'ultima si ripete.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"

typedef enum {
    LAB_OK = 0,         // coda: ricetta aggiunta
    LAB_NOTHING,        // combinazione sbagliata, nessun indizio
    LAB_FOUND,          // ricetta segreta scoperta
    LAB_HINT,           // indizio: un ingrediente svelato
    LAB_ERR_ARGS,
    LAB_ERR_NOT_OWNED,  // laboratorio non comprato
    LAB_ERR_NO_STOCK,
    LAB_ERR_FULL,       // coda piena
    LAB_ERR_RECIPE,     // ricetta non valida qui (livello, laboratorio, segreta non scoperta)
} lab_result;
const char *lab_result_str(lab_result r);

// Come si scopre una ricetta (stars della lettera MAIL_SECRET).
typedef enum { SECRET_BY_TRY = 0, SECRET_BY_NOTE, SECRET_BY_HEART, SECRET_BY_VENDOR } lab_secret_source;

bool lab_secret_known(const farm *f, unsigned secret);
unsigned lab_secrets_left(const farm *f, const farmdata *fd);
// Ricetta di farmdata.recipes della ricetta segreta `secret`.
int lab_secret_recipe(const farmdata *fd, unsigned secret);

// Prova: `n` ingredienti diversi dal magazzino. *secret e *ingredient dicono cosa si e'
// scoperto (ingrediente = indice nella ricetta, per LAB_HINT).
lab_result lab_try(farm *f, const farmdata *fd, int place, const fd_amount *in, unsigned n, int *secret,
                   int *ingredient);
// Scopre una ricetta mancante scelta con `seed` e manda una lettera. -1 = nessuna da scoprire.
int lab_secret_discover(farm *f, const farmdata *fd, uint32_t seed, lab_secret_source how, int client, int64_t t);

// Coda.
unsigned lab_queue_len(const farm *f, int place);
lab_result lab_queue_add(farm *f, const farmdata *fd, int place, int recipe);
bool lab_queue_remove(farm *f, int place, unsigned k);
// Partita finita: passa alla prima ricetta valida della coda (chiamata dalla simulazione).
void lab_queue_next(farm *f, const farmdata *fd, int place);
