// minigame.c - premi dei minigiochi (vedi minigame.h).
#include "minigame.h"

#include <string.h>

#include "events.h"
#include "stats.h"

// Arrotonda un valore non negativo (senza libm: non tutti i programmi di prova la linkano).
static uint32_t round_u(float x) { return x <= 0 ? 0 : (uint32_t)(x + 0.5f); }

static const char *PLACE_KEY[MG_COUNT] = {"frutteto", "pascolo", "pascolo", "lago", "eolico", NULL};

int minigame_place(const farmdata *fd, minigame_kind k) {
    if ((unsigned)k >= MG_COUNT || !PLACE_KEY[k]) return -1;
    return fd_place_find(fd, PLACE_KEY[k]);
}

static int32_t today(int64_t now) { return (int32_t)(now / 1440); }

mg_result minigame_can_play(const farm *f, const farmdata *fd, minigame_kind k, int place, int64_t now) {
    if ((unsigned)k >= MG_COUNT) return MG_ERR_ARGS;
    if (f->minigame_day[k] == today(now) && f->minigame_day[k] != 0) return MG_ERR_PLAYED;
    if (k == MG_FIRE) {
        if (place < 0 || (unsigned)place >= f->place_count || fd->places[place].kind != PLACE_LAB) return MG_ERR_ARGS;
        if (!f->places[place].owned || !f->places[place].broken) return MG_ERR_PLACE;
        return MG_OK;
    }
    int p = minigame_place(fd, k);
    if (p < 0 || (unsigned)p >= f->place_count || !f->places[p].owned) return MG_ERR_PLACE;
    if (k == MG_SHEAR && f->places[p].level < 3) return MG_ERR_PLACE;
    return MG_OK;
}

static float clamp01(float s) { return s < 0 ? 0 : s > 1 ? 1 : s; }

// Quota della resa di ieri (almeno 1 con un punteggio positivo).
static uint32_t share(const farm *f, int res, float part, float score, int64_t now) {
    if (res < 0 || res >= FARM_STATS_RES || score <= 0) return 0;
    const farm_day *d = stats_day_get(f, now, 1);
    uint32_t y = d ? d->produced[res] : 0;
    uint32_t n = round_u((float)y * part * score);
    return n ? n : 1;
}

void minigame_reward(const farm *f, const farmdata *fd, minigame_kind k, int place, float score, int64_t now,
                     mg_reward *out) {
    (void)place;
    memset(out, 0, sizeof(*out));
    out->res[0] = out->res[1] = -1;
    score = clamp01(score);
    int p = minigame_place(fd, k);
    switch (k) {
    case MG_SHAKE:
        out->res[0] = (int16_t)fd_res_find(fd, "ghicocche");
        out->qty[0] = share(f, out->res[0], 0.2f, score, now);
        if (p >= 0 && f->places[p].level >= 3) {
            out->res[1] = (int16_t)fd_res_find(fd, "frutta");
            out->qty[1] = share(f, out->res[1], 0.2f, score, now);
        }
        break;
    case MG_MILK:
        out->res[0] = (int16_t)fd_res_find(fd, "latte");
        out->qty[0] = round_u(10 * score);
        out->friendship = score >= 0.5f ? 2 : score > 0 ? 1 : 0;
        break;
    case MG_SHEAR:
        out->res[0] = (int16_t)fd_res_find(fd, "lana");
        out->qty[0] = round_u(8 * score);
        break;
    case MG_FISH:
        out->res[0] = (int16_t)fd_res_find(fd, "alghe");
        out->qty[0] = round_u(10 * score);
        if (score >= 0.8f) {
            out->res[1] = (int16_t)fd_res_find(fd, "perle");
            out->qty[1] = 1;
        }
        break;
    case MG_BLOW:
        out->res[0] = (int16_t)fd_res_find(fd, "energia");
        out->qty[0] = share(f, out->res[0], 0.15f, score, now);
        break;
    case MG_FIRE: out->repaired = score >= 0.5f; break;
    default: break;
    }
    for (unsigned i = 0; i < 2; i++)
        if (out->res[i] < 0) out->qty[i] = 0;
}

mg_result minigame_play(farm *f, const farmdata *fd, minigame_kind k, int place, float score, int64_t now,
                        mg_reward *out) {
    mg_reward dummy;
    if (!out) out = &dummy;
    mg_result r = minigame_can_play(f, fd, k, place, now);
    if (r != MG_OK) return r;
    minigame_reward(f, fd, k, place, score, now, out);
    f->minigame_day[k] = today(now);
    int p = k == MG_FIRE ? place : minigame_place(fd, k);
    for (unsigned i = 0; i < 2; i++)
        if (out->res[i] >= 0 && out->qty[i]) farm_stock_add(&f->stock, out->res[i], 1, out->qty[i]);
    if (out->friendship)
        for (unsigned i = 0; i < f->mon_count; i++) {
            farm_mon *m = &f->mons[i];
            if (m->place != p || farm_mon_is_egg(m)) continue;
            unsigned v = m->friendship + out->friendship;
            m->friendship = (uint8_t)(v > FARM_FRIENDSHIP_MAX ? FARM_FRIENDSHIP_MAX : v);
        }
    if (out->repaired) f->places[place].broken = false;
    farm_event e = {.t = now, .kind = EV_MINIGAME, .param = (uint8_t)k, .place = (int16_t)p,
                    .res = out->res[0], .qty = out->qty[0]};
    events_add(f, &e);
    return MG_OK;
}
