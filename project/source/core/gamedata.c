#include "gamedata.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk.h"

// --- Lettura TSV -------------------------------------------------------------

#define MAX_COLS 12

// Divide `line` sui tab (modifica la stringa). Restituisce il numero di colonne.
static int split_tabs(char *line, char **cols) {
    int n = 0;
    line[strcspn(line, "\r\n")] = '\0';
    cols[n++] = line;
    for (char *p = line; *p && n < MAX_COLS; p++) {
        if (*p == '\t') {
            *p = '\0';
            cols[n++] = p + 1;
        }
    }
    return n;
}

static char *dup_str(const char *s) {
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

// Fa crescere un array di `elem` byte fino a contenere l'indice `id`.
static bool ensure_size(void **arr, unsigned *count, unsigned id, size_t elem) {
    if (id < *count) return true;
    unsigned n = *count ? *count : 64;
    while (n <= id) n *= 2;
    void *p = realloc(*arr, n * elem);
    if (!p) return false;
    memset((char *)p + (size_t)*count * elem, 0, (size_t)(n - *count) * elem);
    *arr = p;
    *count = n;
    return true;
}

static FILE *open_in(const char *dir, const char *file) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    return fopen(path, "r");
}

static bool load_names(gd_names *t, const char *dir, const char *file) {
    FILE *f = open_in(dir, file);
    if (!f) return false;
    char line[256], *cols[MAX_COLS];
    while (fgets(line, sizeof(line), f)) {
        if (split_tabs(line, cols) < 2) continue;
        unsigned id = (unsigned)strtoul(cols[0], NULL, 10);
        if (!ensure_size((void **)&t->names, &t->count, id, sizeof(char *))) break;
        free(t->names[id]);
        t->names[id] = dup_str(cols[1]);
    }
    fclose(f);
    return true;
}

static bool load_species(gamedata *gd, const char *dir) {
    FILE *f = open_in(dir, "species.tsv");
    if (!f) return false;
    char line[256], *cols[MAX_COLS];
    while (fgets(line, sizeof(line), f)) {
        int ncols = split_tabs(line, cols);
        if (ncols < 7) continue;
        unsigned id = (unsigned)strtoul(cols[0], NULL, 10);
        if (!ensure_size((void **)&gd->species, &gd->species_count, id, sizeof(gd_species))) break;
        gd_species *s = &gd->species[id];
        free(s->name);
        s->name = dup_str(cols[1]);
        s->growth = (uint8_t)atoi(cols[2]);
        for (int i = 0; i < 3; i++) s->abilities[i] = (uint16_t)atoi(cols[3 + i]);
        s->gender = (uint8_t)atoi(cols[6]);
        s->types[0] = ncols > 7 ? (uint8_t)atoi(cols[7]) : 0;
        s->types[1] = ncols > 8 ? (uint8_t)atoi(cols[8]) : s->types[0];
        s->dex = ncols > 9 ? (uint16_t)atoi(cols[9]) : 0;
    }
    fclose(f);
    return true;
}

bool gamedata_load(gamedata *gd, const char *dir) {
    memset(gd, 0, sizeof(*gd));
    bool ok = load_species(gd, dir) && load_names(&gd->moves, dir, "moves.tsv") &&
              load_names(&gd->items, dir, "items.tsv") &&
              load_names(&gd->abilities, dir, "abilities.tsv");
    if (ok && gd->species_count && (gd->egg_exclude = calloc(gd->species_count, 1))) {
        // Forme che non nascono dalle uova e che i dati della ROM non distinguono.
        FILE *f = open_in(dir, "egg_exclude.tsv");
        char line[128];
        while (f && fgets(line, sizeof(line), f)) {
            unsigned id = (unsigned)strtoul(line, NULL, 10);
            if (id && id < gd->species_count) gd->egg_exclude[id] = 1;
        }
        if (f) fclose(f);
    }
    if (!ok) gamedata_free(gd);
    return ok;
}

static void free_names(gd_names *t) {
    for (unsigned i = 0; i < t->count; i++) free(t->names[i]);
    free(t->names);
}

void gamedata_free(gamedata *gd) {
    for (unsigned i = 0; i < gd->species_count; i++) free(gd->species[i].name);
    free(gd->species);
    free(gd->egg_exclude);
    free_names(&gd->moves);
    free_names(&gd->items);
    free_names(&gd->abilities);
    memset(gd, 0, sizeof(*gd));
}

