#include "aura.h"

#include <string.h>

#include "sim.h"

void farm_auras(const farm *f, const farmdata *fd, farm_aura_state *out) {
    memset(out, 0, sizeof(*out));
    out->weather = -1;
    for (unsigned p = 0; p < FD_MAX_PLACES; p++) out->place_mult[p] = 1.0f;
    for (unsigned i = 0; i < f->mon_count; i++) {
        const farm_mon *m = &f->mons[i];
        if (m->place < 0 || (unsigned)m->place >= fd->place_count || fd->places[m->place].kind == PLACE_SERVICE ||
            farm_mon_is_egg(m) || farm_mon_is_away(m) || farm_mon_is_guard(m))
            continue;
        const fd_aura *a = fd_legend_aura(fd, m->species);
        if (!a) continue;
        if (a->kind == AURA_NONE || out->active_count >= AURA_MAX) {
            if (m->place < 64) out->local_boost |= 1ull << m->place;
            continue;
        }
        out->active[out->active_count++] = i;
        out->kinds |= 1u << a->kind;
        switch (a->kind) {
        case AURA_SUN:
        case AURA_RAIN:
            if (out->weather < 0) out->weather = a->kind == AURA_SUN ? WEATHER_SUN : WEATHER_RAIN;
            break;
        case AURA_PLACE:
            if (a->place >= 0 && a->place < FD_MAX_PLACES) out->place_mult[a->place] *= a->mult;
            break;
        case AURA_NIGHT:
            if (a->place >= 0 && a->place < 64) out->night_places |= 1ull << a->place;
            break;
        case AURA_RARE:
            if (a->place >= 0 && a->place < 64) out->rare_places |= 1ull << a->place;
            break;
        default: break;
        }
    }
}
