#include "farmdata.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk.h"

#define MAX_COLS 16
#define LINE_MAX_LEN 512

// --- Lettura TSV ------------------------------------------------------------------

typedef struct {
    FILE *f;
    const char *file;
    unsigned line;
    char buf[LINE_MAX_LEN];
    char *cols[MAX_COLS];
    int n;
} tsv;

static bool tsv_open(tsv *t, const char *dir, const char *file) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    memset(t, 0, sizeof(*t));
    t->file = file;
    t->f = fopen(path, "r");
    return t->f != NULL;
}

// Riga successiva non vuota e non di commento, divisa sui tab.
static bool tsv_next(tsv *t) {
    while (fgets(t->buf, sizeof(t->buf), t->f)) {
        t->line++;
        t->buf[strcspn(t->buf, "\r\n")] = '\0';
        if (!t->buf[0] || t->buf[0] == '#') continue;
        t->n = 0;
        t->cols[t->n++] = t->buf;
        for (char *p = t->buf; *p && t->n < MAX_COLS; p++) {
            if (*p == '\t') {
                *p = '\0';
                t->cols[t->n++] = p + 1;
            }
        }
        return true;
    }
    return false;
}

static void tsv_close(tsv *t) {
    if (t->f) fclose(t->f);
    t->f = NULL;
}

static bool fail(farmdata *fd, const tsv *t, const char *fmt, ...) {
    if (fd->error[0]) return false;
    char msg[120];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    if (t) snprintf(fd->error, sizeof(fd->error), "%s:%u: %s", t->file, t->line, msg);
    else snprintf(fd->error, sizeof(fd->error), "%s", msg);
    return false;
}

static bool grow(void **arr, unsigned count, size_t elem) {
    // Capacita' a potenze di 2: realloc solo quando count la raggiunge.
    if (count && (count & (count - 1))) return true;
    void *p = realloc(*arr, (count ? count * 2 : 8) * elem);
    if (!p) return false;
    *arr = p;
    return true;
}

static void copy_key(char out[FD_KEY], const char *s) { snprintf(out, FD_KEY, "%s", s); }
static void copy_name(char out[FD_NAME], const char *s) { snprintf(out, FD_NAME, "%s", s); }

static int stat_from(const char *s) {
    static const char *const N[] = {"ATK", "DEF", "SPE", "SPA", "SPD"};
    for (int i = 0; i < 5; i++)
        if (!strcmp(s, N[i])) return PK_ATK + i;
    return -1;
}

static int type_from(const char *s) {
    for (int t = 0; t < 32; t++)
        if (strcmp(pk_type_name((uint8_t)t), "???") && !strcmp(pk_type_name((uint8_t)t), s)) return t;
    return -1;
}

static bool parse_types(const char *s, uint32_t *mask) {
    *mask = 0;
    if (!strcmp(s, "-")) return true;
    char buf[128];
    snprintf(buf, sizeof(buf), "%s", s);
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        int t = type_from(tok);
        if (t < 0) return false;
        *mask |= 1u << t;
    }
    return true;
}

static int season_from(const char *s) {
    for (int i = 0; i < SEASON_COUNT; i++)
        if (!strcmp(s, fd_season_name((fd_season)i))) return i;
    return -1;
}

// --- Tabelle ------------------------------------------------------------------------

static bool load_places(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "luoghi.tsv")) return fail(fd, NULL, "luoghi.tsv mancante");
    while (tsv_next(&t)) {
        if (t.n < 10) return tsv_close(&t), fail(fd, &t, "servono 10 colonne");
        if (fd_place_find(fd, t.cols[0]) >= 0) return tsv_close(&t), fail(fd, &t, "chiave doppia %s", t.cols[0]);
        if (!grow((void **)&fd->places, fd->place_count, sizeof(fd_place))) return tsv_close(&t), false;
        fd_place *p = &fd->places[fd->place_count];
        memset(p, 0, sizeof(*p));
        copy_key(p->key, t.cols[0]);
        if (!strcmp(t.cols[1], "campo")) p->kind = PLACE_FIELD;
        else if (!strcmp(t.cols[1], "lab")) p->kind = PLACE_LAB;
        else if (!strcmp(t.cols[1], "servizio")) p->kind = PLACE_SERVICE;
        else return tsv_close(&t), fail(fd, &t, "tipo di luogo %s", t.cols[1]);
        p->stat = (int8_t)stat_from(t.cols[2]);
        if (!parse_types(t.cols[3], &p->types)) return tsv_close(&t), fail(fd, &t, "tipo sconosciuto in %s", t.cols[3]);
        p->price = (uint32_t)strtoul(t.cols[4], NULL, 10);
        p->outdoor = atoi(t.cols[5]) != 0;
        p->day_mult = strtof(t.cols[6], NULL);
        p->night_mult = strtof(t.cols[7], NULL);
        copy_name(p->name[LANG_IT], t.cols[8]);
        copy_name(p->name[LANG_EN], t.cols[9]);
        p->greenhouse = p->kind == PLACE_FIELD && !strcmp(p->key, "serra");
        fd->place_count++;
    }
    tsv_close(&t);
    return fd->place_count > 0 || fail(fd, NULL, "luoghi.tsv vuoto");
}

static fd_flavor flavor_from(const char *s) {
    static const char *const N[] = {"-", "piccante", "aspro", "dolce", "secco", "amaro", "neutro", "scelto"};
    for (int i = 0; i < 8; i++)
        if (!strcmp(s, N[i])) return (fd_flavor)i;
    return FLAVOR_NONE;
}

static bool load_res(farmdata *fd, const char *dir) {
    static const char *const CATS[] = {"grezza", "prodotto", "cibo", "strumento", "consumabile", "oggetto", "ball", "pokemon", "decorazione"};
    tsv t;
    if (!tsv_open(&t, dir, "risorse.tsv")) return fail(fd, NULL, "risorse.tsv mancante");
    while (tsv_next(&t)) {
        if (t.n < 11) return tsv_close(&t), fail(fd, &t, "servono 11 colonne");
        if (fd_res_find(fd, t.cols[0]) >= 0) return tsv_close(&t), fail(fd, &t, "chiave doppia %s", t.cols[0]);
        if (!grow((void **)&fd->res, fd->res_count, sizeof(fd_res))) return tsv_close(&t), false;
        fd_res *r = &fd->res[fd->res_count];
        memset(r, 0, sizeof(*r));
        copy_key(r->key, t.cols[0]);
        int cat = -1;
        for (int i = 0; i < (int)(sizeof(CATS) / sizeof(CATS[0])); i++)
            if (!strcmp(t.cols[1], CATS[i])) cat = i;
        if (cat < 0) return tsv_close(&t), fail(fd, &t, "categoria %s", t.cols[1]);
        r->cat = (fd_res_cat)cat;
        r->price = (uint32_t)strtoul(t.cols[2], NULL, 10);
        r->demand = (uint16_t)strtoul(t.cols[3], NULL, 10);
        r->place = -1;
        if (strcmp(t.cols[4], "-")) {
            r->place = (int16_t)fd_place_find(fd, t.cols[4]);
            if (r->place < 0 || fd->places[r->place].kind != PLACE_FIELD)
                return tsv_close(&t), fail(fd, &t, "campo sconosciuto %s", t.cols[4]);
        }
        r->level = (uint8_t)atoi(t.cols[5]);
        r->rate = strtof(t.cols[6], NULL);
        if (r->cat == RES_RAW && (r->place < 0 || r->rate <= 0 || r->level < 1 || r->level > FD_MAX_LEVEL))
            return tsv_close(&t), fail(fd, &t, "risorsa grezza senza campo, livello o resa");
        r->flavor = flavor_from(t.cols[7]);
        r->energy = (uint8_t)atoi(t.cols[8]);
        copy_name(r->name[LANG_IT], t.cols[9]);
        copy_name(r->name[LANG_EN], t.cols[10]);
        fd->res_count++;
    }
    tsv_close(&t);
    return fd->res_count > 0 || fail(fd, NULL, "risorse.tsv vuoto");
}

