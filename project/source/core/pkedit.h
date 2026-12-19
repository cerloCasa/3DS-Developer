// pkedit.h - motore di modifica e creazione di uova (fasi 4 e 5).
//
// Operazioni singole e verificate sui record dei box di Unbound (58 byte),
// cosi' come le vende il negozio: niente editor libero. Ogni funzione
// controlla i limiti e lascia il record intatto se l'operazione non e' valida.
//
// Le regole seguono il gioco (CFRU): il PID decide natura (PID % 25), genere
// (byte basso del PID contro la soglia della specie), slot dell'abilita'
// (bit 0) e cromatico (TID ^ SID ^ PID alto ^ PID basso < 16).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "gamedata.h"
#include "gbarom.h"
#include "gen3save.h"

typedef enum {
    PKE_OK = 0,
    PKE_EGG,           // le uova non si modificano: si compra tutto dopo la schiusa
    PKE_LIMIT,         // gia' al minimo/massimo (IV 0..31, EV 0..252 e 510 in tutto, livello 100)
    PKE_ALREADY,       // e' gia' cosi' (stessa natura, gia' cromatico)
    PKE_KNOWN,         // conosce gia' la mossa
    PKE_NOT_LEARNABLE, // mossa che la specie non impara salendo di livello
    PKE_BAD_ARGS,
    PKE_NO_DATA,       // specie sconosciuta o ROM mancante
    PKE_NO_PID,        // nessun PID soddisfa i vincoli (non dovrebbe succedere)
    PKE_GENDER,        // genere non possibile per la specie
} pke_status;

const char *pke_status_str(pke_status s);

// --- Lettura comoda di un record ------------------------------------------
unsigned pke_level(const uint8_t *rec, const gamedata *gd);
void pke_moves(const uint8_t *rec, uint16_t moves[4]);
bool pke_is_egg(const uint8_t *rec);
bool pke_is_shiny(const uint8_t *rec);
char pke_gender(const uint8_t *rec, const gamedata *gd); // 'M', 'F', 'N'

// --- Fase 4: operazioni del negozio ------------------------------------------
pke_status pke_iv(uint8_t *rec, unsigned stat, int delta);  // stat: PK_HP..PK_SPD
// EV: +delta fino a 252 per statistica e 510 in tutto (si aggiunge quanto c'e' posto).
pke_status pke_ev(uint8_t *rec, unsigned stat, int delta);

#define PKE_LEARN_MAX 16
typedef struct {
    uint16_t learned[PKE_LEARN_MAX]; // imparate negli slot liberi
    uint16_t skipped[PKE_LEARN_MAX]; // mosse piene: si comprano poi con "Mossa"
    unsigned nlearned, nskipped;
    unsigned from, to;               // livelli
} pke_levelup;
// Sale di `levels` livelli (fino a 100) e impara le mosse dei livelli raggiunti.
// L'evoluzione non avviene qui: la fa il gioco al prossimo aumento di livello.
pke_status pke_level_up(uint8_t *rec, const gamedata *gd, const gbarom *rom, unsigned levels, pke_levelup *out);

// Mosse che la specie impara salendo di livello e che il Pokemon non conosce
// (anche di livelli non ancora raggiunti). Ritorna quante.
unsigned pke_learnable(const uint8_t *rec, const gbarom *rom, uint16_t *out, unsigned max);
// Insegna `move` nello slot 0..3 (al posto di quella che c'era, PP Up azzerati).
pke_status pke_set_move(uint8_t *rec, const gbarom *rom, unsigned slot, uint16_t move);

// Natura e cromatico: cambia il PID tenendo genere, slot dell'abilita' e
// (per la natura) lo stato di cromatico.
pke_status pke_set_nature(uint8_t *rec, const gamedata *gd, unsigned nature);
pke_status pke_make_shiny(uint8_t *rec, const gamedata *gd);

