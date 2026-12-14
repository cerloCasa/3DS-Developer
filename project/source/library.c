#include "library.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "savefile.h"

// Cartelle in cui cercare i salvataggi (PokeDaisy e le piu' comuni).
static const char *const SAVE_DIRS[] = {
    "sdmc:/pokedaisy/roms",
    "sdmc:/roms/gba",
    "sdmc:/gba",
};

const char *game_name(game_id g) {
    switch (g) {
    case GAME_UNBOUND: return "Pokémon Unbound";
    case GAME_FIRERED: return "Pokémon FireRed";
    case GAME_LEAFGREEN: return "Pokémon LeafGreen";
    case GAME_EMERALD: return "Pokémon Emerald";
    case GAME_RUBY: return "Pokémon Ruby";
    case GAME_SAPPHIRE: return "Pokémon Sapphire";
    default: return "Gioco Gen 3";
    }
}

static bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

// Codice del gioco nell'header della ROM (4 caratteri a 0xAC).
static game_id rom_header_game(const char *rom_path) {
    FILE *f = fopen(rom_path, "rb");
    if (!f) return GAME_UNKNOWN;
    char code[4] = {0};
    bool ok = fseek(f, 0xAC, SEEK_SET) == 0 && fread(code, 1, 4, f) == 4;
    fclose(f);
    if (!ok) return GAME_UNKNOWN;
    if (!memcmp(code, "BPR", 3)) return GAME_FIRERED;
    if (!memcmp(code, "BPG", 3)) return GAME_LEAFGREEN;
    if (!memcmp(code, "BPE", 3)) return GAME_EMERALD;
    if (!memcmp(code, "AXV", 3)) return GAME_RUBY;
    if (!memcmp(code, "AXP", 3)) return GAME_SAPPHIRE;
    return GAME_UNKNOWN;
}

// Riconosce il gioco; false se il file non e' un salvataggio Pokemon Gen 3.
static bool inspect(save_entry *e) {
    gen3_save save;
    e->game = GAME_UNKNOWN;
    if (gen3_save_load(&save, e->sav_path) != GEN3_OK) return false;
    if (unbound_detect(&save)) {
        e->game = GAME_UNBOUND;
        e->supported = true;
        uint32_t otid;
        unbound_trainer(&save, e->trainer, sizeof(e->trainer), &otid);
        e->party_count = unbound_party_count(&save);
        pk_mon m;
        for (unsigned b = 0; b < UNBOUND_BOX_COUNT; b++)
            for (unsigned s = 0; s < UNBOUND_BOX_SLOTS; s++)
                if (unbound_box_get(&save, b, s, &m) && m.present) e->pc_count++;
        if (e->rom_path[0]) {
            gbarom rom;
            e->rom_ok = gbarom_open(&rom, e->rom_path);
            if (e->rom_ok) gbarom_close(&rom);
        }
    } else {
        // Le ROM ufficiali si riconoscono dall'header; il supporto arriva nella fase 7.
        e->game = e->rom_path[0] ? rom_header_game(e->rom_path) : GAME_UNKNOWN;
    }
    gen3_save_free(&save);
    return true;
}

static bool has_ext(const char *name, const char *ext) {
    size_t n = strlen(name), m = strlen(ext);
    return n > m && strcasecmp(name + n - m, ext) == 0;
}

static int cmp_entries(const void *a, const void *b) {
    const save_entry *x = a, *y = b;
    if (x->supported != y->supported) return x->supported ? -1 : 1;
    return strcasecmp(x->file, y->file);
}

void library_scan(library *lib) { library_scan_dirs(lib, SAVE_DIRS, sizeof(SAVE_DIRS) / sizeof(SAVE_DIRS[0])); }

