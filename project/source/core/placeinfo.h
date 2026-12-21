// placeinfo.h - stato di un luogo a colpo d'occhio (fase 11, blocco 4).
//
// Una funzione sola, senza grafica, per mappa, Fattoria e schermata del luogo: cosa fa il
// luogo, perche' e' fermo, quanto rende e fra quanto succede la prossima cosa. I tempi
// vengono da sim_place_forecast (stessa resa della simulazione, energia che cala).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

typedef enum {
    PST_NOT_OWNED = 0,  // in vendita
    PST_SERVICE,        // servizio: nessun raccolto
    PST_NO_CHOICE,      // campo o laboratorio senza risorsa o ricetta scelta
    PST_NO_WORKERS,     // nessun lavoratore
    PST_WORKING,        // produce
    PST_FULL,           // deposito pieno: si ferma
    PST_NO_INPUT,       // laboratorio senza ingredienti (res_missing)
    PST_BROKEN,         // laboratorio guasto
    PST_NO_BED,         // fossile pronto, ma nessun letto libero
    PST_CLOSED,         // Laboratorio fossili senza ROM, o Amuleto gia' fatto
    PST_COUNT
} place_state;

typedef struct {
    place_state state;
    float rate;             // campi: unita'/ora; laboratori: ore di lavoro all'ora (adesso)
    int32_t next_min;       // minuti alla prossima unita' o alla fine della partita (-1 = mai)
    int32_t full_min;       // campi: minuti al deposito pieno (-1 = mai o oltre l'orizzonte)
    int32_t queue_min;      // laboratori: minuti alla fine della coda (-1 = nessuna coda)
    uint32_t stored, cap;   // deposito
    float batch;            // laboratori: frazione della partita in corso (0..1)
    float batch_hours;      // laboratori: ore di lavoro di una partita
    int16_t res_missing;    // primo ingrediente mancante (-1 = nessuno)
    uint32_t missing_need, missing_have;
    int16_t missing_from;   // luogo con l'ingrediente mancante nel deposito (-1 = nessuno)
    uint32_t missing_there; // unita' in quel deposito
    uint8_t workers;        // lavoratori al lavoro (senza guardia e uova)
    uint8_t tired;          // lavoratori sotto meta' energia (rendono meno)
} place_info;

// Orizzonte della previsione: oltre, il tempo si mostra come "> 1 g".
#define PLACE_INFO_HORIZON (24 * 60 + 1)

void place_info_get(const farm *f, const farmdata *fd, const gamedata *gd, int place, int64_t minute,
                    place_info *out);

// Fermo per un motivo da sistemare (deposito pieno, ingredienti, guasto, letti).
bool place_info_stopped(const place_info *pi);
