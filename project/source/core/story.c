// story.c - Storia, profilo del 3DS, titoli e Almanacco (vedi story.h).
#include "story.h"

#include <stdio.h>
#include <string.h>

#include "aura.h"
#include "away.h"
#include "diary.h"
#include "lab.h"
#include "mail.h"
#include "orders.h"
#include "roster.h"

#define SALT_STORY 0x53545259u
#define SALT_BDAY 0x42444159u

// --- Storia -------------------------------------------------------------------------------

static bool cond_ok(const farm *f, const farmdata *fd, const fd_cond *c) {
    return diary_value(f, fd, c->type, c->param) >= c->target;
}

bool story_chapter_ready(const farm *f, const farmdata *fd, unsigned k) {
    if (k >= fd->chapter_count) return false;
    const fd_chapter *ch = &fd->chapters[k];
    for (unsigned i = 0; i < ch->n_cond; i++)
        if (!cond_ok(f, fd, &ch->cond[i])) return false;
    return true;
}

static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

unsigned story_check(farm *f, const farmdata *fd, const gamedata *gd, int64_t t) {
    unsigned n = 0;
    while (f->story.chapters < fd->chapter_count && story_chapter_ready(f, fd, f->story.chapters)) {
        unsigned k = f->story.chapters++;
        const fd_chapter *ch = &fd->chapters[k];
        farm_mail m = {.kind = MAIL_STORY, .client = -1, .param = (uint8_t)k, .time = t, .money = ch->money,
                       .res = ch->res, .stars = 1, .qty = ch->res >= 0 ? ch->qty : 0};
        uint32_t seed = mix((uint32_t)t ^ SALT_STORY ^ k * 0x9E3779B9u);
        if (ch->legend) {
            // Il leggendario garantito: entra subito nella collezione, si ritira dalla lettera.
            unsigned sp = orders_pick_legend(f, fd, gd, seed);
            if (sp) {
                m.species = (uint16_t)sp;
                m.pid = mix(seed ^ 0x4C474E44u);
                if (!diary_has_legend(f, sp) && f->legends_got_n < FARM_LEGENDS_GOT)
                    f->legends_got[f->legends_got_n++] = (uint16_t)sp;
            }
        }
        mail_post(f, &m);
        if (ch->secret) lab_secret_discover(f, fd, seed, SECRET_BY_NOTE, -1, t);
        if (ch->discount >= 0 && (unsigned)ch->discount < f->place_count && !f->places[ch->discount].owned)
            f->story.discount = ch->discount;
        n++;
    }
    return n;
}

uint32_t story_place_price(const farm *f, const farmdata *fd, int place) {
    if (place < 0 || (unsigned)place >= fd->place_count) return 0;
    uint32_t price = fd->places[place].price;
    if (f->story.discount == place) price -= price * STORY_DISCOUNT / 100u;
    return price;
}

// --- Titoli -------------------------------------------------------------------------------

bool story_title_got(const farm *f, unsigned k) { return k < 32 && (f->story.titles >> k & 1); }

unsigned story_titles_check(farm *f, const farmdata *fd) {
    unsigned n = 0;
    for (unsigned k = 0; k < fd->title_count && k < 32; k++) {
        const fd_goal *g = &fd->titles[k];
        if (story_title_got(f, k) || diary_value(f, fd, g->type, g->param) < g->target) continue;
        f->story.titles |= 1u << k;
        n++;
    }
    return n;
}

bool story_set_title(farm *f, const farmdata *fd, int k) {
    if (k < 0) {
        f->story.title = -1;
        return true;
    }
    if ((unsigned)k >= fd->title_count || !story_title_got(f, (unsigned)k)) return false;
    f->story.title = (int8_t)k;
    return true;
}

const char *story_title_name(const farm *f, const farmdata *fd, fd_lang lang) {
    int k = f->story.title;
    if (k < 0 || (unsigned)k >= fd->title_count || !story_title_got(f, (unsigned)k) || lang >= LANG_COUNT)
        return NULL;
    return fd->titles[k].name[lang];
}

// --- Profilo e compleanno -----------------------------------------------------------------

static bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

