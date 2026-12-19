// farm.h - la partita della Pokefattoria (sdmc:/3ds/pokefattoria/fattoria.pkf).
//
// Una sola partita: ₽, luoghi con depositi, magazzino, Pokemon al lavoro e
// mestieri. Luoghi e risorse sono indici delle tabelle di farmdata; nel file
// pero' si scrivono le chiavi testuali, cosi' i TSV possono crescere senza
// rompere i salvataggi.
//
// Formato del file (little-endian):
//   0  "PKFATTOR"        8 byte
//   8  versione          u16 (1)
//  10  riservato         u16
//  12  CRC32 di tutto cio' che segue l'header
//  16  lunghezza dati    u32
//  20  riservato         12 byte
//  32  sezioni: etichetta (4 byte) + lunghezza u32 + dati
//      FARM dati generali, PLAC luoghi, STOR magazzino, MONS Pokemon, JOBS mestieri.
//      Una sezione sconosciuta si salta: le fasi successive ne aggiungono altre.
// Energia e accumulatori sono float scritti bit per bit, cosi' salvare e
// ricaricare a meta' simulazione non cambia il risultato.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "farmdata.h"
#include "gamedata.h"
#include "pk.h"

#define FARM_DIR    "sdmc:/3ds/pokefattoria"
#define FARM_PATH   FARM_DIR "/fattoria.pkf"
#define FARM_BACKUP FARM_DIR "/backup"

#define FARM_VERSION 1
#define FARM_ENERGY_MAX 100.0f
#define FARM_JOB_MAX 10

// Pila del magazzino o di un deposito: una per risorsa e numero di stelle.
typedef struct {
    int16_t res;
    uint8_t stars; // 1..3 (la qualita' arriva nella fase 5: per ora sempre 1)
    uint32_t qty;
} farm_stack;

typedef struct {
    farm_stack *v;
    unsigned n, cap;
} farm_stock;

typedef enum { MON_INTERNAL = 0, MON_BANK = 1, MON_LOAN = 2 } farm_origin;

typedef struct {
    uint32_t id;            // univoco nella partita
    farm_origin origin;
    uint8_t format;         // pk_format dei byte originali (solo MON_BANK)
    uint8_t raw[PK_RAW_MAX];
    uint16_t bank_box, bank_slot; // posto da cui e' uscito dalla banca
    uint32_t pid, otid;
    uint16_t species;
    uint8_t level;
    uint32_t exp;
    uint8_t ivs[6];
    uint8_t friendship;
    char nickname[PK_NAME_MAX];
    float energy;           // 0..100
    int16_t place;          // -1 = libero, a riposo
    uint8_t slot;
    uint32_t work_min;      // minuti di lavoro in tutto
} farm_mon;

// Mestiere: minuti lavorati da un Pokemon (PID + ID allenatore) in un luogo.
// Resta anche quando il Pokemon torna nella banca.
typedef struct {
    uint32_t pid, otid;
    int16_t place;
    uint32_t minutes;
} farm_job;

typedef struct {
    bool owned;
    uint8_t level;          // 1..5
    int16_t choice;         // campo: risorsa prodotta; laboratorio: ricetta; -1 = nessuna
    float acc;              // campo: frazione dell'unita' in produzione
    float progress;         // laboratorio: ore di lavoro della partita in corso
    bool batch;             // laboratorio: ingredienti gia' presi dal magazzino
    farm_stock deposit;
} farm_place;

typedef struct {
    int64_t money;          // ₽, senza limite
    uint8_t reputation;     // 0..10
    int64_t created;        // minuti dal 1/1/1970, ora locale del 3DS
    int64_t last_seen;      // ultimo minuto simulato
    uint32_t next_mon_id;
    farm_place *places;     // uno per luogo di farmdata, stesso indice
    unsigned place_count;
    farm_stock stock;       // magazzino
    farm_mon *mons;
    unsigned mon_count;
    farm_job *jobs;
    unsigned job_count;
} farm;

