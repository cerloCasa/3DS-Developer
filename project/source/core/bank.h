// bank.h - la banca dei Pokemon su SD (sdmc:/3ds/pokebanca/banca.pkb).
//
// Box da 30 posti, quanti se ne vogliono, con nome. Ogni posto conserva i byte
// originali del Pokemon (raw) e il loro formato, cosi' il prelievo restituisce
// al gioco esattamente cio' che era stato depositato.
//
// Formato del file (little-endian):
//   0  "PKBANCA\0"      8 byte
//   8  versione         u16 (1)
//  10  numero di box    u16
//  12  CRC32 di tutto cio' che segue l'header
//  16  riservato        16 byte
//  32  box[]: nome (32 byte, UTF-8) + 30 posti da 112 byte
//      posto: u8 presente, u8 formato (pk_format), u16 riservato, raw[100], 8 riservati
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "pk.h"

#define BANK_SLOTS     30
#define BANK_NAME_MAX  32
#define BANK_MAX_BOXES 200
#define BANK_START_BOXES 8

typedef struct {
    bool present;
    uint8_t format; // pk_format
    uint8_t raw[PK_RAW_MAX];
} bank_slot;

typedef struct {
    char name[BANK_NAME_MAX];
    bank_slot slots[BANK_SLOTS];
} bank_box;

typedef struct {
    unsigned box_count;
    bank_box *boxes;
} bank;

typedef enum {
    BANK_OK = 0,
    BANK_NEW,       // file assente: banca vuota creata in memoria
    BANK_ERR_IO,
    BANK_ERR_CORRUPT, // firma, versione o CRC non validi: il file non va sovrascritto
} bank_status;

bank_status bank_load(bank *b, const char *path);
bool bank_save(const bank *b, const char *path); // scrittura atomica (savefile_write)
void bank_free(bank *b);

void bank_init_empty(bank *b, unsigned boxes);
bool bank_add_box(bank *b);
void bank_rename_box(bank *b, unsigned box, const char *name);
unsigned bank_box_count(const bank *b, unsigned box);
unsigned bank_total(const bank *b);
// Primo posto libero a partire da (box, 0); false se la banca e' piena.
bool bank_find_free(const bank *b, unsigned from_box, unsigned *box, unsigned *slot);
