// build.c - acquisti, potenziamenti e consumabili (vedi build.h).
#include "build.h"

#include <string.h>

#include "story.h"

const char *build_status_str(build_status s) {
    switch (s) {
    case BUILD_OK: return "OK";
    case BUILD_ARGS: return "Argomenti non validi";
    case BUILD_OWNED: return "Gia' tuo";
    case BUILD_NOT_OWNED: return "Prima va comprato";
    case BUILD_MAX_LEVEL: return "Gia' al livello massimo";
    case BUILD_NO_MONEY: return "₽ insufficienti";
    case BUILD_NO_MATERIALS: return "Mancano i materiali";
    case BUILD_NO_STOCK: return "Niente in magazzino";
    case BUILD_WRONG_PLACE: return "Non si usa qui";
    case BUILD_NOT_CONSUMABLE: return "Non e' un consumabile";
    }
    return "?";
}

static bool valid_place(const farm *f, const farmdata *fd, int place) {
    return place >= 0 && (unsigned)place < fd->place_count && (unsigned)place < f->place_count;
}

build_status build_buy(farm *f, const farmdata *fd, int place) {
    if (!valid_place(f, fd, place)) return BUILD_ARGS;
    farm_place *p = &f->places[place];
    if (p->owned) return BUILD_OWNED;
    uint32_t price = story_place_price(f, fd, place); // -50% per il luogo premio della storia
    if (f->money < (int64_t)price) return BUILD_NO_MONEY;
    f->money -= price;
    if (f->story.discount == place) f->story.discount = -1;
    p->owned = true;
    p->level = 1;
    p->choice = -1;
    farm_rep_add(f, BUILD_BUY_REP);
    return BUILD_OK;
}

const fd_upgrade *build_upgrade_needs(const farmdata *fd, int place, unsigned level) {
    if (place < 0 || (unsigned)place >= fd->place_count || level < 2 || level > FD_MAX_LEVEL) return NULL;
    return &fd->upgrades[fd->places[place].kind][level];
}

uint32_t build_upgrade_price(const farmdata *fd, int place, unsigned level) {
    const fd_upgrade *u = build_upgrade_needs(fd, place, level);
    if (!u) return 0;
    uint32_t base = fd->places[place].price;
    if (base < FD_UPGRADE_MIN_PRICE) base = FD_UPGRADE_MIN_PRICE;
    return (uint32_t)((float)base * u->mult + 0.5f);
}

build_status build_can_upgrade(const farm *f, const farmdata *fd, int place) {
    if (!valid_place(f, fd, place)) return BUILD_ARGS;
    const farm_place *p = &f->places[place];
    if (!p->owned) return BUILD_NOT_OWNED;
    if (p->level >= FD_MAX_LEVEL) return BUILD_MAX_LEVEL;
    unsigned level = p->level + 1u;
    if (f->money < (int64_t)build_upgrade_price(fd, place, level)) return BUILD_NO_MONEY;
    const fd_upgrade *u = build_upgrade_needs(fd, place, level);
    for (unsigned k = 0; k < u->n; k++)
        if (farm_stock_count(&f->stock, u->res[k]) < u->qty[k]) return BUILD_NO_MATERIALS;
    return BUILD_OK;
}

build_status build_upgrade(farm *f, const farmdata *fd, int place) {
    build_status st = build_can_upgrade(f, fd, place);
    if (st != BUILD_OK) return st;
    farm_place *p = &f->places[place];
    unsigned level = p->level + 1u;
    const fd_upgrade *u = build_upgrade_needs(fd, place, level);
    for (unsigned k = 0; k < u->n; k++) farm_stock_take(&f->stock, u->res[k], u->qty[k]);
    f->money -= build_upgrade_price(fd, place, level);
    p->level = (uint8_t)level;
    farm_rep_add(f, level - 1);
    return BUILD_OK;
}

// --- Consumabili ------------------------------------------------------------------------------

