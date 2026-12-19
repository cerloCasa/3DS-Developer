// aura.h - aure dei leggendari al lavoro.
//
// Un leggendario in un posto di lavoro (non un uovo, non in viaggio) attiva la sua
// aura, al massimo 3 per volta in ordine di arrivo in fattoria (indice del Pokemon).
// Un leggendario senza aura, o oltre le 3, da' +10% a tutti i Pokemon del suo luogo.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"

#define AURA_MAX 3
#define AURA_LOCAL_BONUS 1.10f
#define AURA_STAMINA_MULT 0.70f

typedef struct {
    uint32_t kinds;                     // bit (1 << fd_aura_kind) delle aure attive
    float place_mult[FD_MAX_PLACES];    // AURA_PLACE (si moltiplicano)
    uint64_t night_places;              // AURA_NIGHT
    uint64_t rare_places;               // AURA_RARE
    uint64_t local_boost;               // luoghi con un leggendario senza aura attiva
    int weather;                        // -1, WEATHER_SUN o WEATHER_RAIN (la prima aura vince)
    unsigned active[AURA_MAX];          // indici dei Pokemon con l'aura attiva
    unsigned active_count;
} farm_aura_state;

void farm_auras(const farm *f, const farmdata *fd, farm_aura_state *out);
static inline bool farm_aura_on(const farm_aura_state *a, fd_aura_kind k) { return (a->kinds >> k) & 1; }