// ricette.tsv (obbligatorio) e ricette_segrete.tsv (facoltativo): stesso formato.
static bool load_recipes_file(farmdata *fd, const char *dir, bool secret) {
    tsv t;
    if (!tsv_open(&t, dir, secret ? "ricette_segrete.tsv" : "ricette.tsv"))
        return secret ? true : fail(fd, NULL, "ricette.tsv mancante");
    while (tsv_next(&t)) {
        if (t.n < 6) return tsv_close(&t), fail(fd, &t, "servono 6 colonne");
        if (!grow((void **)&fd->recipes, fd->recipe_count, sizeof(fd_recipe))) return tsv_close(&t), false;
        fd_recipe *r = &fd->recipes[fd->recipe_count];
        memset(r, 0, sizeof(*r));
        r->product = (int16_t)fd_res_find(fd, t.cols[0]);
        if (r->product < 0) return tsv_close(&t), fail(fd, &t, "prodotto sconosciuto %s", t.cols[0]);
        r->qty = (uint8_t)atoi(t.cols[1]);
        r->place = (int16_t)fd_place_find(fd, t.cols[2]);
        if (r->place < 0 || fd->places[r->place].kind != PLACE_LAB)
            return tsv_close(&t), fail(fd, &t, "laboratorio sconosciuto %s", t.cols[2]);
        r->level = (uint8_t)atoi(t.cols[3]);
        r->hours = strtof(t.cols[4], NULL);
        if (r->qty < 1 || r->hours <= 0 || r->level < 1 || r->level > FD_MAX_LEVEL)
            return tsv_close(&t), fail(fd, &t, "quantita', livello o ore non validi");
        char buf[160];
        snprintf(buf, sizeof(buf), "%s", t.cols[5]);
        for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
            char *colon = strchr(tok, ':');
            if (!colon || r->n_in >= FD_RECIPE_IN) return tsv_close(&t), fail(fd, &t, "ingrediente %s", tok);
            *colon = '\0';
            int res = fd_res_find(fd, tok);
            int qty = atoi(colon + 1);
            if (res < 0 || qty < 1 || qty > 255) return tsv_close(&t), fail(fd, &t, "ingrediente %s", tok);
            r->in[r->n_in].res = (int16_t)res;
            r->in[r->n_in].qty = (uint8_t)qty;
            r->n_in++;
        }
        if (!r->n_in) return tsv_close(&t), fail(fd, &t, "ricetta senza ingredienti");
        r->secret = -1;
        if (secret) {
            if (fd->secret_count >= FD_SECRETS_MAX) return tsv_close(&t), fail(fd, &t, "troppe ricette segrete");
            if (fd_recipe_find(fd, r->place, r->product) >= 0)
                return tsv_close(&t), fail(fd, &t, "%s ha gia' una ricetta", t.cols[0]);
            r->secret = (int8_t)fd->secret_count;
            fd->secrets[fd->secret_count++] = (int16_t)fd->recipe_count;
        }
        fd->recipe_count++;
    }
    tsv_close(&t);
    return true;
}

static bool load_recipes(farmdata *fd, const char *dir) {
    return load_recipes_file(fd, dir, false) && load_recipes_file(fd, dir, true);
}

static bool load_talents(farmdata *fd, const char *dir, const gamedata *gd) {
    tsv t;
    if (!tsv_open(&t, dir, "talenti.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 4) return tsv_close(&t), fail(fd, &t, "servono 4 colonne");
        int place = fd_place_find(fd, t.cols[1]);
        int res = strcmp(t.cols[2], "*") ? fd_res_find(fd, t.cols[2]) : -1;
        if (place < 0 || (strcmp(t.cols[2], "*") && res < 0)) return tsv_close(&t), fail(fd, &t, "luogo o risorsa");
        float mult = strtof(t.cols[3], NULL);
        if (!gd) continue;
        // Una riga per ogni forma della specie (stesso nome, ID diversi).
        for (unsigned id = 1; id < gd->species_count; id++) {
            const char *name = gd->species[id].name;
            if (!name || strcmp(name, t.cols[0])) continue;
            if (!grow((void **)&fd->talents, fd->talent_count, sizeof(fd_talent))) return tsv_close(&t), false;
            fd->talents[fd->talent_count++] = (fd_talent){(uint16_t)id, (int16_t)place, (int16_t)res, mult};
        }
    }
    tsv_close(&t);
    return true;
}

// Selvatici dei campi: specie (nome inglese), peso e livelli. Senza gamedata la tabella resta vuota.
static bool load_wilds(farmdata *fd, const char *dir, const gamedata *gd) {
    tsv t;
    if (!tsv_open(&t, dir, "selvatici.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 5) return tsv_close(&t), fail(fd, &t, "servono 5 colonne");
        int place = fd_place_find(fd, t.cols[0]);
        if (place < 0 || fd->places[place].kind != PLACE_FIELD || fd->places[place].greenhouse)
            return tsv_close(&t), fail(fd, &t, "campo sconosciuto %s", t.cols[0]);
        int w = atoi(t.cols[2]), lo = atoi(t.cols[3]), hi = atoi(t.cols[4]);
        if (w < 1 || w > 255 || lo < 1 || hi < lo || hi > 100) return tsv_close(&t), fail(fd, &t, "peso o livelli");
        if (!gd) continue;
        unsigned id = 1;
        while (id < gd->species_count && (!gd->species[id].name || strcmp(gd->species[id].name, t.cols[1]))) id++;
        if (id >= gd->species_count) return tsv_close(&t), fail(fd, &t, "specie sconosciuta %s", t.cols[1]);
        if (!grow((void **)&fd->wilds, fd->wild_count, sizeof(fd_wild))) return tsv_close(&t), false;
        fd->wilds[fd->wild_count++] = (fd_wild){(int16_t)place, (uint16_t)id, (uint8_t)w, (uint8_t)lo, (uint8_t)hi};
    }
    tsv_close(&t);
    return true;
}

static bool load_seasons(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "stagioni.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 3) return tsv_close(&t), fail(fd, &t, "servono 3 colonne");
        int res = fd_res_find(fd, t.cols[0]);
        int place = res < 0 ? fd_place_find(fd, t.cols[0]) : -1;
        int season = season_from(t.cols[1]);
        if ((res < 0 && place < 0) || season < 0) return tsv_close(&t), fail(fd, &t, "voce o stagione");
        if (!grow((void **)&fd->seasons, fd->season_count, sizeof(fd_season_fx))) return tsv_close(&t), false;
        fd->seasons[fd->season_count++] =
            (fd_season_fx){(int16_t)res, (int16_t)place, (fd_season)season, strtof(t.cols[2], NULL)};
    }
    tsv_close(&t);
    return true;
}

static bool parse_places(farmdata *fd, const char *s, uint64_t *mask) {
    *mask = 0;
    if (!strcmp(s, "*")) {
        *mask = ~0ull;
        return true;
    }
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", s);
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        int p = fd_place_find(fd, tok);
        if (p < 0) return false;
        *mask |= 1ull << p;
    }
    return true;
}

