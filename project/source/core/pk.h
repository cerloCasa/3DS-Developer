// pk.h - Pokemon in formato neutro, indipendente dal gioco di origine.
//
// Ogni modulo di gioco (es. unbound.c) converte i propri record in pk_mon
// e viceversa. I byte originali restano in `raw`, cosi' un Pokemon letto e
// riscritto senza modifiche torna identico bit per bit.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define PK_NAME_MAX 32 // nickname/OT in UTF-8 (10 caratteri Gen3 -> max ~30 byte)
#define PK_RAW_MAX 100 // record piu' grande supportato (party Gen3)

typedef enum {
    PK_FMT_NONE = 0,
    PK_FMT_UNBOUND_PARTY, // 100 byte, non cifrato
    PK_FMT_UNBOUND_BOX,   // 58 byte, compresso CFRU
} pk_format;

typedef struct {
    bool present;           // false = slot vuoto
    pk_format format;       // formato dei byte in raw
    uint8_t raw[PK_RAW_MAX];

    uint32_t pid;           // personality value
    uint32_t otid;          // ID allenatore (basso) + ID segreto (alto)
    char nickname[PK_NAME_MAX];
    char ot_name[PK_NAME_MAX];

    uint16_t species;       // ID interno del gioco di origine
    uint16_t item;
    uint32_t exp;
    uint8_t level;          // dal record (party) o calcolato da exp (box); 0 = sconosciuto
    uint16_t moves[4];
    uint8_t pp_ups;         // 2 bit per mossa
    uint8_t friendship;
    uint8_t ball;
    uint8_t evs[6];         // PS, Att, Dif, Vel, AttSp, DifSp
    uint8_t ivs[6];         // stesso ordine
    bool is_egg;
    bool hidden_ability;
    uint8_t pokerus;
    uint8_t met_location;
} pk_mon;

// Ordine statistiche usato in evs/ivs.
enum { PK_HP, PK_ATK, PK_DEF, PK_SPE, PK_SPA, PK_SPD };

static inline uint8_t pk_nature(const pk_mon *m) { return (uint8_t)(m->pid % 25); }

// Slot abilita': 0 o 1 dal bit basso del PID, 2 = abilita' nascosta.
static inline uint8_t pk_ability_slot(const pk_mon *m) {
    return m->hidden_ability ? 2 : (uint8_t)(m->pid & 1);
}

// Cromatico secondo la soglia del gioco (Gen3 = 8, Unbound = 16).
static inline bool pk_is_shiny(const pk_mon *m, unsigned threshold) {
    uint32_t x = (m->otid >> 16) ^ (m->otid & 0xFFFF) ^ (m->pid >> 16) ^ (m->pid & 0xFFFF);
    return x < threshold;
}

// Genere dalla soglia della specie: 'M', 'F' o 'N' (senza genere).
static inline char pk_gender(const pk_mon *m, unsigned gender_threshold) {
    if (gender_threshold == 255) return 'N';
    if (gender_threshold == 254) return 'F';
    if (gender_threshold == 0) return 'M';
    return (m->pid & 0xFF) < gender_threshold ? 'F' : 'M';
}

const char *pk_nature_name(uint8_t nature);

// Tipi con la numerazione CFRU/Gen3 (0 Normale ... 17 Buio, 23 Folletto).
#define PK_TYPE_FAIRY 23
const char *pk_type_name(uint8_t type); // nome inglese, "???" se sconosciuto
const char *pk_ball_name(uint8_t ball);