// --- Ricerca -----------------------------------------------------------------

const gd_species *gd_species_get(const gamedata *gd, unsigned id) {
    if (id >= gd->species_count || !gd->species[id].name) return NULL;
    return &gd->species[id];
}

unsigned gd_species_ability(const gd_species *s, unsigned slot) {
    if (!s || slot > 2) return 0;
    if (slot == 1 && s->abilities[1] == 0) return s->abilities[0];
    return s->abilities[slot];
}

static const char *name_or(const gd_names *t, unsigned id, const char *fallback) {
    return (id < t->count && t->names[id]) ? t->names[id] : fallback;
}

const char *gd_species_name(const gamedata *gd, unsigned id) {
    const gd_species *s = gd_species_get(gd, id);
    return s ? s->name : "???";
}
const char *gd_move_name(const gamedata *gd, unsigned id) { return id ? name_or(&gd->moves, id, "???") : "-"; }
const char *gd_item_name(const gamedata *gd, unsigned id) { return id ? name_or(&gd->items, id, "???") : "-"; }
const char *gd_ability_name(const gamedata *gd, unsigned id) { return id ? name_or(&gd->abilities, id, "???") : "-"; }

// --- Curve di esperienza Gen3 ------------------------------------------------

enum { GROWTH_MEDIUM_FAST, GROWTH_ERRATIC, GROWTH_FLUCTUATING, GROWTH_MEDIUM_SLOW, GROWTH_FAST, GROWTH_SLOW };

static uint32_t exp_for_level(uint8_t growth, int64_t n) {
    if (n <= 1) return 0;
    int64_t n3 = n * n * n, e;
    switch (growth) {
    case GROWTH_ERRATIC:
        if (n <= 50) e = n3 * (100 - n) / 50;
        else if (n <= 68) e = n3 * (150 - n) / 100;
        else if (n <= 98) e = n3 * ((1911 - 10 * n) / 3) / 500;
        else e = n3 * (160 - n) / 100;
        break;
    case GROWTH_FLUCTUATING:
        if (n <= 15) e = n3 * ((n + 1) / 3 + 24) / 50;
        else if (n <= 36) e = n3 * (n + 14) / 50;
        else e = n3 * (n / 2 + 32) / 50;
        break;
    case GROWTH_MEDIUM_SLOW: e = 6 * n3 / 5 - 15 * n * n + 100 * n - 140; break;
    case GROWTH_FAST: e = 4 * n3 / 5; break;
    case GROWTH_SLOW: e = 5 * n3 / 4; break;
    default: e = n3; break;
    }
    return e < 0 ? 0 : (uint32_t)e;
}

uint32_t gd_exp_for_level(uint8_t growth, unsigned level) { return exp_for_level(growth, level > 100 ? 100 : level); }

uint8_t gd_level_from_exp(uint8_t growth, uint32_t exp) {
    uint8_t level = 1;
    while (level < 100 && exp >= exp_for_level(growth, level + 1)) level++;
    return level;
}

// --- Nature ------------------------------------------------------------------
// In inglese come il resto dei dati di gioco (Unbound e' in inglese).

static const char *const NATURES[25] = {
    "Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed",
    "Impish", "Lax", "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest",
    "Mild", "Quiet", "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky",
};

const char *pk_nature_name(uint8_t nature) { return nature < 25 ? NATURES[nature] : "?"; }

const char *pk_type_name(uint8_t type) {
    static const char *const NAMES[18] = {
        "Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
        "???", "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark",
    };
    if (type == PK_TYPE_FAIRY) return "Fairy";
    return type < 18 ? NAMES[type] : "???";
}

// Ball di Unbound (ID del campo "ball" del Pokemon), da PUSE.
const char *pk_ball_name(uint8_t ball) {
    static const char *const BALLS[] = {
        "Master Ball", "Ultra Ball", "Great Ball", "Poke Ball", "Safari Ball", "Net Ball", "Dive Ball",
        "Nest Ball", "Repeat Ball", "Timer Ball", "Luxury Ball", "Premier Ball", "Dusk Ball", "Heal Ball",
        "Quick Ball", "Cherish Ball", "Park Ball", "Fast Ball", "Level Ball", "Lure Ball", "Heavy Ball",
        "Love Ball", "Friend Ball", "Moon Ball", "Sport Ball", "Beast Ball", "Dream Ball",
    };
    return ball < sizeof(BALLS) / sizeof(BALLS[0]) ? BALLS[ball] : "?";
}