typedef enum { USE_BOOST, USE_RARE, USE_REPEL, USE_KIT } use_kind;
typedef struct {
    const char *key;
    use_kind kind;
    unsigned hours;
} use_def;
static const use_def USES[] = {
    {"concime", USE_BOOST, 24}, {"batteria", USE_BOOST, 6}, {"esca", USE_RARE, 12},
    {"semi", USE_RARE, 24},     {"repellente", USE_REPEL, 48}, {"kit", USE_KIT, 72},
};
#define USE_COUNT (sizeof(USES) / sizeof(USES[0]))

static const use_def *use_of(const farmdata *fd, int res) {
    if (res < 0 || (unsigned)res >= fd->res_count || fd->res[res].cat != RES_CONSUMABLE) return NULL;
    for (unsigned k = 0; k < USE_COUNT; k++)
        if (!strcmp(fd->res[res].key, USES[k].key)) return &USES[k];
    return NULL;
}

static bool is_key(const farmdata *fd, int place, const char *key) { return !strcmp(fd->places[place].key, key); }

bool build_use_ok(const farmdata *fd, int place, int res) {
    const use_def *u = use_of(fd, res);
    if (!u || place < 0 || (unsigned)place >= fd->place_count) return false;
    const fd_place *p = &fd->places[place];
    const char *k = fd->res[res].key;
    if (!strcmp(k, "concime")) return p->kind == PLACE_FIELD && p->outdoor;
    if (!strcmp(k, "batteria") || !strcmp(k, "kit")) return p->kind == PLACE_LAB;
    if (!strcmp(k, "esca")) return is_key(fd, place, "lago");
    if (!strcmp(k, "semi")) return is_key(fd, place, "orto") || is_key(fd, place, "prato");
    if (!strcmp(k, "repellente")) return p->kind == PLACE_FIELD && !p->greenhouse; // selvatici solo nei campi
    return false;
}

build_status build_use(farm *f, const farmdata *fd, int place, int res) {
    if (!valid_place(f, fd, place) || res < 0 || (unsigned)res >= fd->res_count) return BUILD_ARGS;
    const use_def *u = use_of(fd, res);
    if (!u) return BUILD_NOT_CONSUMABLE;
    if (!f->places[place].owned) return BUILD_NOT_OWNED;
    if (!build_use_ok(fd, place, res)) return BUILD_WRONG_PLACE;
    if (!farm_stock_take(&f->stock, res, 1)) return BUILD_NO_STOCK;
    farm_place *p = &f->places[place];
    int64_t *until = u->kind == USE_BOOST ? &p->boost_until : u->kind == USE_RARE ? &p->rare_until
                   : u->kind == USE_REPEL ? &p->repel_until : &p->kit_until;
    int64_t from = *until > f->last_seen ? *until : f->last_seen;
    *until = from + (int64_t)u->hours * 60;
    if (u->kind == USE_KIT) p->broken = false; // il Kit ripara anche il guasto in corso
    return BUILD_OK;
}

float build_boost(const farm *f, const farmdata *fd, int place, int64_t t) {
    if (t >= f->places[place].boost_until) return 1.0f;
    return fd->places[place].kind == PLACE_LAB ? BUILD_BOOST_LAB : BUILD_BOOST_FIELD;
}

float build_rare_boost(const farm *f, const farmdata *fd, int place, int64_t t) {
    if (t >= f->places[place].rare_until) return 1.0f;
    return is_key(fd, place, "lago") ? BUILD_RARE_BAIT : BUILD_RARE_SEEDS;
}

float build_rare_base(const farm *f, const farmdata *fd, int place) {
    const fd_place *p = &fd->places[place];
    if (p->kind != PLACE_FIELD || p->greenhouse || !p->rare_n) return 0.0f;
    unsigned lvl = f->places[place].level;
    return lvl >= 5 ? 0.04f : lvl == 4 ? 0.02f : 0.0f;
}
