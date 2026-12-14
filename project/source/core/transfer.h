// transfer.h - spostamenti fra i box del gioco e la banca, senza duplicati.
//
// Ogni spostamento fra salvataggio e banca tocca due file. Per non lasciare mai
// il Pokemon in due posti (o in nessuno) si scrive prima un journal con i byte
// del Pokemon, poi i due file in un ordine fisso, poi si cancella il journal.
//   Deposito: journal -> banca (con il Pokemon) -> salvataggio (slot vuoto)
//   Prelievo: journal -> salvataggio (con il Pokemon) -> banca (posto vuoto)
// Se l'app si ferma a meta', xfer_recover guarda lo slot del salvataggio e
// decide se completare o annullare.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "bank.h"
#include "gen3save.h"

typedef enum {
    XFER_OK = 0,
    XFER_ERR_EMPTY,       // nessun Pokemon da spostare
    XFER_ERR_OCCUPIED,    // posto di arrivo occupato
    XFER_ERR_READONLY,    // Preset o squadra
    XFER_ERR_FORMAT,      // Pokemon di un altro gioco
    XFER_ERR_CHECKSUM,    // versione del salvataggio non riconosciuta
    XFER_ERR_CHANGED,     // il .sav sulla SD e' cambiato dopo l'apertura
    XFER_ERR_BACKUP,
    XFER_ERR_WRITE_BANK,
    XFER_ERR_WRITE_SAVE,
    XFER_ERR_PENDING,     // scrittura a meta': verra' sistemata al prossimo avvio
    XFER_ERR_ARGS,
} xfer_status;

typedef struct {
    gen3_save *save;
    const char *sav_path;
    uint32_t sav_crc;        // CRC32 del .sav com'era al caricamento (aggiornato dopo ogni scrittura)
    bank *bank;
    const char *bank_path;
    const char *journal_path;
    const char *backup_dir;  // NULL = niente backup (test)
    unsigned backup_keep;
    bool save_backed_up, bank_backed_up; // un backup per file a sessione
} xfer_ctx;

void xfer_init(xfer_ctx *c, gen3_save *save, const char *sav_path, bank *bk, const char *bank_path,
               const char *journal_path, const char *backup_dir);

xfer_status xfer_deposit(xfer_ctx *c, unsigned box, unsigned slot, unsigned bbox, unsigned bslot);
xfer_status xfer_withdraw(xfer_ctx *c, unsigned bbox, unsigned bslot, unsigned box, unsigned slot);
// Spostamenti interni: se l'arrivo e' occupato i due Pokemon si scambiano.
xfer_status xfer_move_pc(xfer_ctx *c, unsigned box, unsigned slot, unsigned box2, unsigned slot2);
xfer_status xfer_move_bank(xfer_ctx *c, unsigned bbox, unsigned bslot, unsigned bbox2, unsigned bslot2);
// Sostituisce il Pokemon in uno slot (modifiche del negozio, uova nuove).
// `rec` = NULL svuota lo slot (vendita).
// `expect` = byte attesi nello slot (NULL = lo slot deve essere vuoto): se non
// combaciano non si scrive nulla, cosi' una modifica non finisce mai sul Pokemon sbagliato.
xfer_status xfer_pc_replace(xfer_ctx *c, unsigned box, unsigned slot, const uint8_t *expect, const uint8_t *rec);
xfer_status xfer_bank_replace(xfer_ctx *c, unsigned bbox, unsigned bslot, const uint8_t *expect, const uint8_t *rec);

// Salva la banca dopo modifiche che non riguardano il salvataggio (nomi, box nuovi).
xfer_status xfer_save_bank(xfer_ctx *c);

typedef enum { RECOVER_NONE, RECOVER_DONE, RECOVER_FAILED } recover_result;
// Da chiamare all'avvio, prima di leggere salvataggi e banca.
recover_result xfer_recover(const char *journal_path, const char *bank_path, char *msg, unsigned msg_size);

const char *xfer_status_str(xfer_status s);
