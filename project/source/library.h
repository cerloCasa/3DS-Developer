// library.h - salvataggi trovati sulla SD e salvataggio aperto.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "bank.h"
#include "gamedata.h"
#include "gbarom.h"
#include "gen3save.h"
#include "pk.h"
#include "transfer.h"
#include "unbound.h"

// File della Pokebanca sulla SD.
#define POKEBANCA_DIR  "sdmc:/3ds/pokebanca"
#define BANK_PATH      POKEBANCA_DIR "/banca.pkb"
#define JOURNAL_PATH   POKEBANCA_DIR "/journal.dat"
#define BACKUP_DIR     POKEBANCA_DIR "/backup"

#define LIB_MAX_SAVES 32
#define LIB_PATH_MAX 300
#define LIB_BOXES (UNBOUND_BOX_COUNT + 1) // 24 box + Preset

typedef enum { GAME_UNBOUND, GAME_FIRERED, GAME_LEAFGREEN, GAME_EMERALD, GAME_RUBY, GAME_SAPPHIRE, GAME_UNKNOWN } game_id;

typedef struct {
    char sav_path[LIB_PATH_MAX];
    char rom_path[LIB_PATH_MAX]; // vuoto se manca il .gba con lo stesso nome
    char file[128];              // nome del .sav da mostrare
    game_id game;
    bool supported;              // leggibile in questa fase
    bool rom_ok;                 // ROM riconosciuta: sprite e dati veri
    char trainer[16];
    unsigned party_count, pc_count;
} save_entry;

typedef struct {
    save_entry items[LIB_MAX_SAVES];
    unsigned count;
} library;

const char *game_name(game_id g);

// Cerca i .sav nelle cartelle note (sdmc:/pokedaisy/roms, ...).
void library_scan(library *lib);
// Come sopra, ma nelle cartelle indicate (usato dai test su PC).
void library_scan_dirs(library *lib, const char *const *dirs, unsigned n);

// Pokemon gia' decodificato, con i dati derivati che servono all'interfaccia.
typedef struct {
    pk_mon m;
    uint8_t level;
    uint8_t types[2];
    char gender;     // 'M', 'F', 'N'
    bool shiny;
    const char *species_name;
} mon_view;

// Famiglia evolutiva per la pagina Y.
#define FAMILY_MAX 16
typedef struct {
    uint16_t species;
    uint8_t stage;   // 0 = base
    char how[40];    // come ci si arriva dallo stadio precedente
} family_member;

typedef struct {
    const save_entry *entry;
    gen3_save save;
    gbarom rom;
    bool has_rom;
    const gamedata *gd;
    char trainer[16];
    uint32_t otid;
    mon_view party[UNBOUND_PARTY_MAX];
    unsigned party_count;
    mon_view boxes[LIB_BOXES][UNBOUND_BOX_SLOTS];
    uint16_t *prevo; // pre-evoluzione per specie (0 = nessuna), solo con ROM

    bank *bank;      // NULL = banca non disponibile (file danneggiato)
    xfer_ctx xfer;
    mon_view bank_views[BANK_SLOTS];
    int bank_views_box; // box della banca in bank_views (-1 = da ricalcolare)
} session;

// bk puo' essere NULL: la sessione resta in sola lettura per la banca.
bool session_open(session *s, const save_entry *e, const gamedata *gd, bank *bk);
void session_close(session *s);
unsigned session_box_count(const session *s, unsigned box);

// Dopo una modifica: rilegge uno slot del PC dal salvataggio in memoria.
void session_reload_box_slot(session *s, unsigned box, unsigned slot);
// Pokemon del box della banca, decodificati (ricalcolati solo se il box cambia).
const mon_view *session_bank_box(session *s, unsigned box);
void session_bank_changed(session *s);
unsigned session_pc_count(const session *s);

unsigned session_family(const session *s, unsigned species, family_member out[FAMILY_MAX]);