void library_scan_dirs(library *lib, const char *const *dirs, unsigned ndirs) {
    lib->count = 0;
    for (unsigned d = 0; d < ndirs; d++) {
        DIR *dir = opendir(dirs[d]);
        if (!dir) continue;
        struct dirent *de;
        // Prima passata: un .sav.tmp rimasto da una scrittura interrotta torna .sav.
        while ((de = readdir(dir))) {
            if (!has_ext(de->d_name, ".sav.tmp")) continue;
            char path[LIB_PATH_MAX];
            int n = snprintf(path, sizeof(path), "%s/%s", dirs[d], de->d_name);
            if (n > 4 && n < (int)sizeof(path)) {
                path[n - 4] = '\0';
                savefile_recover(path);
            }
        }
        // rewinddir non funziona sulla SD del 3DS (libctru non implementa dirreset):
        // per ricominciare la lettura si chiude e si riapre la cartella.
        closedir(dir);
        if (!(dir = opendir(dirs[d]))) continue;
        while ((de = readdir(dir)) && lib->count < LIB_MAX_SAVES) {
            if (!has_ext(de->d_name, ".sav")) continue;
            save_entry *e = &lib->items[lib->count];
            memset(e, 0, sizeof(*e));
            snprintf(e->sav_path, sizeof(e->sav_path), "%s/%s", dirs[d], de->d_name);
            snprintf(e->file, sizeof(e->file), "%s", de->d_name);
            size_t base = strlen(e->sav_path) - 4;
            memcpy(e->rom_path, e->sav_path, base);
            memcpy(e->rom_path + base, ".gba", 5);
            if (!file_exists(e->rom_path)) e->rom_path[0] = 0;
            // Solo salvataggi Pokemon Gen 3: gli altri giochi GBA non si elencano.
            if (inspect(e)) lib->count++;
        }
        closedir(dir);
    }
    qsort(lib->items, lib->count, sizeof(lib->items[0]), cmp_entries);
}

// --- Sessione --------------------------------------------------------------

static void fill_view(const session *s, mon_view *v) {
    const pk_mon *m = &v->m;
    const gd_species *sp = gd_species_get(s->gd, m->species);
    v->species_name = gd_species_name(s->gd, m->species);
    v->level = m->level ? m->level : sp ? gd_level_from_exp(sp->growth, m->exp) : 0;
    v->types[0] = v->types[1] = 0;
    if (!(s->has_rom && gbarom_species_types(&s->rom, m->species, v->types)) && sp) {
        v->types[0] = sp->types[0];
        v->types[1] = sp->types[1];
    }
    v->gender = sp ? pk_gender(m, sp->gender) : 'N';
    v->shiny = pk_is_shiny(m, UNBOUND_SHINY_THRESHOLD);
}

void session_view_raw(const session *s, const uint8_t *rec, mon_view *v) {
    memset(v, 0, sizeof(*v));
    unbound_decode_box(rec, &v->m);
    if (v->m.present) fill_view(s, v);
}

bool session_open(session *s, const save_entry *e, const gamedata *gd, bank *bk) {
    memset(s, 0, sizeof(*s));
    s->entry = e;
    s->gd = gd;
    s->bank = bk;
    s->bank_views_box = -1;
    savefile_recover(e->sav_path);
    if (gen3_save_load(&s->save, e->sav_path) != GEN3_OK || !unbound_detect(&s->save)) {
        gen3_save_free(&s->save);
        return false;
    }
    unbound_trainer(&s->save, s->trainer, sizeof(s->trainer), &s->otid);
    s->has_rom = e->rom_path[0] && gbarom_open(&s->rom, e->rom_path);

    s->party_count = unbound_party_count(&s->save);
    for (unsigned i = 0; i < s->party_count && i < UNBOUND_PARTY_MAX; i++)
        if (unbound_party_get(&s->save, i, &s->party[i].m) && s->party[i].m.present) fill_view(s, &s->party[i]);
    for (unsigned b = 0; b < LIB_BOXES; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++) {
            mon_view *v = &s->boxes[b][k];
            if (unbound_box_get(&s->save, b, k, &v->m) && v->m.present) fill_view(s, v);
            else v->m.present = false;
        }

    if (bk) xfer_init(&s->xfer, &s->save, e->sav_path, bk, BANK_PATH, JOURNAL_PATH, BACKUP_DIR);

    // Tabella delle pre-evoluzioni, per risalire alla base della famiglia.
    if (s->has_rom && gd->species_count) {
        s->prevo = calloc(gd->species_count, sizeof(uint16_t));
        gbarom_evo evos[GBAROM_EVOS_MAX];
        for (unsigned sp = 1; s->prevo && sp < gd->species_count; sp++) {
            unsigned n = gbarom_evolutions(&s->rom, sp, evos);
            for (unsigned i = 0; i < n; i++)
                if (evos[i].target < gd->species_count && !s->prevo[evos[i].target]) s->prevo[evos[i].target] = sp;
        }
    }
    return true;
}