static bool load_tools(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "strumenti.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 8) return tsv_close(&t), fail(fd, &t, "servono 8 colonne");
        int res = fd_res_find(fd, t.cols[0]);
        if (res < 0 || fd_tool_for(fd, res)) return tsv_close(&t), fail(fd, &t, "strumento %s", t.cols[0]);
        if (!grow((void **)&fd->tools, fd->tool_count, sizeof(fd_tool))) return tsv_close(&t), false;
        fd_tool *tl = &fd->tools[fd->tool_count];
        memset(tl, 0, sizeof(*tl));
        tl->res = (int16_t)res;
        tl->hours = (uint16_t)atoi(t.cols[1]);
        if (!tl->hours || !parse_places(fd, t.cols[2], &tl->places))
            return tsv_close(&t), fail(fd, &t, "ore o luoghi non validi");
        tl->prod = strtof(t.cols[3], NULL);
        tl->drain = strtof(t.cols[4], NULL);
        tl->friend = strtof(t.cols[5], NULL);
        tl->rare = strtof(t.cols[6], NULL);
        if (!strcmp(t.cols[7], "lanterna")) tl->fx = TOOL_FX_LANTERN;
        else if (!strcmp(t.cols[7], "inverno")) tl->fx = TOOL_FX_WINTER;
        else if (strcmp(t.cols[7], "-")) return tsv_close(&t), fail(fd, &t, "effetto %s", t.cols[7]);
        fd->tool_count++;
    }
    tsv_close(&t);
    return true;
}

static bool load_work_moves(farmdata *fd, const char *dir, const gamedata *gd) {
    tsv t;
    if (!tsv_open(&t, dir, "mosse_lavoro.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 2) return tsv_close(&t), fail(fd, &t, "servono 2 colonne");
        uint64_t places;
        if (!parse_places(fd, t.cols[1], &places) || places == ~0ull)
            return tsv_close(&t), fail(fd, &t, "luoghi %s", t.cols[1]);
        if (!gd) continue;
        unsigned move = 0;
        for (unsigned id = 1; id < gd->moves.count && !move; id++)
            if (gd->moves.names[id] && !strcmp(gd->moves.names[id], t.cols[0])) move = id;
        if (!move) return tsv_close(&t), fail(fd, &t, "mossa sconosciuta %s", t.cols[0]);
        if (!grow((void **)&fd->work_moves, fd->work_move_count, sizeof(fd_work_move))) return tsv_close(&t), false;
        fd->work_moves[fd->work_move_count++] = (fd_work_move){(uint16_t)move, places};
    }
    tsv_close(&t);
    return true;
}

// Nomi che Unbound non conosce si contano e si saltano: l'elenco copre tutte le generazioni.
// Aura: -, sole, pioggia, meteo, stagione, sorpresa, terme, fatica, amicizia, agenzia,
// luogo:<chiave>:<moltiplicatore>, notte:<chiave>, rare:<chiave>.
static bool parse_aura(const farmdata *fd, const char *s, fd_aura *a) {
    static const char *const SIMPLE[] = {"-", "sole", "pioggia", "meteo", "stagione", "sorpresa"};
    static const fd_aura_kind SIMPLE_K[] = {AURA_NONE, AURA_SUN, AURA_RAIN, AURA_CALM, AURA_SEASON, AURA_SURPRISE};
    memset(a, 0, sizeof(*a));
    a->place = -1;
    a->mult = 1.0f;
    for (unsigned i = 0; i < 6; i++)
        if (!strcmp(s, SIMPLE[i])) return a->kind = SIMPLE_K[i], true;
    if (!strcmp(s, "terme")) return a->kind = AURA_SPA, true;
    if (!strcmp(s, "fatica")) return a->kind = AURA_STAMINA, true;
    if (!strcmp(s, "amicizia")) return a->kind = AURA_FRIENDS, true;
    if (!strcmp(s, "agenzia")) return a->kind = AURA_AGENCY, true;
    char buf[64];
    snprintf(buf, sizeof(buf), "%s", s);
    char *kind = strtok(buf, ":"), *place = strtok(NULL, ":"), *mult = strtok(NULL, ":");
    if (!kind || !place) return false;
    a->place = (int16_t)fd_place_find(fd, place);
    if (a->place < 0) return false;
    if (!strcmp(kind, "luogo") && mult) return a->kind = AURA_PLACE, a->mult = strtof(mult, NULL), a->mult > 0;
    if (!strcmp(kind, "notte")) return a->kind = AURA_NIGHT, true;
    if (!strcmp(kind, "rare")) return a->kind = AURA_RARE, true;
    return false;
}

static bool load_legends(farmdata *fd, const char *dir, const gamedata *gd) {
    tsv t;
    if (!tsv_open(&t, dir, "leggendari.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        fd_aura aura;
        if (!parse_aura(fd, t.n > 1 ? t.cols[1] : "-", &aura)) return tsv_close(&t), fail(fd, &t, "aura sconosciuta");
        if (!gd) continue;
        bool found = false;
        for (unsigned id = 1; id < gd->species_count; id++) {
            if (!gd->species[id].name || strcmp(gd->species[id].name, t.cols[0])) continue;
            found = true;
            if (!grow((void **)&fd->legends, fd->legend_count, sizeof(uint16_t)) ||
                !grow((void **)&fd->legend_auras, fd->legend_count, sizeof(fd_aura)))
                return tsv_close(&t), false;
            fd->legend_auras[fd->legend_count] = aura;
            fd->legends[fd->legend_count++] = (uint16_t)id;
        }
        if (!found) fd->legend_unknown++;
    }
    tsv_close(&t);
    return true;
}

// chiave  reputazione  tipi richiesti  tipi delle uova  bottino (chiave:peso,...)  nome_it  nome_en
static bool load_regions(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "regioni.tsv")) return true; // facoltativo: senza, niente esplorazioni
    while (tsv_next(&t)) {
        if (t.n < 7) return tsv_close(&t), fail(fd, &t, "servono 7 colonne");
        if (!grow((void **)&fd->regions, fd->region_count, sizeof(fd_region))) return tsv_close(&t), false;
        fd_region *r = &fd->regions[fd->region_count];
        memset(r, 0, sizeof(*r));
        copy_key(r->key, t.cols[0]);
        r->reputation = (uint8_t)atoi(t.cols[1]);
        if (!parse_types(t.cols[2], &r->types) || !parse_types(t.cols[3], &r->egg_types))
            return tsv_close(&t), fail(fd, &t, "tipo sconosciuto");
        char buf[256];
        snprintf(buf, sizeof(buf), "%s", t.cols[4]);
        for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
            char *colon = strchr(tok, ':');
            if (!colon || r->loot_count >= FD_LOOT_MAX) return tsv_close(&t), fail(fd, &t, "bottino %s", tok);
            *colon = '\0';
            int res = fd_res_find(fd, tok);
            if (res < 0) return tsv_close(&t), fail(fd, &t, "risorsa sconosciuta %s", tok);
            r->loot[r->loot_count] = (int16_t)res;
            r->weight[r->loot_count++] = (uint8_t)atoi(colon + 1);
        }
        if (!r->loot_count) return tsv_close(&t), fail(fd, &t, "bottino vuoto");
        copy_name(r->name[LANG_IT], t.cols[5]);
        copy_name(r->name[LANG_EN], t.cols[6]);
        fd->region_count++;
    }
    tsv_close(&t);
    return true;
}