static unsigned month_days(int y, unsigned m) {
    static const uint8_t D[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && leap(y) ? 29u : D[m - 1];
}

void story_set_name(farm *f, const char *name) {
    size_t n = name ? strlen(name) : 0;
    if (n > FARM_NAME_MAX - 1) {
        n = FARM_NAME_MAX - 1;
        while (n && ((uint8_t)name[n] & 0xC0) == 0x80) n--; // non spezza un carattere UTF-8
    }
    memset(f->story.name, 0, sizeof(f->story.name));
    if (n) memcpy(f->story.name, name, n);
}

bool story_set_profile(farm *f, const char *name, unsigned month, unsigned day) {
    if (month || day) {
        if (month < 1 || month > 12 || day < 1 || day > month_days(2024, month)) return false;
    }
    story_set_name(f, name);
    f->story.bday_month = (uint8_t)month;
    f->story.bday_day = (uint8_t)day;
    return true;
}

bool story_is_birthday(const farm *f, const sim_date *d) {
    unsigned m = f->story.bday_month, day = f->story.bday_day;
    if (!m) {
        sim_date c;
        sim_date_from_minutes(f->created, &c);
        m = (unsigned)c.month;
        day = (unsigned)c.day;
    }
    if (m == 2 && day == 29 && !leap(d->year)) day = 28; // nati il 29 febbraio
    return (unsigned)d->month == m && (unsigned)d->day == day;
}

static void birthday_gift(farm *f, const farmdata *fd, const gamedata *gd, const sim_date *d, int64_t t) {
    uint32_t s = mix(SALT_BDAY ^ (uint32_t)d->year * 2654435761u);
    farm_mail m = {.kind = MAIL_BIRTHDAY, .client = -1, .time = t, .money = STORY_BIRTHDAY_MONEY, .res = -1};
    // Con la ROM un uovo (fascia dell'Agenzia sbloccata), senza una risorsa rara.
    int tier = -1;
    for (int k = 0; k < TIER_COUNT; k++)
        if (roster_tier_reputation((roster_tier)k) <= f->reputation) tier = k;
    unsigned sp = fd->rom && gd && tier >= 0 ? away_base_species_tier(fd, gd, tier, s) : 0;
    if (sp) {
        m.species = (uint16_t)sp;
        m.stars = MAIL_FLAG_EGG;
        m.pid = mix(s ^ 0x45474721u);
    } else {
        m.res = (int16_t)fd_res_find(fd, STORY_BIRTHDAY_RES);
        m.qty = m.res >= 0 ? STORY_BIRTHDAY_QTY : 0;
        m.stars = 1;
    }
    mail_post(f, &m);
}

void story_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep) {
    (void)rep;
    if (t % 60) return;
    story_check(f, fd, gd, t);
    story_titles_check(f, fd);
    almanac_update(f, fd);
    if (t % SIM_MINUTES_PER_DAY) return;
    sim_date d;
    sim_date_from_minutes(t, &d);
    if (story_is_birthday(f, &d) && f->story.bday_year != d.year) {
        f->story.bday_year = (int16_t)d.year;
        birthday_gift(f, fd, gd, &d, t);
    }
}

// --- Almanacco ----------------------------------------------------------------------------

static void set_bit(uint8_t *v, unsigned i) { v[i / 8] |= (uint8_t)(1u << (i % 8)); }
static bool get_bit(const uint8_t *v, unsigned i) { return (v[i / 8] >> (i % 8)) & 1; }

static void note_res(farm *f, int res) {
    if (res >= 0 && res < FARM_STATS_RES) set_bit(f->almanac.res, (unsigned)res);
}

void almanac_note_recipe(farm *f, int recipe) {
    if (recipe >= 0 && recipe < FARM_ALMANAC_RECIPES) set_bit(f->almanac.recipes, (unsigned)recipe);
}