typedef enum {
    FARM_OK = 0,
    FARM_NEW,           // file assente
    FARM_ERR_IO,
    FARM_ERR_CORRUPT,   // firma, CRC o sezioni non valide: il file non va sovrascritto
    FARM_ERR_VERSION,   // versione piu' nuova di quella dell'app
} farm_status;

const char *farm_status_str(farm_status s);

// Partita nuova: Orto e Dormitorio, 3 lavoratori iniziali di livello 5.
// `gd` serve per trovare le specie e la loro EXP (NULL = specie per ID fisso).
bool farm_new(farm *f, const farmdata *fd, const gamedata *gd, int64_t now);
void farm_free(farm *f);

// Serializzazione completa (header compreso). *out va liberato con free.
bool farm_serialize(const farm *f, const farmdata *fd, uint8_t **out, size_t *size);
farm_status farm_deserialize(farm *f, const farmdata *fd, const uint8_t *data, size_t size);
// Scrittura atomica e lettura con recupero di un .tmp rimasto a meta'.
bool farm_save(const farm *f, const farmdata *fd, const char *path);
farm_status farm_load(farm *f, const farmdata *fd, const char *path);

// --- Magazzino e depositi ------------------------------------------------------------

bool farm_stock_add(farm_stock *s, int res, unsigned stars, uint32_t qty);
uint32_t farm_stock_count(const farm_stock *s, int res); // tutte le stelle
// Toglie `qty` unita' partendo dalle stelle piu' basse. false (e nulla tolto) se non bastano.
bool farm_stock_take(farm_stock *s, int res, uint32_t qty);
uint32_t farm_stock_total(const farm_stock *s);
void farm_stock_free(farm_stock *s);

unsigned farm_capacity(const farm *f, int place);
// Sposta tutto il deposito nel magazzino. Restituisce le unita' spostate.
uint32_t farm_collect(farm *f, int place);
uint32_t farm_collect_all(farm *f);

// --- Pokemon e posti ------------------------------------------------------------------

static inline uint8_t farm_mon_nature(const farm_mon *m) { return (uint8_t)(m->pid % 25); }

// Aggiunge un Pokemon interno. Restituisce l'indice o -1.
int farm_add_internal(farm *f, const gamedata *gd, uint16_t species, uint8_t level, uint32_t pid,
                      const uint8_t ivs[6]);
int farm_mon_find(const farm *f, uint32_t id);

typedef enum {
    ASSIGN_OK = 0,
    ASSIGN_NOT_OWNED,   // luogo non comprato
    ASSIGN_NO_SLOT,     // posto oltre quelli del livello
    ASSIGN_TAKEN,       // posto occupato
    ASSIGN_NOT_WORK,    // luogo di servizio
} farm_assign_result;

farm_assign_result farm_assign(farm *f, const farmdata *fd, unsigned mon, int place, unsigned slot);
void farm_unassign(farm *f, unsigned mon);
int farm_slot_mon(const farm *f, int place, unsigned slot); // indice o -1
unsigned farm_place_workers(const farm *f, int place);

// Sceglie la risorsa di un campo o la ricetta di un laboratorio, se il
// livello del luogo la sblocca. Un laboratorio a meta' partita la finisce
// con la ricetta vecchia solo se non cambia: cambiando, la partita riparte
// da zero e gli ingredienti presi tornano in magazzino.
bool farm_set_choice(farm *f, const farmdata *fd, int place, int choice);

// Mestiere: minuti in un luogo e livello corrispondente (1..10).
uint32_t farm_job_minutes(const farm *f, uint32_t pid, uint32_t otid, int place);
unsigned farm_job_level(uint32_t minutes);
// Indice della voce di mestiere (la crea se manca e create e' vero), -1 se assente.
int farm_job_index(farm *f, uint32_t pid, uint32_t otid, int place, bool create);
// Minuti di lavoro aggiunti al mestiere (crea la voce se manca).
void farm_job_add(farm *f, uint32_t pid, uint32_t otid, int place, uint32_t minutes);