void session_close(session *s) {
    if (s->has_rom) gbarom_close(&s->rom);
    gen3_save_free(&s->save);
    free(s->prevo);
    free(s->eggs);
    memset(s, 0, sizeof(*s));
}

unsigned session_box_count(const session *s, unsigned box) {
    unsigned n = 0;
    for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++) n += s->boxes[box][k].m.present;
    return n;
}

void session_reload_box_slot(session *s, unsigned box, unsigned slot) {
    if (box >= LIB_BOXES || slot >= UNBOUND_BOX_SLOTS) return;
    mon_view *v = &s->boxes[box][slot];
    memset(v, 0, sizeof(*v));
    if (unbound_box_get(&s->save, box, slot, &v->m) && v->m.present) fill_view(s, v);
    else v->m.present = false;
}

void session_bank_changed(session *s) { s->bank_views_box = -1; }

const mon_view *session_bank_box(session *s, unsigned box) {
    if (!s->bank || box >= s->bank->box_count) return NULL;
    if (s->bank_views_box != (int)box) {
        for (unsigned k = 0; k < BANK_SLOTS; k++) {
            const bank_slot *sl = &s->bank->boxes[box].slots[k];
            mon_view *v = &s->bank_views[k];
            memset(v, 0, sizeof(*v));
            if (sl->present && sl->format == PK_FMT_UNBOUND_BOX) {
                unbound_decode_box(sl->raw, &v->m);
                if (v->m.present) fill_view(s, v);
            }
        }
        s->bank_views_box = (int)box;
    }
    return s->bank_views;
}

unsigned session_pc_count(const session *s) {
    unsigned n = 0;
    for (unsigned b = 0; b < UNBOUND_BOX_COUNT; b++) n += session_box_count(s, b); // Preset escluso, come nell'elenco
    return n;
}

unsigned session_bst(const session *s, unsigned species) {
    gbarom_breeding b;
    if (!s->has_rom || !gbarom_species_breeding(&s->rom, species, &b)) return 0;
    unsigned t = 0;
    for (int i = 0; i < 6; i++) t += b.base[i];
    return t;
}

unsigned session_family_bst(const session *s, unsigned species) {
    family_member fam[FAMILY_MAX];
    unsigned nf = session_family(s, species, fam), best = session_bst(s, species);
    for (unsigned i = 0; i < nf; i++) {
        unsigned b = session_bst(s, fam[i].species);
        if (b > best) best = b;
    }
    return best;
}

shop_sell_price session_sell_price(const session *s, const shop_cfg *cfg, const pk_mon *m) {
    unsigned perfect = 0;
    for (int i = 0; i < 6; i++) perfect += m->ivs[i] == 31;
    return shop_sell(cfg, session_bst(s, m->species), perfect, pk_is_shiny(m, UNBOUND_SHINY_THRESHOLD));
}

static int cmp_egg(const void *a, const void *b) {
    const egg_entry *x = a, *y = b;
    return x->dex != y->dex ? (int)x->dex - (int)y->dex : (int)x->species - (int)y->species;
}

