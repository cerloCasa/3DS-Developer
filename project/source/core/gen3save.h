// gen3save.h - contenitore di salvataggio GBA Gen3 (FireRed/Emerald e hack derivati).
//
// Il flash da 128 KB contiene due copie ("slot") da 14 settori di 4 KB che si
// alternano a ogni salvataggio. Ogni settore ha in coda un footer con ID della
// sezione, checksum, firma del gioco e contatore dei salvataggi.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GEN3_FLASH_SIZE       0x20000
#define GEN3_SECTOR_SIZE      0x1000
#define GEN3_SECTIONS_PER_SLOT 14
#define GEN3_PAYLOAD_SIZE     0xFF0

#define GEN3_FOOTER_ID        0xFF4
#define GEN3_FOOTER_CHECKSUM  0xFF6
#define GEN3_FOOTER_SIGNATURE 0xFF8
#define GEN3_FOOTER_COUNTER   0xFFC

typedef enum {
    GEN3_OK = 0,
    GEN3_ERR_IO,       // file non leggibile
    GEN3_ERR_SIZE,     // dimensione non da salvataggio 128 KB
    GEN3_ERR_NO_SLOT,  // nessuna copia valida
} gen3_status;

typedef struct {
    uint8_t *data;      // tutto il file (128 KB, eventualmente + 16 byte RTC)
    size_t size;
    int active_slot;    // 0 o 1
    uint32_t signature; // firma del gioco (es. 0x01121999 per Unbound)
    uint32_t counter;   // contatore salvataggi dello slot attivo
    uint8_t *sections[GEN3_SECTIONS_PER_SLOT]; // sezione logica -> settore nello slot attivo
} gen3_save;

// Carica il file e seleziona lo slot piu' recente valido.
gen3_status gen3_save_load(gen3_save *save, const char *path);
// Come sopra ma da un buffer gia' in memoria (ne prende possesso: verra' liberato da free).
gen3_status gen3_save_from_buffer(gen3_save *save, uint8_t *data, size_t size);
void gen3_save_free(gen3_save *save);

// Payload di una sezione. ID < 14: sezione logica dello slot attivo.
// ID >= 14: settore fisico (es. 30, 31 usati da CFRU), non legato agli slot.
uint8_t *gen3_section(const gen3_save *save, unsigned id);

// Checksum Gen3: somma a 32 bit delle word, poi somma delle due meta' a 16 bit.
uint16_t gen3_checksum(const uint8_t *payload, size_t length);
uint16_t gen3_section_stored_checksum(const gen3_save *save, unsigned id);
// Ricalcola e scrive nel footer il checksum della sezione logica `id` sui primi
// `length` byte (la lunghezza dipende dal gioco). Non vale per i settori >= 14.
void gen3_section_update_checksum(gen3_save *save, unsigned id, size_t length);
// Dimensione dei dati da scrivere su file (senza i 16 byte di RTC non tocca nulla).
static inline size_t gen3_save_size(const gen3_save *save) { return save->size; }

const char *gen3_status_str(gen3_status s);
