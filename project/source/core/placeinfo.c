#include "placeinfo.h"

#include <string.h>

#include "legacy.h"
#include "sim.h"

bool place_info_stopped(const place_info *pi) {
    switch (pi->state) {
    case PST_FULL:
    case PST_NO_INPUT:
    case PST_BROKEN:
    case PST_NO_BED: return true;
    default: return false;
    }
}

// Ingrediente mancante e il deposito che ne ha di piu' (si raccoglie e la partita parte).
static void find_missing(const farm *f, const farmdata *fd, const fd_recipe *r, place_info *out) {
    for (unsigned i = 0; i < r->n_in; i++) {
        uint32_t have = farm_stock_count(&f->stock, r->in[i].res);
        if (have >= r->in[i].qty) continue;
        out->res_missing = (int16_t)r->in[i].res;
        out->missing_need = r->in[i].qty;
        out->missing_have = have;
        for (unsigned q = 0; q < f->place_count && q < fd->place_count; q++) {
            if (!f->places[q].owned) continue;
            uint32_t n = farm_stock_count(&f->places[q].deposit, r->in[i].res);
            if (n > out->missing_there) out->missing_there = n, out->missing_from = (int16_t)q;
        }
        return;
    }
}

void place_info_get(const farm *f, const farmdata *fd, const gamedata *gd, int place, int64_t minute,
                    place_info *out) {
    memset(out, 0, sizeof(*out));
    out->next_min = out->full_min = out->queue_min = -1;
    out->res_missing = out->missing_from = -1;
    if (place < 0 || (unsigned)place >= f->place_count) return;
    const farm_place *fp = &f->places[place];
    const fd_place *pd = &fd->places[place];
    if (!fp->owned) return; // PST_NOT_OWNED
    if (pd->kind == PLACE_SERVICE) {
        out->state = PST_SERVICE;
        return;
    }
    out->cap = farm_capacity(f, fd, place);
    out->stored = farm_stock_total(&fp->deposit);

    sim_forecast fc;
    sim_place_forecast(f, fd, gd, place, minute, PLACE_INFO_HORIZON, &fc);
    out->rate = fc.rate;
    out->workers = fc.workers;
    out->tired = fc.tired;
    out->next_min = fc.next_min;
    out->full_min = fc.full_min;
    out->queue_min = fc.queue_min;

    if (fp->choice < 0) {
        out->state = PST_NO_CHOICE;
    } else if (pd->kind == PLACE_FIELD) {
        out->state = out->stored >= out->cap ? PST_FULL : !fc.workers ? PST_NO_WORKERS : PST_WORKING;
    } else {
        const fd_recipe *r = &fd->recipes[fp->choice];
        bool pokemon = fd->res[r->product].cat == RES_POKEMON;
        out->batch_hours = r->hours;
        out->batch = fp->batch && r->hours > 0 ? fp->progress / r->hours : 0.0f;
        if (out->batch > 1.0f) out->batch = 1.0f;
        if (fp->broken) out->state = PST_BROKEN;
        else if (pokemon && (!fd->rom || !fd->fossil_count)) out->state = PST_CLOSED;
        else if (pokemon && fp->batch && fp->progress >= r->hours) out->state = PST_NO_BED;
        else if (fp->batch) out->state = fc.workers ? PST_WORKING : PST_NO_WORKERS;
        else if (!pokemon && out->stored + r->qty > out->cap) out->state = PST_FULL;
        else if (!legacy_charm_allowed(f, fd, r->product)) out->state = PST_CLOSED;
        else {
            find_missing(f, fd, r, out);
            out->state = out->res_missing >= 0 ? PST_NO_INPUT : fc.workers ? PST_WORKING : PST_NO_WORKERS;
        }
    }
    // Tempi solo se produce davvero.
    if (out->state != PST_WORKING) out->next_min = out->full_min = out->queue_min = -1;
}