// Una specie per riga; vale la prima forma con quel nome (quella con l'ID piu' basso).
static bool load_fossils(farmdata *fd, const char *dir, const gamedata *gd) {
    tsv t;
    if (!tsv_open(&t, dir, "fossili.tsv")) return true; // facoltativo: senza, il laboratorio e' chiuso
    while (tsv_next(&t)) {
        unsigned found = 0;
        for (unsigned id = 1; gd && id < gd->species_count && !found; id++)
            if (gd->species[id].name && !strcmp(gd->species[id].name, t.cols[0])) found = id;
        if (!found) {
            fd->fossil_unknown++;
            continue;
        }
        if (!grow((void **)&fd->fossils, fd->fossil_count, sizeof(uint16_t))) return tsv_close(&t), false;
        fd->fossils[fd->fossil_count++] = (uint16_t)found;
    }
    tsv_close(&t);
    return true;
}

static bool load_clients(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "clienti.tsv")) return true; // facoltativo: senza, niente ordini
    while (tsv_next(&t)) {
        if (t.n < 6) return tsv_close(&t), fail(fd, &t, "servono 6 colonne");
        if (fd->client_count >= FD_CLIENTS_MAX) return tsv_close(&t), fail(fd, &t, "troppi clienti");
        if (!grow((void **)&fd->clients, fd->client_count, sizeof(fd_client))) return tsv_close(&t), false;
        fd_client *c = &fd->clients[fd->client_count];
        memset(c, 0, sizeof(*c));
        copy_key(c->key, t.cols[0]);
        if (!strcmp(t.cols[1], "speciale")) c->special = true;
        else if (strcmp(t.cols[1], "normale")) return tsv_close(&t), fail(fd, &t, "tipo %s", t.cols[1]);
        c->reputation = (uint8_t)atoi(t.cols[2]);
        char buf[256];
        snprintf(buf, sizeof(buf), "%s", t.cols[3]);
        for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
            int res = fd_res_find(fd, tok);
            if (res < 0 || c->pref_count >= FD_CLIENT_PREFS) return tsv_close(&t), fail(fd, &t, "prodotto %s", tok);
            c->prefs[c->pref_count++] = (int16_t)res;
        }
        if (!c->pref_count) return tsv_close(&t), fail(fd, &t, "nessun prodotto");
        copy_name(c->name[LANG_IT], t.cols[4]);
        copy_name(c->name[LANG_EN], t.cols[5]);
        fd->client_count++;
    }
    tsv_close(&t);
    return true;
}

static bool load_gazette(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "gazzetta.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 3) return tsv_close(&t), fail(fd, &t, "servono 3 colonne");
        bool tip = !strcmp(t.cols[0], "consiglio");
        if (!tip && strcmp(t.cols[0], "notizia")) return tsv_close(&t), fail(fd, &t, "tipo %s", t.cols[0]);
        fd_text **arr = tip ? &fd->tips : &fd->news;
        unsigned *n = tip ? &fd->tip_count : &fd->news_count;
        if (!grow((void **)arr, *n, sizeof(fd_text))) return tsv_close(&t), false;
        fd_text *x = &(*arr)[*n];
        snprintf(x->text[LANG_IT], FD_TEXT, "%s", t.cols[1]);
        snprintf(x->text[LANG_EN], FD_TEXT, "%s", t.cols[2]);
        (*n)++;
    }
    tsv_close(&t);
    return true;
}

static bool load_works(farmdata *fd, const char *dir) {
    static const char *const FX[WORK_FX_COUNT] = {"esplorazioni", "molo", "produzione", "sole", "attrattiva", "salute"};
    tsv t;
    if (!tsv_open(&t, dir, "opere.tsv")) return true; // facoltativo: senza, niente opere
    while (tsv_next(&t)) {
        if (t.n < 7) return tsv_close(&t), fail(fd, &t, "servono 7 colonne");
        if (fd->work_count >= FD_WORKS_MAX) return tsv_close(&t), fail(fd, &t, "troppe opere");
        if (!grow((void **)&fd->works, fd->work_count, sizeof(fd_work))) return tsv_close(&t), false;
        fd_work *w = &fd->works[fd->work_count];
        memset(w, 0, sizeof(*w));
        copy_key(w->key, t.cols[0]);
        int fx = -1;
        for (int k = 0; k < WORK_FX_COUNT; k++)
            if (!strcmp(t.cols[1], FX[k])) fx = k;
        if (fx < 0) return tsv_close(&t), fail(fd, &t, "effetto %s", t.cols[1]);
        w->fx = (fd_work_fx)fx;
        w->value = (float)atof(t.cols[2]);
        if (w->value <= 0) return tsv_close(&t), fail(fd, &t, "valore %s", t.cols[2]);
        char buf[256];
        if (strcmp(t.cols[3], "-")) {
            snprintf(buf, sizeof(buf), "%s", t.cols[3]);
            for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
                int p = fd_place_find(fd, tok);
                if (p < 0 || p >= 64) return tsv_close(&t), fail(fd, &t, "luogo %s", tok);
                w->places |= 1ull << p;
            }
        }
        snprintf(buf, sizeof(buf), "%s", t.cols[4]);
        for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
            char *colon = strchr(tok, ':');
            if (!colon || w->n >= FD_WORK_NEEDS) return tsv_close(&t), fail(fd, &t, "richiesta %s", tok);
            *colon = '\0';
            int res = fd_res_find(fd, tok);
            int qty = atoi(colon + 1);
            if (res < 0 || qty <= 0 || qty > 60000) return tsv_close(&t), fail(fd, &t, "richiesta %s", tok);
            w->res[w->n] = (int16_t)res;
            w->qty[w->n++] = (uint16_t)qty;
        }
        if (!w->n) return tsv_close(&t), fail(fd, &t, "nessuna richiesta");
        copy_name(w->name[LANG_IT], t.cols[5]);
        copy_name(w->name[LANG_EN], t.cols[6]);
        fd->work_count++;
    }
    tsv_close(&t);
    return true;
}

static bool load_rare(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "rare.tsv")) return true; // facoltativo: senza, niente risorse rare
    while (tsv_next(&t)) {
        if (t.n < 2) return tsv_close(&t), fail(fd, &t, "servono 2 colonne");
        int p = fd_place_find(fd, t.cols[0]);
        if (p < 0 || fd->places[p].kind != PLACE_FIELD || fd->places[p].greenhouse)
            return tsv_close(&t), fail(fd, &t, "campo %s", t.cols[0]);
        fd_place *pl = &fd->places[p];
        pl->rare_n = 0;
        char buf[256];
        snprintf(buf, sizeof(buf), "%s", t.cols[1]);
        for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
            char *colon = strchr(tok, ':');
            if (!colon || pl->rare_n >= FD_RARE_MAX) return tsv_close(&t), fail(fd, &t, "risorsa rara %s", tok);
            *colon = '\0';
            int res = fd_res_find(fd, tok), w = atoi(colon + 1);
            if (res < 0 || w <= 0 || w > 255) return tsv_close(&t), fail(fd, &t, "risorsa rara %s", tok);
            pl->rare[pl->rare_n] = (int16_t)res;
            pl->rare_w[pl->rare_n++] = (uint8_t)w;
        }
    }
    tsv_close(&t);
    return true;
}

