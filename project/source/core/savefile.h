// savefile.h - scrittura sicura di file sulla SD (salvataggi e banca).
//
// Il file nuovo non sostituisce mai quello vecchio finche' non e' stato
// scritto per intero e riletto: prima <file>.tmp, poi verifica byte per byte,
// poi rimozione del vecchio e rinomina. Se l'app si interrompe in mezzo,
// savefile_recover rimette le cose a posto al riavvio.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

uint32_t crc32_buf(const void *data, size_t len);

// Legge tutto il file in un buffer allocato (da liberare con free).
uint8_t *savefile_read(const char *path, size_t *size);

// Scrive `data` in `path` in modo atomico. false = file originale intatto.
bool savefile_write(const char *path, const void *data, size_t size);

// Da chiamare prima di aprire `path`: se manca ma esiste <path>.tmp completo
// (interruzione fra rimozione e rinomina) lo ripristina; un .tmp avanzato
// accanto all'originale viene cancellato. true se `path` esiste.
bool savefile_recover(const char *path);

// Copia `path` in <dir>/<nome>_AAAAMMGG-hhmmss<est> e tiene solo le ultime
// `keep` copie di quel file. Crea `dir` se manca.
bool savefile_backup(const char *path, const char *dir, unsigned keep);

// Come savefile_backup, ma per dati gia' in memoria: `name` e' il nome del
// file originale (es. "gamecoin.dat"), usato per il nome della copia.
bool savefile_backup_buf(const char *name, const void *data, size_t size, const char *dir, unsigned keep);

// Crea la cartella e le cartelle padre (come mkdir -p).
bool savefile_mkdirs(const char *dir);

bool savefile_exists(const char *path);
