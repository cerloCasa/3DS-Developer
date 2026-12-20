// minigame.h - premi dei minigiochi (fase 8, blocco 1).
//
// I minigiochi veri girano sulla console (accelerometro, microfono, pennino); qui c'e'
// solo la regola del premio, che riceve un punteggio da 0 a 1. Ogni minigioco si gioca
// una volta al giorno:
//   SHAKE scuoti il Frutteto: ghicocche (e frutta dal livello 3) pari al 20% della resa di ieri
//   MILK  mungi al Pascolo: 10 latte e +2 amicizia ai Pokemon del Pascolo
//   SHEAR tosa al Pascolo (livello 3+): 8 lana
//   FISH  pesca al Lago: alghe, e una perla con un buon punteggio
//   BLOW  soffia sull'Eolico: energia pari al 15% della resa di ieri
//   FIRE  spegni l'incendio: ripara gratis un laboratorio guasto
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"

typedef enum { MG_SHAKE = 0, MG_MILK, MG_SHEAR, MG_FISH, MG_BLOW, MG_FIRE, MG_COUNT } minigame_kind;

typedef enum {
    MG_OK = 0,
    MG_ERR_ARGS,
    MG_ERR_PLAYED,      // gia' giocato oggi
    MG_ERR_PLACE,       // luogo non posseduto, livello basso o (FIRE) laboratorio non guasto
} mg_result;

typedef struct {
    int16_t res[2];
    uint32_t qty[2];
    uint8_t friendship;  // amicizia data a ogni Pokemon del luogo
    bool repaired;
} mg_reward;

// Luogo del minigioco (FIRE: -1, si sceglie il laboratorio guasto).
int minigame_place(const farmdata *fd, minigame_kind k);
// Si puo' giocare adesso? `place` serve solo a FIRE.
mg_result minigame_can_play(const farm *f, const farmdata *fd, minigame_kind k, int place, int64_t now);
// Premio previsto per il punteggio `score` (0..1), senza darlo.
void minigame_reward(const farm *f, const farmdata *fd, minigame_kind k, int place, float score, int64_t now,
                     mg_reward *out);
// Gioca: da' il premio, segna il giorno e scrive l'evento.
mg_result minigame_play(farm *f, const farmdata *fd, minigame_kind k, int place, float score, int64_t now,
                        mg_reward *out);