static bool load_upgrades(farmdata *fd, const char *dir) {
    static const float MULT[FD_MAX_LEVEL + 1] = {0, 0, 0.6f, 1.2f, 2.5f, 5.0f};
    for (unsigned k = 0; k < 3; k++)
        for (unsigned l = 0; l <= FD_MAX_LEVEL; l++) fd->upgrades[k][l] = (fd_upgrade){.mult = MULT[l]};
    tsv t;
    if (!tsv_open(&t, dir, "potenziamenti.tsv")) return true; // facoltativo: solo ₽
    while (tsv_next(&t)) {
        if (t.n < 4) return tsv_close(&t), fail(fd, &t, "servono 4 colonne");
        int level = atoi(t.cols[0]);
        int kind = !strcmp(t.cols[1], "campo") ? PLACE_FIELD : !strcmp(t.cols[1], "lab") ? PLACE_LAB
                 : !strcmp(t.cols[1], "servizio") ? PLACE_SERVICE : -1;
        if (level < 2 || level > FD_MAX_LEVEL || kind < 0) return tsv_close(&t), fail(fd, &t, "livello o tipo");
        fd_upgrade *u = &fd->upgrades[kind][level];
        memset(u, 0, sizeof(*u));
        u->mult = (float)atof(t.cols[2]);
        if (u->mult < 0) return tsv_close(&t), fail(fd, &t, "prezzo %s", t.cols[2]);
        if (strcmp(t.cols[3], "-")) {
            char buf[256];
            snprintf(buf, sizeof(buf), "%s", t.cols[3]);
            for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
                char *colon = strchr(tok, ':');
                if (!colon || u->n >= FD_UPGRADE_NEEDS) return tsv_close(&t), fail(fd, &t, "materiale %s", tok);
                *colon = '\0';
                int res = fd_res_find(fd, tok), q = atoi(colon + 1);
                if (res < 0 || q <= 0 || q > 60000) return tsv_close(&t), fail(fd, &t, "materiale %s", tok);
                u->res[u->n] = (int16_t)res;
                u->qty[u->n++] = (uint16_t)q;
            }
        }
    }
    tsv_close(&t);
    return true;
}

static bool load_decors(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "decorazioni.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 4) return tsv_close(&t), fail(fd, &t, "servono 4 colonne");
        int res = fd_res_find(fd, t.cols[0]);
        if (res < 0 || fd->res[res].cat != RES_DECOR) return tsv_close(&t), fail(fd, &t, "decorazione %s", t.cols[0]);
        if (!grow((void **)&fd->decors, fd->decor_count, sizeof(fd_decor))) return tsv_close(&t), false;
        fd_decor *d = &fd->decors[fd->decor_count];
        d->res = (int16_t)res;
        int a = atoi(t.cols[1]);
        if (a < 0 || a > 255) return tsv_close(&t), fail(fd, &t, "attrattiva %s", t.cols[1]);
        d->attract = (uint8_t)a;
        if (!strcmp(t.cols[2], "-")) d->fx = DECOR_FX_NONE;
        else if (!strcmp(t.cols[2], "lampione")) d->fx = DECOR_FX_LAMP;
        else if (!strcmp(t.cols[2], "spaventapasseri")) d->fx = DECOR_FX_SCARECROW;
        else return tsv_close(&t), fail(fd, &t, "effetto %s", t.cols[2]);
        d->price = (uint32_t)strtoul(t.cols[3], NULL, 10);
        fd->decor_count++;
    }
    tsv_close(&t);
    return true;
}

static const char *const GOAL_TYPES[GOAL_TYPE_COUNT] = {
    "produci", "stelle3", "partite", "ordini", "schiuse", "livello", "luoghi", "reputazione", "guadagno",
    "leggendari", "cromatico", "bestiario", "museo", "registro", "viaggi", "segrete", "ori", "mese", "festa",
    "rifondazioni", "speciale"};
static const char *const FESTIVAL_KEYS[4] = {"fiori", "raccolto", "lanterne", "neve"};

// Condizione: tipo, parametro (risorsa, luogo o festa; - = nessuno), quantita'. NULL = valida.
static const char *parse_cond(const farmdata *fd, const char *type_s, const char *param_s, const char *qty_s,
                              fd_cond *c) {
    static char err[64];
    int type = -1;
    for (unsigned k = 0; k < GOAL_TYPE_COUNT; k++)
        if (!strcmp(type_s, GOAL_TYPES[k])) type = (int)k;
    if (type < 0) return snprintf(err, sizeof(err), "tipo %s", type_s), err;
    c->type = (uint8_t)type;
    c->param = -1;
    if (strcmp(param_s, "-")) {
        int p = type == GOAL_PRODUCE ? fd_res_find(fd, param_s) : type == GOAL_LEVEL ? fd_place_find(fd, param_s) : -1;
        for (unsigned k = 0; k < 4 && type == GOAL_FESTIVAL; k++)
            if (!strcmp(param_s, FESTIVAL_KEYS[k])) p = (int)k;
        if (p < 0) return snprintf(err, sizeof(err), "parametro %s", param_s), err;
        c->param = (int16_t)p;
    } else if (type == GOAL_PRODUCE || type == GOAL_FESTIVAL) {
        return "manca il parametro";
    }
    c->target = (uint32_t)strtoul(qty_s, NULL, 10);
    if (!c->target) return "quantita'";
    return NULL;
}

// Obiettivi: chiave, tipo, parametro (risorsa o luogo, - = nessuno), quantita', ₽, reputazione,
// risorsa in premio (chiave:quantita' o -), nome_it, nome_en.
static bool load_goals(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "obiettivi.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 9) return tsv_close(&t), fail(fd, &t, "servono 9 colonne");
        if (fd->goal_count >= FD_GOALS_MAX) return tsv_close(&t), fail(fd, &t, "troppi obiettivi");
        if (fd_goal_find(fd, t.cols[0]) >= 0) return tsv_close(&t), fail(fd, &t, "obiettivo doppio %s", t.cols[0]);
        if (!grow((void **)&fd->goals, fd->goal_count, sizeof(fd_goal))) return tsv_close(&t), false;
        fd_goal *g = &fd->goals[fd->goal_count];
        memset(g, 0, sizeof(*g));
        snprintf(g->key, sizeof(g->key), "%s", t.cols[0]);
        fd_cond c;
        const char *err = parse_cond(fd, t.cols[1], t.cols[2], t.cols[3], &c);
        if (err) return tsv_close(&t), fail(fd, &t, "%s", err);
        g->type = c.type;
        g->param = c.param;
        g->target = c.target;
        g->money = (uint32_t)strtoul(t.cols[4], NULL, 10);
        int r = atoi(t.cols[5]);
        if (!g->target || r < 0 || r > 255) return tsv_close(&t), fail(fd, &t, "quantita' o reputazione");
        g->rep = (uint8_t)r;
        g->res = -1;
        if (strcmp(t.cols[6], "-")) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%s", t.cols[6]);
            char *colon = strchr(buf, ':');
            if (colon) *colon = '\0';
            int res = fd_res_find(fd, buf), q = colon ? atoi(colon + 1) : 0;
            if (res < 0 || q < 1 || q > 999) return tsv_close(&t), fail(fd, &t, "premio %s", t.cols[6]);
            g->res = (int16_t)res;
            g->qty = (uint16_t)q;
        }
        snprintf(g->name[LANG_IT], FD_NAME, "%s", t.cols[7]);
        snprintf(g->name[LANG_EN], FD_NAME, "%s", t.cols[8]);
        fd->goal_count++;
    }
    tsv_close(&t);
    return true;
}

