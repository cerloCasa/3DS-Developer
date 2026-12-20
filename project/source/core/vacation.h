// vacation.h - modalita' vacanza (fase 8, blocco 1).
//
// La fattoria si mette in pausa fino a 30 giorni: il tempo si ferma all'inizio e alla
// fine riparte da li'. Tutti gli orari della partita (ordini, viaggi, raffreddori,
// consumabili, spedizioni, uova della pensione...) si spostano in avanti della durata
// della vacanza: niente scade, niente si rompe, niente produce. I contratti si spostano
// di settimane intere. Al ritorno tutti i Pokemon hanno l'energia piena. Una vacanza
// ogni 30 giorni; il tempo in vacanza non conta per il limite dei 7 giorni.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"

typedef enum {
    VAC_OK = 0,
    VAC_ARGS,       // giorni fuori da 1..30
    VAC_ACTIVE,     // gia' in vacanza
    VAC_TOO_SOON,   // meno di 30 giorni dall'ultima
    VAC_NONE,       // nessuna vacanza in corso
} vacation_result;

// Inizia una vacanza all'ora f->last_seen (la simulazione deve essere gia' arrivata a now).
vacation_result vacation_start(farm *f, unsigned days);
// Fine anticipata, all'ora `now` (se e' prima della fine prevista).
vacation_result vacation_end(farm *f, int64_t now);
bool vacation_active(const farm *f);
// Prossimo minuto in cui si puo' iniziare una vacanza.
int64_t vacation_next(const farm *f);
// Chiamata da sim_advance: chiude la vacanza finita entro `now`. Restituisce false se
// la vacanza continua (la simulazione non deve avanzare).
bool vacation_resolve(farm *f, int64_t now);
// Sposta tutti gli orari della partita di `delta` minuti.
void farm_shift_time(farm *f, int64_t delta);