const egg_entry *session_egg_list(session *s, unsigned *count) {
    *count = 0;
    if (!s->has_rom || !s->prevo) return NULL;
    if (!s->eggs) {
        unsigned n = s->gd->species_count, k = 0;
        s->eggs = calloc(n ? n : 1, sizeof(egg_entry));
        uint8_t *special = calloc(n ? n : 1, 1);
        if (!s->eggs || !special) {
            free(special);
            free(s->eggs);
            s->eggs = NULL;
            return NULL;
        }
        // Mega, Gigamax e simili: forme di battaglia, non nascono dalle uova.
        // Stesso per le forme di un Pokemon evoluto (Unfezant femmina, Aegislash
        // spada...): il loro numero del Pokedex appartiene a una specie con pre-evoluzione.
        uint8_t *evolved_dex = calloc(1024, 1);
        for (unsigned sp = 1; evolved_dex && sp < n; sp++) {
            const gd_species *g = gd_species_get(s->gd, sp);
            if (g && g->dex < 1024 && s->prevo[sp]) evolved_dex[g->dex] = 1;
        }
        for (unsigned sp = 1; sp < n; sp++) {
            uint16_t t[GBAROM_EVOS_MAX];
            unsigned nt = gbarom_special_forms(&s->rom, sp, t, GBAROM_EVOS_MAX);
            for (unsigned i = 0; i < nt; i++)
                if (t[i] < n) special[t[i]] = 1;
        }
        for (unsigned sp = 1; sp < n; sp++) {
            const gd_species *g = gd_species_get(s->gd, sp);
            // Senza numero del Pokedex non c'e' modo di sbloccarla (forme speciali).
            if (!g || !g->dex || s->prevo[sp] || special[sp] || (s->gd->egg_exclude && s->gd->egg_exclude[sp]) ||
                (evolved_dex && g->dex < 1024 && evolved_dex[g->dex]))
                continue;
            gbarom_evo evos[GBAROM_EVOS_MAX];
            bool evolves = gbarom_evolutions(&s->rom, sp, evos) > 0;
            if (pke_egg_species_ok(&s->rom, sp, false, evolves) != PKE_EGG_OK) continue;
            egg_entry *e = &s->eggs[k++];
            e->species = (uint16_t)sp;
            e->dex = g->dex;
            e->family_bst = (uint16_t)session_family_bst(s, sp);
            gbarom_species_types(&s->rom, sp, e->types);
            uint16_t by = 0;
            if (session_egg_check(s, sp, &by) == PKE_EGG_OK) e->unlocked_by = by;
        }
        free(special);
        free(evolved_dex);
        qsort(s->eggs, k, sizeof(egg_entry), cmp_egg);
        // Varianti estetiche (Burmy, Furfrou...): stesso numero, tipi e statistiche
        // di una voce gia' tenuta -> una voce sola. Le forme regionali hanno tipi diversi.
        unsigned w = 0;
        for (unsigned i = 0; i < k; i++) {
            const egg_entry *e = &s->eggs[i];
            unsigned bi = session_bst(s, e->species);
            bool dup = false;
            for (unsigned j = w; j-- > 0 && s->eggs[j].dex == e->dex && !dup;) {
                const uint8_t *tj = s->eggs[j].types;
                dup = e->types[0] == tj[0] && e->types[1] == tj[1] && bi == session_bst(s, s->eggs[j].species);
            }
            if (!dup) s->eggs[w++] = *e;
        }
        k = w;
        s->egg_count = k;
    }
    *count = s->egg_count;
    return s->eggs;
}

pke_egg_check session_egg_check(const session *s, unsigned species, uint16_t *unlocked_by) {
    if (unlocked_by) *unlocked_by = 0;
    if (!s->has_rom || !s->prevo || species >= s->gd->species_count) return PKE_EGG_NO_DATA;
    family_member fam[FAMILY_MAX];
    unsigned nf = session_family(s, species, fam);
    pke_egg_check st = pke_egg_species_ok(&s->rom, species, s->prevo[species] != 0, nf > 1);
    if (st != PKE_EGG_OK) return st;
    for (unsigned i = 0; i < nf; i++) {
        const gd_species *sp = gd_species_get(s->gd, fam[i].species);
        if (sp && sp->dex && unbound_dex_caught(&s->save, sp->dex)) {
            if (unlocked_by) *unlocked_by = fam[i].species;
            return PKE_EGG_OK;
        }
    }
    return PKE_EGG_LOCKED;
}