// Guida: chiave, condizione, parametro (luogo o risorsa, - = nessuno), quantita', ₽, testo_it, testo_en.
static bool load_guide(farmdata *fd, const char *dir) {
    static const char *const CONDS[GUIDE_COND_COUNT] = {"assegna", "raccogli", "vendi", "nutri",   "compra",
                                                        "produci", "ordine",   "agenzia", "banca", "livello"};
    tsv t;
    if (!tsv_open(&t, dir, "guida.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 7) return tsv_close(&t), fail(fd, &t, "servono 7 colonne");
        if (fd->guide_count >= FD_GUIDE_MAX) return tsv_close(&t), fail(fd, &t, "troppi compiti");
        fd_guide_step *g = &fd->guide[fd->guide_count];
        memset(g, 0, sizeof(*g));
        snprintf(g->key, sizeof(g->key), "%s", t.cols[0]);
        int c = -1;
        for (unsigned k = 0; k < GUIDE_COND_COUNT; k++)
            if (!strcmp(t.cols[1], CONDS[k])) c = (int)k;
        if (c < 0) return tsv_close(&t), fail(fd, &t, "condizione %s", t.cols[1]);
        g->cond = (uint8_t)c;
        g->param = -1;
        bool place = c == GUIDE_ASSIGN || c == GUIDE_BUY || c == GUIDE_LEVEL, res = c == GUIDE_PRODUCE;
        if (place || res) {
            int p = place ? fd_place_find(fd, t.cols[2]) : fd_res_find(fd, t.cols[2]);
            if (p < 0) return tsv_close(&t), fail(fd, &t, "parametro %s", t.cols[2]);
            g->param = (int16_t)p;
        }
        int q = atoi(t.cols[3]);
        if (q < 1 || q > 999) return tsv_close(&t), fail(fd, &t, "quantita' %s", t.cols[3]);
        g->qty = (uint16_t)q;
        g->money = (uint32_t)strtoul(t.cols[4], NULL, 10);
        snprintf(g->text[LANG_IT], FD_TEXT, "%s", t.cols[5]);
        snprintf(g->text[LANG_EN], FD_TEXT, "%s", t.cols[6]);
        fd->guide_count++;
    }
    tsv_close(&t);
    return true;
}

static bool load_perks(farmdata *fd, const char *dir) {
    static const char *const FX[PERK_COUNT] = {"deposito",    "rare",   "energia", "selvatici",   "posto",
                                               "ingredienti", "guasti", "stelle",  "lavorazioni", "coda",
                                               "ordine",      "domanda", "molo",   "agenzia",     "bancarella"};
    static const char *const BRANCH[BRANCH_COUNT] = {"campi", "laboratori", "commercio"};
    tsv t;
    if (!tsv_open(&t, dir, "migliorie.tsv")) return true; // facoltativo
    uint32_t seen = 0;
    unsigned tiers[BRANCH_COUNT] = {0};
    char buf[256];
    while (tsv_next(&t)) {
        if (t.n < 6) return tsv_close(&t), fail(fd, &t, "servono 6 colonne");
        int fx = -1, br = -1;
        for (unsigned k = 0; k < PERK_COUNT; k++)
            if (!strcmp(t.cols[0], FX[k])) fx = (int)k;
        for (unsigned k = 0; k < BRANCH_COUNT; k++)
            if (!strcmp(t.cols[1], BRANCH[k])) br = (int)k;
        if (fx < 0 || (seen >> fx & 1)) return tsv_close(&t), fail(fd, &t, "miglioria %s", t.cols[0]);
        if (br < 0) return tsv_close(&t), fail(fd, &t, "ramo %s", t.cols[1]);
        seen |= 1u << fx;
        fd_perk *p = &fd->perks[fd->perk_count];
        memset(p, 0, sizeof(*p));
        snprintf(p->key, sizeof(p->key), "%s", t.cols[0]);
        p->fx = (uint8_t)fx;
        p->branch = (uint8_t)br;
        p->tier = (uint8_t)tiers[br]++;
        p->money = (uint32_t)strtoul(t.cols[2], NULL, 10);
        snprintf(buf, sizeof(buf), "%s", t.cols[3]);
        if (strcmp(buf, "-"))
            for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
                char *colon = strchr(tok, ':');
                if (!colon || p->n >= FD_PERK_NEEDS) return tsv_close(&t), fail(fd, &t, "materiale %s", tok);
                *colon = '\0';
                int res = fd_res_find(fd, tok);
                int qty = atoi(colon + 1);
                if (res < 0 || qty <= 0 || qty > 60000) return tsv_close(&t), fail(fd, &t, "materiale %s", tok);
                p->res[p->n] = (int16_t)res;
                p->qty[p->n++] = (uint16_t)qty;
            }
        copy_name(p->name[LANG_IT], t.cols[4]);
        copy_name(p->name[LANG_EN], t.cols[5]);
        fd->perk_count++;
    }
    tsv_close(&t);
    return true;
}

// Titoli: chiave, tipo, parametro, quantita', nome_it, nome_en.
static bool load_titles(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "titoli.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 6) return tsv_close(&t), fail(fd, &t, "servono 6 colonne");
        if (fd->title_count >= FD_TITLES_MAX) return tsv_close(&t), fail(fd, &t, "troppi titoli");
        if (fd_title_find(fd, t.cols[0]) >= 0) return tsv_close(&t), fail(fd, &t, "titolo doppio %s", t.cols[0]);
        fd_goal *g = &fd->titles[fd->title_count];
        memset(g, 0, sizeof(*g));
        snprintf(g->key, sizeof(g->key), "%s", t.cols[0]);
        fd_cond c;
        const char *err = parse_cond(fd, t.cols[1], t.cols[2], t.cols[3], &c);
        if (err) return tsv_close(&t), fail(fd, &t, "%s", err);
        g->type = c.type;
        g->param = c.param;
        g->target = c.target;
        g->res = -1;
        copy_name(g->name[LANG_IT], t.cols[4]);
        copy_name(g->name[LANG_EN], t.cols[5]);
        fd->title_count++;
    }
    tsv_close(&t);
    return true;
}

// Testi dei capitoli: sezioni "[chiave]" seguite dalle righe del testo.
static bool load_story_text(farmdata *fd, const char *dir, const char *file, fd_lang lang) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    FILE *in = fopen(path, "r");
    if (!in) return true; // facoltativo: i capitoli restano senza testo
    char line[512];
    int cur = -1;
    size_t len = 0;
    bool ok = true;
    while (ok && fgets(line, sizeof(line), in)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '#') continue;
        size_t n = strlen(line);
        if (line[0] == '[' && n > 2 && line[n - 1] == ']') {
            line[n - 1] = '\0';
            cur = fd_chapter_find(fd, line + 1);
            if (cur < 0) ok = fail(fd, NULL, "%s: capitolo %s", file, line + 1);
            else if (fd->chapters[cur].text[lang]) ok = fail(fd, NULL, "%s: capitolo doppio %s", file, line + 1);
            len = 0;
            continue;
        }
        if (cur < 0) continue;
        char **tx = &fd->chapters[cur].text[lang];
        if (!n && !len) continue; // righe vuote all'inizio
        char *grown = realloc(*tx, len + n + 2);
        if (!grown) {
            ok = false;
            break;
        }
        *tx = grown;
        memcpy(grown + len, line, n);
        len += n;
        grown[len++] = '\n';
        grown[len] = '\0';
    }
    fclose(in);
    // Via gli a capo in fondo.
    for (unsigned k = 0; k < fd->chapter_count; k++) {
        char *tx = fd->chapters[k].text[lang];
        if (!tx) continue;
        size_t n = strlen(tx);
        while (n && tx[n - 1] == '\n') tx[--n] = '\0';
    }
    return ok;
}

