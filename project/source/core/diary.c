#include "diary.h"

#include <string.h>

#include "mail.h"
#include "services.h"
#include "stats.h"
#include "town.h"

bool diary_done(const farm *f, unsigned k) { return k < FARM_GOALS_MAX && (f->goals_done >> k & 1); }

static unsigned popcount16(uint16_t v) {
    unsigned n = 0;
    for (; v; v &= (uint16_t)(v - 1)) n++;
    return n;
}

uint64_t diary_progress(const farm *f, const farmdata *fd, unsigned k) {
    if (k >= fd->goal_count) return 0;
    return diary_value(f, fd, fd->goals[k].type, fd->goals[k].param);
}

uint64_t diary_value(const farm *f, const farmdata *fd, unsigned type, int param) {
    (void)fd;
    const farm_stats *s = &f->stats;
    switch ((fd_goal_type)type) {
    case GOAL_PRODUCE: return param >= 0 && param < FARM_STATS_RES ? s->produced[param] : 0;
    case GOAL_STARS3: return s->stars3;
    case GOAL_BATCHES: return s->batches;
    case GOAL_ORDERS: return f->orders_done;
    case GOAL_HATCHED: return s->hatched;
    case GOAL_LEVEL: {
        unsigned best = 0;
        for (unsigned p = 0; p < f->place_count; p++)
            if (f->places[p].owned && (param < 0 || param == (int)p) && f->places[p].level > best)
                best = f->places[p].level;
        return best;
    }
    case GOAL_PLACES: {
        unsigned n = 0;
        for (unsigned p = 0; p < f->place_count; p++) n += f->places[p].owned;
        return n;
    }
    case GOAL_REPUTATION: return f->reputation;
    case GOAL_INCOME: return stats_income_total(f);
    case GOAL_LEGENDS: return f->legends_got_n;
    case GOAL_SHINY: return s->shiny;
    case GOAL_BESTIARY: return f->beast_count;
    case GOAL_MUSEUM: return f->sv.museum_n;
    case GOAL_REGISTRY: return f->registry_count;
    case GOAL_TRIPS: return s->trips;
    case GOAL_SECRETS: return popcount16(f->secrets_known);
    case GOAL_GOLDS: return f->medals[0];
    case GOAL_MONTHS: return f->plaque_count;
    case GOAL_FESTIVAL: return param >= 0 && param < 4 ? f->stats.festival[param] : 0;
    case GOAL_REFOUNDS: return f->legacy.refounds;
    case GOAL_SPECIAL: return f->legend_month != 0 || f->town.legend2_month != 0 || f->legends_got_n > 0;
    default: return 0;
    }
}

unsigned diary_check(farm *f, const farmdata *fd, int64_t t) {
    if (!f->stats.shiny)
        for (unsigned i = 0; i < f->mon_count; i++)
            if (!farm_mon_is_egg(&f->mons[i]) && town_mon_shiny(&f->mons[i])) f->stats.shiny = true;
    unsigned n = 0;
    for (unsigned k = 0; k < fd->goal_count && k < FARM_GOALS_MAX; k++) {
        const fd_goal *g = &fd->goals[k];
        if (diary_done(f, k) || diary_progress(f, fd, k) < g->target) continue;
        f->goals_done |= 1ull << k;
        farm_rep_add(f, g->rep);
        farm_mail m = {.kind = MAIL_GOAL, .client = -1, .param = (uint8_t)k, .time = t, .money = g->money,
                       .res = g->res, .stars = 1, .qty = g->res >= 0 ? g->qty : 0};
        mail_post(f, &m);
        n++;
    }
    return n;
}

bool diary_has_legend(const farm *f, unsigned species) {
    for (unsigned k = 0; k < f->legends_got_n; k++)
        if (f->legends_got[k] == species) return true;
    return false;
}

void diary_collect(const farm *f, const farmdata *fd, const gamedata *gd, diary_collections *out) {
    memset(out, 0, sizeof(*out));
    // Leggendari: una voce per nome (le forme contano una volta).
    for (unsigned k = 0; k < fd->legend_count; k++) {
        unsigned sp = fd->legends[k];
        const char *name = gd && sp < gd->species_count ? gd->species[sp].name : NULL;
        bool first = true, got = false;
        for (unsigned j = 0; j < k && first; j++) {
            unsigned o = fd->legends[j];
            const char *on = gd && o < gd->species_count ? gd->species[o].name : NULL;
            if (o == sp || (name && on && !strcmp(name, on))) first = false;
        }
        if (!first) continue;
        out->legends.total++;
        for (unsigned j = 0; j < fd->legend_count && !got; j++) {
            unsigned o = fd->legends[j];
            const char *on = gd && o < gd->species_count ? gd->species[o].name : NULL;
            if ((o == sp || (name && on && !strcmp(name, on))) && diary_has_legend(f, o)) got = true;
        }
        out->legends.got += got;
    }
    for (unsigned r = 0; r < fd->res_count; r++) out->museum.total += services_museum_accepts(fd, (int)r);
    out->museum.got = f->sv.museum_n;
    out->bestiary.got = f->beast_count;
    out->registry.got = f->registry_count;
    out->plaques.got = f->plaque_count;
    out->goals.total = fd->goal_count;
    for (unsigned k = 0; k < fd->goal_count; k++) out->goals.got += diary_done(f, k);
}