unsigned session_family(const session *s, unsigned species, family_member out[FAMILY_MAX]) {
    if (!s->has_rom || !s->prevo || species >= s->gd->species_count) return 0;
    unsigned root = species;
    for (int guard = 0; guard < 4 && s->prevo[root]; guard++) root = s->prevo[root];

    unsigned n = 0;
    out[n++] = (family_member){.species = (uint16_t)root, .stage = 0};
    for (unsigned i = 0; i < n; i++) {
        gbarom_evo evos[GBAROM_EVOS_MAX];
        unsigned ne = gbarom_evolutions(&s->rom, out[i].species, evos);
        for (unsigned k = 0; k < ne && n < FAMILY_MAX; k++) {
            bool dup = false;
            for (unsigned j = 0; j < n; j++) dup |= out[j].species == evos[k].target;
            if (dup || out[i].stage >= 2) continue;
            family_member *f = &out[n++];
            f->species = evos[k].target;
            f->stage = out[i].stage + 1;
            gbarom_evo_text(&evos[k], gd_item_name(s->gd, evos[k].param), gd_move_name(s->gd, evos[k].param), f->how,
                            sizeof(f->how));
        }
    }
    return n;
}

// --- Ricerca ---------------------------------------------------------------------

// Minuscole per il confronto: ASCII e lettere latine accentate in UTF-8 (À-Þ -> à-þ).
static void fold(const char *in, char *out, size_t size) {
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && n + 1 < size; p++) {
        unsigned char c = *p;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        else if (p > (const unsigned char *)in && p[-1] == 0xC3 && c >= 0x80 && c <= 0x9E && c != 0x97) c += 0x20;
        out[n++] = (char)c;
    }
    out[n] = 0;
}

bool search_filter_empty(const search_filter *f) {
    return !f->text[0] && !f->shiny && !f->min_perfect && f->where == SEARCH_ALL;
}

bool session_mon_matches(const session *s, const search_filter *f, const pk_mon *m) {
    if (!m->present) return false;
    if (f->shiny && !pk_is_shiny(m, UNBOUND_SHINY_THRESHOLD)) return false;
    if (f->min_perfect) {
        unsigned p = 0;
        for (int i = 0; i < 6; i++) p += m->ivs[i] == 31;
        if (p < f->min_perfect) return false;
    }
    if (f->text[0]) {
        char want[32], a[48], b[48];
        fold(f->text, want, sizeof(want));
        fold(gd_species_name(s->gd, m->species), a, sizeof(a));
        fold(m->nickname, b, sizeof(b));
        if (!strstr(a, want) && !strstr(b, want)) return false;
    }
    return true;
}

unsigned session_search(session *s, const search_filter *f, search_hit *out, unsigned max) {
    unsigned n = 0;
    if (f->where != SEARCH_BANK)
        for (unsigned b = 0; b < UNBOUND_BOX_COUNT; b++)
            for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++) {
                if (!session_mon_matches(s, f, &s->boxes[b][k].m)) continue;
                if (n < max) out[n] = (search_hit){false, (uint16_t)b, (uint8_t)k};
                n++;
            }
    if (f->where != SEARCH_PC && s->bank)
        for (unsigned b = 0; b < s->bank->box_count; b++)
            for (unsigned k = 0; k < BANK_SLOTS; k++) {
                const bank_slot *sl = &s->bank->boxes[b].slots[k];
                if (!sl->present || sl->format != PK_FMT_UNBOUND_BOX) continue;
                pk_mon m;
                unbound_decode_box(sl->raw, &m);
                if (!session_mon_matches(s, f, &m)) continue;
                if (n < max) out[n] = (search_hit){true, (uint16_t)b, (uint8_t)k};
                n++;
            }
    return n;
}

bool session_hit_view(session *s, const search_hit *h, mon_view *v) {
    memset(v, 0, sizeof(*v));
    if (!h->bank) {
        if (h->box >= UNBOUND_BOX_COUNT || h->slot >= UNBOUND_BOX_SLOTS) return false;
        *v = s->boxes[h->box][h->slot];
        return v->m.present;
    }
    if (!s->bank || h->box >= s->bank->box_count || h->slot >= BANK_SLOTS) return false;
    const bank_slot *sl = &s->bank->boxes[h->box].slots[h->slot];
    if (!sl->present || sl->format != PK_FMT_UNBOUND_BOX) return false;
    session_view_raw(s, sl->raw, v);
    return v->m.present;
}
