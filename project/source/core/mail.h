// mail.h - cassetta della posta della Pokefattoria.
//
// Lettere dei clienti, premi dei cuori, ricompense del soccorso, leggendari del
// cliente speciale ed esito dei contratti. I premi non vanno subito in magazzino:
// si ritirano dalla lettera. La cassetta tiene FARM_MAIL_MAX lettere: quando e'
// piena se ne va la piu' vecchia gia' chiusa (letta e senza premi da ritirare),
// poi la piu' vecchia letta, poi la piu' vecchia in assoluto.
#pragma once

#include <stdbool.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

#define MAIL_LEGEND_LEVEL 50

bool mail_has_prize(const farm_mail *m);   // premio non ancora ritirato
unsigned mail_unread(const farm *f);
void mail_post(farm *f, const farm_mail *m);
void mail_mark_read(farm *f, unsigned idx);
void mail_delete(farm *f, unsigned idx);  // solo lettere senza premi da ritirare

typedef enum {
    MAIL_CLAIM_OK = 0,
    MAIL_CLAIM_NOTHING,     // nessun premio (o gia' ritirato)
    MAIL_CLAIM_NO_BED,      // il leggendario aspetta un letto libero nel Dormitorio
    MAIL_CLAIM_ARGS,
} mail_claim_result;
// Ritira il premio: ₽ e risorse in magazzino, il leggendario come Pokemon interno
// (*mon = indice, se serve).
mail_claim_result mail_claim(farm *f, const farmdata *fd, const gamedata *gd, unsigned idx, int *mon);
