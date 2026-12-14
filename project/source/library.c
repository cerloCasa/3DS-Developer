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