void almanac_update(farm *f, const farmdata *fd) {
    farm_almanac *a = &f->almanac;
    for (unsigned r = 0; r < fd->res_count && r < FARM_STATS_RES; r++)
        if (f->stats.produced[r]) note_res(f, (int)r);
    for (unsigned k = 0; k < f->stock.n; k++)
        if (f->stock.v[k].qty) note_res(f, f->stock.v[k].res);
    for (unsigned p = 0; p < f->place_count && p < 64; p++) {
        if (!f->places[p].owned) continue;
        a->places |= 1ull << p;
        const farm_stock *dep = &f->places[p].deposit;
        for (unsigned k = 0; k < dep->n; k++)
            if (dep->v[k].qty) note_res(f, dep->v[k].res);
    }
    for (unsigned i = 0; i < f->mon_count; i++) {
        const farm_mon *m = &f->mons[i];
        if (farm_mon_is_egg(m)) continue;
        a->traits |= (uint16_t)(farm_traits(m->pid) & ((1u << TRAIT_COUNT) - 1u));
    }
    farm_aura_state au;
    farm_auras(f, fd, &au);
    a->auras |= au.kinds & ~1u;
    for (unsigned c = 0; c < fd->client_count && c < 16; c++)
        if (f->clients[c].points || f->clients[c].reached) a->clients |= (uint16_t)(1u << c);
    for (unsigned k = 0; k < FARM_ORDER_SLOTS; k++)
        if (f->orders[k].kind && f->orders[k].client >= 0 && f->orders[k].client < 16)
            a->clients |= (uint16_t)(1u << f->orders[k].client);
}

static bool beast_seen(const farm *f, unsigned species) {
    for (unsigned k = 0; k < f->beast_count; k++)
        if (f->beasts[k].species == species) return true;
    return false;
}

bool almanac_exists(const farmdata *fd, almanac_kind kind, unsigned idx) {
    switch (kind) {
    case ALM_RES: return idx < fd->res_count && idx < FARM_STATS_RES && fd->res[idx].cat != RES_POKEMON;
    case ALM_RECIPE: return idx < fd->recipe_count && idx < FARM_ALMANAC_RECIPES;
    case ALM_PLACE: return idx < fd->place_count && idx < 64;
    case ALM_TRAIT: return idx < TRAIT_COUNT;
    case ALM_AURA: return idx > AURA_NONE && idx < AURA_COUNT;
    case ALM_WILD: return idx < fd->wild_count;
    case ALM_CLIENT: return idx < fd->client_count && idx < 16;
    default: return false;
    }
}

bool almanac_known(const farm *f, const farmdata *fd, almanac_kind kind, unsigned idx) {
    if (!almanac_exists(fd, kind, idx)) return false;
    const farm_almanac *a = &f->almanac;
    switch (kind) {
    case ALM_RES: return get_bit(a->res, idx);
    case ALM_RECIPE: return get_bit(a->recipes, idx);
    case ALM_PLACE: return (a->places >> idx) & 1;
    case ALM_TRAIT: return (a->traits >> idx) & 1;
    case ALM_AURA: return (a->auras >> idx) & 1;
    case ALM_WILD: return beast_seen(f, fd->wilds[idx].species);
    case ALM_CLIENT: return (a->clients >> idx) & 1;
    default: return false;
    }
}

static unsigned kind_size(const farmdata *fd, almanac_kind kind) {
    switch (kind) {
    case ALM_RES: return fd->res_count;
    case ALM_RECIPE: return fd->recipe_count;
    case ALM_PLACE: return fd->place_count;
    case ALM_TRAIT: return TRAIT_COUNT;
    case ALM_AURA: return AURA_COUNT;
    case ALM_WILD: return fd->wild_count;
    case ALM_CLIENT: return fd->client_count;
    default: return 0;
    }
}

unsigned almanac_total(const farmdata *fd, almanac_kind kind) {
    unsigned n = 0, size = kind_size(fd, kind);
    for (unsigned i = 0; i < size; i++) n += almanac_exists(fd, kind, i);
    return n;
}

unsigned almanac_count(const farm *f, const farmdata *fd, almanac_kind kind) {
    unsigned n = 0, size = kind_size(fd, kind);
    for (unsigned i = 0; i < size; i++) n += almanac_known(f, fd, kind, i);
    return n;
}

unsigned almanac_made_by(const farmdata *fd, int res, int16_t *recipes, unsigned max) {
    unsigned n = 0;
    for (unsigned r = 0; r < fd->recipe_count; r++)
        if (fd->recipes[r].product == res) {
            if (n < max && recipes) recipes[n] = (int16_t)r;
            n++;
        }
    return n;
}

unsigned almanac_used_by(const farmdata *fd, int res, int16_t *recipes, unsigned max) {
    unsigned n = 0;
    for (unsigned r = 0; r < fd->recipe_count; r++)
        for (unsigned i = 0; i < fd->recipes[r].n_in; i++)
            if (fd->recipes[r].in[i].res == res) {
                if (n < max && recipes) recipes[n] = (int16_t)r;
                n++;
                break;
            }
    return n;
}
