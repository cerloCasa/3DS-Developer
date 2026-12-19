// gbarom.h - lettura di dati e grafica dalla ROM GBA dell'utente.
//
// La Pokebanca non contiene grafica dei giochi: sprite, tipi delle mosse,
// evoluzioni e mosse per livello vengono letti a richiesta dalla ROM che
// l'utente tiene accanto al salvataggio. Ogni versione supportata ha un
// "profilo" con le posizioni delle tabelle, verificato con controlli sui
// contenuti prima di essere usato: se la ROM non corrisponde, niente dati.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct gbarom_profile gbarom_profile;

typedef struct {
    FILE *f;
    long size;
    const gbarom_profile *profile;
} gbarom;

typedef struct {
    uint8_t type;      // numerazione CFRU (pk_type_name)
    uint8_t power;     // 0 = di stato, 1 = potenza variabile
    uint8_t accuracy;  // 0 = non manca mai
    uint8_t pp;
    uint8_t category;  // 0 fisica, 1 speciale, 2 stato
    int8_t priority;
} gbarom_move;

typedef struct {
    uint16_t method; // metodi CFRU: 4 = livello, 7 = strumento, ...
    uint16_t param;  // livello, strumento, tipo... a seconda del metodo
    uint16_t target; // specie in cui si evolve
    uint16_t extra;  // condizione aggiuntiva (es. 254 = solo femmine)
} gbarom_evo;

typedef struct {
    uint16_t move;
    uint8_t level;
} gbarom_learn;

#define GBAROM_EVOS_MAX 16

// Apre la ROM e cerca un profilo compatibile. false = ROM non riconosciuta.
bool gbarom_open(gbarom *rom, const char *path);
void gbarom_close(gbarom *rom);
const char *gbarom_profile_name(const gbarom *rom);

bool gbarom_move_info(const gbarom *rom, unsigned move, gbarom_move *out);
// Descrizione della mossa in UTF-8 su una sola riga (gli a capo del gioco diventano spazi).
// false se la ROM non ha una descrizione per la mossa.
bool gbarom_move_desc(const gbarom *rom, unsigned move, char *out, unsigned out_size);
bool gbarom_species_types(const gbarom *rom, unsigned species, uint8_t types[2]);
// Evoluzioni dirette (senza mega/gigamax). Restituisce quante.
unsigned gbarom_evolutions(const gbarom *rom, unsigned species, gbarom_evo out[GBAROM_EVOS_MAX]);
// Forme speciali raggiungibili da `species` (Mega, Gigamax...: metodi >= 0xFD).
unsigned gbarom_special_forms(const gbarom *rom, unsigned species, uint16_t *out, unsigned max);
unsigned gbarom_learnset(const gbarom *rom, unsigned species, gbarom_learn *out, unsigned max);

// Dati di allevamento dalla tabella delle statistiche base.
#define GBAROM_EGG_GROUP_DITTO 13
#define GBAROM_EGG_GROUP_UNDISCOVERED 15
typedef struct {
    uint8_t base[6];      // PS, Att, Dif, Vel, AtSp, DfSp
    uint8_t gender;       // soglia del genere
    uint8_t egg_cycles;   // cicli alla schiusa (vanno nel campo amicizia dell'uovo)
    uint8_t growth;
    uint8_t egg_groups[2];
} gbarom_breeding;
bool gbarom_species_breeding(const gbarom *rom, unsigned species, gbarom_breeding *out);
// Nome che il gioco scrive nelle uova (10 byte di testo Gen3, gia' codificato).
bool gbarom_egg_nickname(const gbarom *rom, uint8_t out[10]);

// Grafica in RGBA (0xRRGGBBAA), alpha 0 = trasparente.
bool gbarom_icon(const gbarom *rom, unsigned species, uint32_t rgba[32 * 32]);
bool gbarom_front(const gbarom *rom, unsigned species, bool shiny, uint32_t rgba[64 * 64]);

// Testo breve del metodo di evoluzione (es. "Lv 24", "Amicizia").
// item_name/move_name servono per i metodi con strumento o mossa (possono essere NULL).
void gbarom_evo_text(const gbarom_evo *e, const char *item_name, const char *move_name,
                     char *out, unsigned out_size);