// Cerca un PID partendo da `start`: natura, cromatico, genere ('M'/'F'/'N',
// 0 = qualsiasi) e slot dell'abilita' (0/1, -1 = qualsiasi).
bool pke_find_pid(uint32_t start, uint32_t otid, unsigned nature, bool shiny, char gender, uint8_t gender_threshold,
                  int ability, uint32_t *out);

// --- Fase 5: uova -------------------------------------------------------------
typedef struct {
    uint32_t otid;
    uint8_t ot_name[7]; // testo Gen3 gia' codificato
    uint8_t ot_gender;  // 0 maschio, 1 femmina
    uint8_t language;
    uint8_t game;       // gioco d'origine (4 = FireRed, base di Unbound)
} pke_trainer;

void pke_trainer_from_save(const gen3_save *save, pke_trainer *t);

typedef enum {
    PKE_EGG_OK = 0,
    PKE_EGG_NOT_BASE,   // non e' la forma base della famiglia
    PKE_EGG_NO_BREED,   // non si alleva (leggendari, Ditto...)
    PKE_EGG_LOCKED,     // nessun membro della famiglia catturato nel Pokedex
    PKE_EGG_NO_DATA,
} pke_egg_check;

// Regole di specie (senza Pokedex): forma base che si puo' allevare.
// `has_prevo` e `evolves`: dalla famiglia evolutiva (vedi session_family).
pke_egg_check pke_egg_species_ok(const gbarom *rom, unsigned species, bool has_prevo, bool evolves);

// Crea l'uovo come CreateEgg di CFRU: livello 1, PID con natura e genere
// scelti e mai cromatico, abilita' normale casuale, IV casuali, EV a zero,
// mosse iniziali della specie, Poke Ball, cicli alla schiusa nel campo amicizia.
// gender: 'M', 'F' o 'N' (solo per le specie senza genere).
pke_status pke_egg_build(uint8_t rec[58], const gamedata *gd, const gbarom *rom, const pke_trainer *t, unsigned species,
                         char gender, unsigned nature, uint32_t seed);

// --- Pokefattoria: Pokemon creati, EXP ed evoluzioni ------------------------------------
typedef struct {
    uint16_t species;
    uint8_t level;          // 1..100
    uint32_t pid;           // punto di partenza: natura, genere e slot dell'abilita' restano
    bool shiny;             // cromatico voluto: se il PID non lo da' con questo allenatore se ne cerca uno vicino
    uint8_t ivs[6];         // PK_HP..PK_SPD, 0..31
    bool hidden_ability;
    uint16_t moves[4];      // tutte 0 = mosse iniziali del livello (dalla ROM)
    uint8_t friendship;
    const char *nickname;   // UTF-8, NULL o "" = nome della specie
    uint8_t ball;           // numerazione del campo ball (0 = Poke Ball)
    uint8_t met_level;      // 0 = schiuso da un uovo
    uint8_t met_location;
} pke_newmon;

// Crea un record completo (non un uovo). PKE_NO_PID se il cromatico non si trova.
pke_status pke_create_mon(uint8_t rec[58], const gamedata *gd, const gbarom *rom, const pke_trainer *t,
                          const pke_newmon *n);
// Aggiunge EXP (fino al livello 100) e impara le mosse dei livelli raggiunti negli
// slot liberi, come pke_level_up. out->from == out->to se il livello non cambia.
pke_status pke_add_exp(uint8_t *rec, const gamedata *gd, const gbarom *rom, uint32_t exp, pke_levelup *out);
// Fa evolvere in `target`, che deve essere un'evoluzione diretta della specie.
// Restano PID, IV, EV, amicizia e livello; il nome cambia solo se era quello della
// specie; si imparano le mosse della nuova specie al livello attuale.
pke_status pke_evolve(uint8_t *rec, const gamedata *gd, const gbarom *rom, unsigned target, pke_levelup *out);
// Amicizia del record (gli uova usano il campo per i cicli alla schiusa: PKE_EGG).
pke_status pke_set_friendship(uint8_t *rec, uint8_t value);
uint32_t pke_exp(const uint8_t *rec);