// Storia: chiave, condizione 1, condizione 2 (tipo:parametro:quantita' o -), ₽, risorsa (chiave:quantita' o -),
// segreta (0/1), luogo scontato (o -), leggendario (0/1), nome_it, nome_en.
static bool load_story(farmdata *fd, const char *dir) {
    tsv t;
    if (!tsv_open(&t, dir, "storia.tsv")) return true; // facoltativo
    while (tsv_next(&t)) {
        if (t.n < 10) return tsv_close(&t), fail(fd, &t, "servono 10 colonne");
        if (fd->chapter_count >= FD_CHAPTERS_MAX) return tsv_close(&t), fail(fd, &t, "troppi capitoli");
        if (fd_chapter_find(fd, t.cols[0]) >= 0) return tsv_close(&t), fail(fd, &t, "capitolo doppio %s", t.cols[0]);
        fd_chapter *ch = &fd->chapters[fd->chapter_count];
        memset(ch, 0, sizeof(*ch));
        snprintf(ch->key, sizeof(ch->key), "%s", t.cols[0]);
        for (unsigned k = 0; k < FD_CHAPTER_CONDS; k++) {
            if (!strcmp(t.cols[1 + k], "-")) continue;
            char buf[96], *parts[3] = {buf, NULL, NULL};
            snprintf(buf, sizeof(buf), "%s", t.cols[1 + k]);
            for (unsigned j = 1; j < 3; j++) {
                char *colon = parts[j - 1] ? strchr(parts[j - 1], ':') : NULL;
                if (!colon) return tsv_close(&t), fail(fd, &t, "condizione %s", t.cols[1 + k]);
                *colon = '\0';
                parts[j] = colon + 1;
            }
            const char *err = parse_cond(fd, parts[0], parts[1], parts[2], &ch->cond[ch->n_cond]);
            if (err) return tsv_close(&t), fail(fd, &t, "%s", err);
            ch->n_cond++;
        }
        ch->money = (uint32_t)strtoul(t.cols[3], NULL, 10);
        ch->res = -1;
        if (strcmp(t.cols[4], "-")) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%s", t.cols[4]);
            char *colon = strchr(buf, ':');
            if (colon) *colon = '\0';
            int res = fd_res_find(fd, buf), q = colon ? atoi(colon + 1) : 0;
            if (res < 0 || q < 1 || q > 999) return tsv_close(&t), fail(fd, &t, "premio %s", t.cols[4]);
            ch->res = (int16_t)res;
            ch->qty = (uint16_t)q;
        }
        ch->secret = atoi(t.cols[5]) != 0;
        ch->discount = -1;
        if (strcmp(t.cols[6], "-")) {
            int p = fd_place_find(fd, t.cols[6]);
            if (p < 0 || fd->places[p].price == 0) return tsv_close(&t), fail(fd, &t, "luogo %s", t.cols[6]);
            ch->discount = (int16_t)p;
        }
        ch->legend = atoi(t.cols[7]) != 0;
        copy_name(ch->name[LANG_IT], t.cols[8]);
        copy_name(ch->name[LANG_EN], t.cols[9]);
        fd->chapter_count++;
    }
    tsv_close(&t);
    return load_story_text(fd, dir, "storia_it.txt", LANG_IT) && load_story_text(fd, dir, "storia_en.txt", LANG_EN);
}

int fd_title_find(const farmdata *fd, const char *key) {
    for (unsigned k = 0; k < fd->title_count; k++)
        if (!strcmp(fd->titles[k].key, key)) return (int)k;
    return -1;
}

int fd_chapter_find(const farmdata *fd, const char *key) {
    for (unsigned k = 0; k < fd->chapter_count; k++)
        if (!strcmp(fd->chapters[k].key, key)) return (int)k;
    return -1;
}

int fd_perk_of(const farmdata *fd, unsigned fx) {
    for (unsigned k = 0; k < fd->perk_count; k++)
        if (fd->perks[k].fx == fx) return (int)k;
    return -1;
}

int fd_goal_find(const farmdata *fd, const char *key) {
    for (unsigned k = 0; k < fd->goal_count; k++)
        if (!strcmp(fd->goals[k].key, key)) return (int)k;
    return -1;
}

const fd_decor *fd_decor_of(const farmdata *fd, int res) {
    for (unsigned k = 0; k < fd->decor_count; k++)
        if (fd->decors[k].res == res) return &fd->decors[k];
    return NULL;
}

int fd_work_find(const farmdata *fd, const char *key) {
    for (unsigned i = 0; i < fd->work_count; i++)
        if (!strncmp(fd->works[i].key, key, FD_KEY)) return (int)i;
    return -1;
}

int fd_client_find(const farmdata *fd, const char *key) {
    for (unsigned i = 0; i < fd->client_count; i++)
        if (!strncmp(fd->clients[i].key, key, FD_KEY)) return (int)i;
    return -1;
}

// --- fattoria.ini ------------------------------------------------------------------------

void fd_cfg_default(fd_cfg *c) {
    memset(c, 0, sizeof(*c));
    c->coin_price = 100;
    c->coin_value = 50;
    c->coin_max = 300;
    c->inc_chance = 40;
    c->inc_weight[0] = 50;
    c->inc_weight[1] = 25;
    c->inc_weight[2] = 25;
}

static char *cfg_trim(char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = '\0';
    return s;
}

static bool cfg_uint(const char *v, unsigned long lo, unsigned long hi, unsigned long *out) {
    if (!*v) return false;
    for (const char *q = v; *q; q++)
        if (*q < '0' || *q > '9') return false;
    unsigned long n = strtoul(v, NULL, 10);
    if (n < lo || n > hi) return false;
    *out = n;
    return true;
}

void fd_cfg_parse(fd_cfg *c, const char *text) {
    fd_cfg_default(c);
    char sec[32] = "";
    const char *p = text;
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[256];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        p = nl ? nl + 1 : NULL;
        char *hash = strpbrk(line, ";#");
        if (hash) *hash = '\0';
        char *l = cfg_trim(line);
        size_t ll = strlen(l);
        if (!ll) continue;
        if (l[0] == '[' && l[ll - 1] == ']') {
            l[ll - 1] = '\0';
            snprintf(sec, sizeof(sec), "%s", cfg_trim(l + 1));
            continue;
        }
        char *eq = strchr(l, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = cfg_trim(l), *v = cfg_trim(eq + 1);
        unsigned long n;
        if (!strcmp(sec, "cambio") && !strcmp(k, "prezzo_moneta")) {
            if (cfg_uint(v, 1, 1000000, &n)) c->coin_price = (uint32_t)n;
            else c->bad_keys++;
        } else if (!strcmp(sec, "cambio") && !strcmp(k, "valore_moneta")) {
            if (cfg_uint(v, 1, 1000000, &n)) c->coin_value = (uint32_t)n;
            else c->bad_keys++;
        } else if (!strcmp(sec, "cambio") && !strcmp(k, "monete_max")) {
            if (cfg_uint(v, 1, 9999, &n)) c->coin_max = (uint16_t)n;
            else c->bad_keys++;
        } else if (!strcmp(sec, "imprevisti") && !strcmp(k, "probabilita")) {
            if (cfg_uint(v, 0, 100, &n)) c->inc_chance = (uint8_t)n;
            else c->bad_keys++;
        } else if (!strcmp(sec, "imprevisti") &&
                   (!strcmp(k, "peso_selvatici") || !strcmp(k, "peso_guasti") || !strcmp(k, "peso_sorprese"))) {
            unsigned w = !strcmp(k, "peso_selvatici") ? 0 : !strcmp(k, "peso_guasti") ? 1 : 2;
            if (cfg_uint(v, 0, 100, &n)) c->inc_weight[w] = (uint8_t)n;
            else c->bad_keys++;
        }
    }
    // Una Moneta comprata e rivenduta deve rendere meno di quanto e' costata.
    c->coin_loop = c->coin_value >= c->coin_price;
}

static void load_cfg(farmdata *fd, const char *dir) {
    char path[300];
    snprintf(path, sizeof(path), "%s/fattoria.ini", dir);
    fd_cfg_default(&fd->cfg);
    FILE *fp = fopen(path, "rb");
    if (!fp) return;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    fd_cfg_parse(&fd->cfg, buf);
}

bool farmdata_load(farmdata *fd, const char *dir, const gamedata *gd) {
    memset(fd, 0, sizeof(*fd));
    bool ok = load_places(fd, dir) && load_res(fd, dir) && load_recipes(fd, dir) && load_talents(fd, dir, gd) &&
              load_seasons(fd, dir) && load_tools(fd, dir) && load_work_moves(fd, dir, gd) &&
              load_legends(fd, dir, gd) && load_fossils(fd, dir, gd) &&
              load_regions(fd, dir) && load_clients(fd, dir) && load_gazette(fd, dir) &&
              load_works(fd, dir) && load_rare(fd, dir) && load_upgrades(fd, dir) && load_decors(fd, dir) &&
              load_wilds(fd, dir, gd) && load_goals(fd, dir) && load_guide(fd, dir) &&
              load_perks(fd, dir) && load_titles(fd, dir) && load_story(fd, dir);
    load_cfg(fd, dir);
    if (ok && fd->place_count > FD_MAX_PLACES) ok = fail(fd, NULL, "troppi luoghi (massimo %d)", FD_MAX_PLACES);
    // Ogni campo deve avere almeno una risorsa di livello 1.
    for (unsigned p = 0; ok && p < fd->place_count; p++) {
        if (fd->places[p].kind != PLACE_FIELD || fd->places[p].greenhouse) continue;
        bool found = false;
        for (unsigned r = 0; r < fd->res_count; r++)
            if (fd->res[r].place == (int)p && fd->res[r].level == 1) found = true;
        if (!found) ok = fail(fd, NULL, "il campo %s non ha risorse di livello 1", fd->places[p].key);
    }
    if (!ok) {
        char err[sizeof(fd->error)];
        memcpy(err, fd->error, sizeof(err));
        farmdata_free(fd);
        memcpy(fd->error, err, sizeof(err));
    }
    return ok;
}

void farmdata_free(farmdata *fd) {
    free(fd->places);
    free(fd->res);
    free(fd->recipes);
    free(fd->talents);
    free(fd->seasons);
    free(fd->tools);
    free(fd->work_moves);
    free(fd->legends);
    free(fd->legend_auras);
    free(fd->regions);
    free(fd->clients);
    free(fd->tips);
    free(fd->news);
    free(fd->works);
    free(fd->decors);
    free(fd->wilds);
    free(fd->goals);
    free(fd->fossils);
    for (unsigned k = 0; k < fd->chapter_count; k++)
        for (unsigned l = 0; l < LANG_COUNT; l++) free(fd->chapters[k].text[l]);
    memset(fd, 0, sizeof(*fd));
}

// --- Ricerca ------------------------------------------------------------------------

int fd_place_find(const farmdata *fd, const char *key) {
    for (unsigned i = 0; i < fd->place_count; i++)
        if (!strncmp(fd->places[i].key, key, FD_KEY)) return (int)i;
    return -1;
}

int fd_res_find(const farmdata *fd, const char *key) {
    for (unsigned i = 0; i < fd->res_count; i++)
        if (!strncmp(fd->res[i].key, key, FD_KEY)) return (int)i;
    return -1;
}

int fd_recipe_find(const farmdata *fd, int place, int res) {
    for (unsigned i = 0; i < fd->recipe_count; i++)
        if (fd->recipes[i].place == place && fd->recipes[i].product == res) return (int)i;
    return -1;
}

float fd_talent_mult(const farmdata *fd, unsigned species, int place, int res) {
    for (unsigned i = 0; i < fd->talent_count; i++) {
        const fd_talent *t = &fd->talents[i];
        if (t->species == species && t->place == place && (t->res < 0 || t->res == res)) return t->mult;
    }
    return 1.0f;
}

float fd_season_mult(const farmdata *fd, fd_season s, int place, int res) {
    float m = 1.0f;
    for (unsigned i = 0; i < fd->season_count; i++) {
        const fd_season_fx *e = &fd->seasons[i];
        if (e->season != s) continue;
        if ((e->res >= 0 && e->res == res) || (e->place >= 0 && e->place == place)) m *= e->mult;
    }
    return m;
}

const fd_aura *fd_legend_aura(const farmdata *fd, unsigned species) {
    for (unsigned i = 0; i < fd->legend_count; i++)
        if (fd->legends[i] == species) return &fd->legend_auras[i];
    return NULL;
}

bool fd_is_legend(const farmdata *fd, unsigned species) {
    for (unsigned i = 0; i < fd->legend_count; i++)
        if (fd->legends[i] == species) return true;
    return false;
}

const fd_tool *fd_tool_for(const farmdata *fd, int res) {
    for (unsigned i = 0; i < fd->tool_count; i++)
        if (fd->tools[i].res == res) return &fd->tools[i];
    return NULL;
}

unsigned fd_work_moves_at(const farmdata *fd, const uint16_t moves[4], int place) {
    unsigned n = 0;
    for (unsigned k = 0; k < 4; k++) {
        if (!moves[k]) continue;
        for (unsigned i = 0; i < fd->work_move_count; i++) {
            if (fd->work_moves[i].move == moves[k] && (fd->work_moves[i].places >> place & 1)) {
                n++;
                break;
            }
        }
    }
    return n;
}

// --- Potenziamenti ------------------------------------------------------------------

static unsigned clamp_level(unsigned level) { return level < 1 ? 1 : level > FD_MAX_LEVEL ? FD_MAX_LEVEL : level; }

unsigned fd_level_slots(unsigned level) {
    static const unsigned V[FD_MAX_LEVEL] = {2, 3, 3, 4, 5};
    return V[clamp_level(level) - 1];
}

unsigned fd_level_capacity(unsigned level) {
    static const unsigned V[FD_MAX_LEVEL] = {24, 48, 96, 144, 240};
    return V[clamp_level(level) - 1];
}

float fd_level_speed(unsigned level) {
    static const float V[FD_MAX_LEVEL] = {1.0f, 1.15f, 1.3f, 1.45f, 1.6f};
    return V[clamp_level(level) - 1];
}

const char *fd_season_name(fd_season s) {
    static const char *const N[SEASON_COUNT] = {"primavera", "estate", "autunno", "inverno"};
    return s < SEASON_COUNT ? N[s] : "?";
}
