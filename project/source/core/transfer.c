#include "transfer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "savefile.h"
#include "unbound.h"

// --- Journal ---------------------------------------------------------------
#define J_MAGIC "PKJRNL1"
#define J_PATH 320
enum { J_DEPOSIT = 1, J_WITHDRAW = 2 };

typedef struct {
    uint8_t op;
    uint16_t box, slot, bbox, bslot;
    uint8_t raw[UNBOUND_BOX_SIZE];
    char sav_path[J_PATH];
} journal;

#define J_SIZE (8 + 1 + 8 + UNBOUND_BOX_SIZE + J_PATH)

static bool journal_write(const char *path, const journal *j) {
    uint8_t d[J_SIZE] = {0};
    memcpy(d, J_MAGIC, 8);
    d[8] = j->op;
    wr16(d + 9, j->box);
    wr16(d + 11, j->slot);
    wr16(d + 13, j->bbox);
    wr16(d + 15, j->bslot);
    memcpy(d + 17, j->raw, UNBOUND_BOX_SIZE);
    memcpy(d + 17 + UNBOUND_BOX_SIZE, j->sav_path, strlen(j->sav_path));
    return savefile_write(path, d, sizeof(d));
}

static bool journal_read(const char *path, journal *j) {
    size_t n;
    uint8_t *d = savefile_read(path, &n);
    bool ok = d && n == J_SIZE && memcmp(d, J_MAGIC, 8) == 0 && (d[8] == J_DEPOSIT || d[8] == J_WITHDRAW);
    if (ok) {
        j->op = d[8];
        j->box = rd16(d + 9);
        j->slot = rd16(d + 11);
        j->bbox = rd16(d + 13);
        j->bslot = rd16(d + 15);
        memcpy(j->raw, d + 17, UNBOUND_BOX_SIZE);
        memcpy(j->sav_path, d + 17 + UNBOUND_BOX_SIZE, J_PATH);
        j->sav_path[J_PATH - 1] = '\0';
    }
    free(d);
    return ok;
}

// Solo per i test: simula lo spegnimento dopo il primo dei due file (1).
int xfer_test_crash = 0;

// --- Scritture --------------------------------------------------------------

void xfer_init(xfer_ctx *c, gen3_save *save, const char *sav_path, bank *bk, const char *bank_path,
               const char *journal_path, const char *backup_dir) {
    memset(c, 0, sizeof(*c));
    c->save = save;
    c->sav_path = sav_path;
    c->sav_crc = crc32_buf(save->data, save->size);
    c->bank = bk;
    c->bank_path = bank_path;
    c->journal_path = journal_path;
    c->backup_dir = backup_dir;
    c->backup_keep = 10;
}

// Il .sav va riscritto solo se e' ancora quello letto all'apertura: se nel
// frattempo e' cambiato (gioco salvato in un altro momento) si ferma tutto.
static xfer_status check_save(xfer_ctx *c) {
    if (!unbound_checksums_ok(c->save)) return XFER_ERR_CHECKSUM;
    size_t n;
    uint8_t *d = savefile_read(c->sav_path, &n);
    bool same = d && crc32_buf(d, n) == c->sav_crc;
    free(d);
    if (!same) return XFER_ERR_CHANGED;
    if (c->backup_dir && !c->save_backed_up) {
        if (!savefile_backup(c->sav_path, c->backup_dir, c->backup_keep)) return XFER_ERR_BACKUP;
        c->save_backed_up = true;
    }
    return XFER_OK;
}

static bool write_save(xfer_ctx *c) {
    if (!savefile_write(c->sav_path, c->save->data, c->save->size)) return false;
    c->sav_crc = crc32_buf(c->save->data, c->save->size);
    return true;
}

static bool write_bank(xfer_ctx *c) {
    if (c->backup_dir && !c->bank_backed_up && savefile_exists(c->bank_path)) {
        if (!savefile_backup(c->bank_path, c->backup_dir, c->backup_keep)) return false;
        c->bank_backed_up = true;
    }
    return bank_save(c->bank, c->bank_path);
}

static bool pc_ok(unsigned box, unsigned slot) { return box < UNBOUND_BOX_COUNT && slot < UNBOUND_BOX_SLOTS; }

static bank_slot *bslot_at(bank *b, unsigned box, unsigned slot) {
    return box < b->box_count && slot < BANK_SLOTS ? &b->boxes[box].slots[slot] : NULL;
}

xfer_status xfer_deposit(xfer_ctx *c, unsigned box, unsigned slot, unsigned bbox, unsigned bslot) {
    if (box == UNBOUND_PRESET_BOX) return XFER_ERR_READONLY;
    bank_slot *dst = bslot_at(c->bank, bbox, bslot);
    if (!pc_ok(box, slot) || !dst) return XFER_ERR_ARGS;
    uint8_t rec[UNBOUND_BOX_SIZE];
    if (!unbound_box_raw(c->save, box, slot, rec)) return XFER_ERR_ARGS;
    if (unbound_box_slot_empty(rec)) return XFER_ERR_EMPTY;
    if (dst->present) return XFER_ERR_OCCUPIED;
    xfer_status st = check_save(c);
    if (st) return st;

    journal j = {.op = J_DEPOSIT, .box = box, .slot = slot, .bbox = bbox, .bslot = bslot};
    memcpy(j.raw, rec, sizeof(rec));
    snprintf(j.sav_path, sizeof(j.sav_path), "%s", c->sav_path);
    if (!journal_write(c->journal_path, &j)) return XFER_ERR_WRITE_BANK;

    // 1) la banca riceve il Pokemon
    memset(dst, 0, sizeof(*dst));
    dst->present = true;
    dst->format = PK_FMT_UNBOUND_BOX;
    memcpy(dst->raw, rec, sizeof(rec));
    if (!write_bank(c)) {
        memset(dst, 0, sizeof(*dst));
        remove(c->journal_path);
        return XFER_ERR_WRITE_BANK;
    }
    if (xfer_test_crash) return XFER_ERR_PENDING;
    // 2) il salvataggio lo perde
    unbound_box_set(c->save, box, slot, NULL);
    if (!write_save(c)) {
        unbound_box_set(c->save, box, slot, rec);
        memset(dst, 0, sizeof(*dst));
        if (!write_bank(c)) return XFER_ERR_PENDING; // il journal resta: lo sistema xfer_recover
        remove(c->journal_path);
        return XFER_ERR_WRITE_SAVE;
    }
    remove(c->journal_path);
    return XFER_OK;
}

xfer_status xfer_withdraw(xfer_ctx *c, unsigned bbox, unsigned bslot, unsigned box, unsigned slot) {
    if (box == UNBOUND_PRESET_BOX) return XFER_ERR_READONLY;
    bank_slot *src = bslot_at(c->bank, bbox, bslot);
    if (!pc_ok(box, slot) || !src) return XFER_ERR_ARGS;
    if (!src->present) return XFER_ERR_EMPTY;
    if (src->format != PK_FMT_UNBOUND_BOX) return XFER_ERR_FORMAT;
    uint8_t cur[UNBOUND_BOX_SIZE];
    if (!unbound_box_raw(c->save, box, slot, cur)) return XFER_ERR_ARGS;
    if (!unbound_box_slot_empty(cur)) return XFER_ERR_OCCUPIED;
    xfer_status st = check_save(c);
    if (st) return st;

    journal j = {.op = J_WITHDRAW, .box = box, .slot = slot, .bbox = bbox, .bslot = bslot};
    memcpy(j.raw, src->raw, UNBOUND_BOX_SIZE);
    snprintf(j.sav_path, sizeof(j.sav_path), "%s", c->sav_path);
    if (!journal_write(c->journal_path, &j)) return XFER_ERR_WRITE_SAVE;

    // 1) il salvataggio riceve il Pokemon
    unbound_box_set(c->save, box, slot, src->raw);
    if (!write_save(c)) {
        unbound_box_set(c->save, box, slot, NULL);
        remove(c->journal_path);
        return XFER_ERR_WRITE_SAVE;
    }
    if (xfer_test_crash) return XFER_ERR_PENDING;
    // 2) la banca lo perde
    memset(src, 0, sizeof(*src));
    if (!write_bank(c)) return XFER_ERR_PENDING; // in memoria resta vuoto: il journal pulisce il file al riavvio
    remove(c->journal_path);
    return XFER_OK;
}

xfer_status xfer_move_pc(xfer_ctx *c, unsigned box, unsigned slot, unsigned box2, unsigned slot2) {
    if (box == UNBOUND_PRESET_BOX || box2 == UNBOUND_PRESET_BOX) return XFER_ERR_READONLY;
    if (!pc_ok(box, slot) || !pc_ok(box2, slot2)) return XFER_ERR_ARGS;
    if (box == box2 && slot == slot2) return XFER_OK;
    uint8_t a[UNBOUND_BOX_SIZE], b[UNBOUND_BOX_SIZE];
    unbound_box_raw(c->save, box, slot, a);
    unbound_box_raw(c->save, box2, slot2, b);
    if (unbound_box_slot_empty(a)) return XFER_ERR_EMPTY;
    xfer_status st = check_save(c);
    if (st) return st;
    unbound_box_set(c->save, box, slot, b);
    unbound_box_set(c->save, box2, slot2, a);
    if (!write_save(c)) {
        unbound_box_set(c->save, box, slot, a);
        unbound_box_set(c->save, box2, slot2, b);
        return XFER_ERR_WRITE_SAVE;
    }
    return XFER_OK;
}

xfer_status xfer_move_bank(xfer_ctx *c, unsigned bbox, unsigned bslot, unsigned bbox2, unsigned bslot2) {
    bank_slot *a = bslot_at(c->bank, bbox, bslot), *b = bslot_at(c->bank, bbox2, bslot2);
    if (!a || !b) return XFER_ERR_ARGS;
    if (a == b) return XFER_OK;
    if (!a->present) return XFER_ERR_EMPTY;
    bank_slot t = *a;
    *a = *b;
    *b = t;
    if (!write_bank(c)) {
        *b = *a;
        *a = t;
        return XFER_ERR_WRITE_BANK;
    }
    return XFER_OK;
}

xfer_status xfer_pc_replace(xfer_ctx *c, unsigned box, unsigned slot, const uint8_t *expect, const uint8_t *rec) {
    if (box == UNBOUND_PRESET_BOX) return XFER_ERR_READONLY;
    if (!pc_ok(box, slot)) return XFER_ERR_ARGS;
    uint8_t cur[UNBOUND_BOX_SIZE];
    unbound_box_raw(c->save, box, slot, cur);
    if (expect ? memcmp(cur, expect, UNBOUND_BOX_SIZE) != 0 : !unbound_box_slot_empty(cur))
        return expect ? XFER_ERR_EMPTY : XFER_ERR_OCCUPIED;
    xfer_status st = check_save(c);
    if (st) return st;
    unbound_box_set(c->save, box, slot, rec);
    if (!write_save(c)) {
        unbound_box_set(c->save, box, slot, cur);
        return XFER_ERR_WRITE_SAVE;
    }
    return XFER_OK;
}

xfer_status xfer_bank_replace(xfer_ctx *c, unsigned bbox, unsigned bslot, const uint8_t *expect, const uint8_t *rec) {
    bank_slot *sl = bslot_at(c->bank, bbox, bslot);
    if (!sl) return XFER_ERR_ARGS;
    if (expect ? !sl->present || sl->format != PK_FMT_UNBOUND_BOX || memcmp(sl->raw, expect, UNBOUND_BOX_SIZE) != 0
               : sl->present)
        return expect ? XFER_ERR_EMPTY : XFER_ERR_OCCUPIED;
    bank_slot old = *sl;
    memset(sl, 0, sizeof(*sl));
    if (rec) {
        sl->present = true;
        sl->format = PK_FMT_UNBOUND_BOX;
        memcpy(sl->raw, rec, UNBOUND_BOX_SIZE);
    }
    if (!write_bank(c)) {
        *sl = old;
        return XFER_ERR_WRITE_BANK;
    }
    return XFER_OK;
}

xfer_status xfer_save_bank(xfer_ctx *c) { return write_bank(c) ? XFER_OK : XFER_ERR_WRITE_BANK; }

// --- Recupero dopo un'interruzione -------------------------------------------

static bool pc_contains(const gen3_save *s, const uint8_t *raw) {
    uint8_t r[UNBOUND_BOX_SIZE];
    for (unsigned b = 0; b <= UNBOUND_PRESET_BOX; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++)
            if (unbound_box_raw(s, b, k, r) && memcmp(r, raw, UNBOUND_BOX_SIZE) == 0) return true;
    return false;
}

static bool bank_has(const bank_slot *sl, const uint8_t *raw) {
    return sl && sl->present && memcmp(sl->raw, raw, UNBOUND_BOX_SIZE) == 0;
}

recover_result xfer_recover(const char *journal_path, const char *bank_path, char *msg, unsigned msg_size) {
    msg[0] = '\0';
    savefile_recover(journal_path);
    if (!savefile_exists(journal_path)) return RECOVER_NONE;
    journal j;
    if (!journal_read(journal_path, &j)) {
        // Journal incompleto: la sua scrittura non e' finita, quindi nessun file e' stato toccato.
        remove(journal_path);
        return RECOVER_NONE;
    }
    savefile_recover(j.sav_path);
    gen3_save save;
    if (gen3_save_load(&save, j.sav_path) != GEN3_OK) {
        snprintf(msg, msg_size, "Spostamento in sospeso: salvataggio %s non leggibile", j.sav_path);
        return RECOVER_FAILED;
    }
    bank bk;
    if (bank_load(&bk, bank_path) > BANK_NEW) {
        gen3_save_free(&save);
        snprintf(msg, msg_size, "Spostamento in sospeso: banca non leggibile");
        return RECOVER_FAILED;
    }
    uint8_t cur[UNBOUND_BOX_SIZE];
    bool in_slot = unbound_box_raw(&save, j.box, j.slot, cur) && memcmp(cur, j.raw, UNBOUND_BOX_SIZE) == 0;
    bank_slot *bs = bslot_at(&bk, j.bbox, j.bslot);
    bool changed = false;

    if (j.op == J_DEPOSIT) {
        // Il Pokemon e' ancora nel salvataggio (o il gioco l'ha spostato in un altro box):
        // il deposito si annulla e la banca non deve tenerne una copia.
        if (in_slot || pc_contains(&save, j.raw)) {
            if (bank_has(bs, j.raw)) {
                memset(bs, 0, sizeof(*bs));
                changed = true;
            }
            snprintf(msg, msg_size, "Deposito interrotto annullato: il Pokémon è rimasto nel gioco");
        } else {
            // Il salvataggio e' gia' stato scritto: il Pokemon deve stare nella banca.
            if (!bank_has(bs, j.raw)) {
                unsigned fb, fs;
                if (!(bs && !bs->present) && bank_find_free(&bk, 0, &fb, &fs)) bs = &bk.boxes[fb].slots[fs];
                if (bs && !bs->present) {
                    bs->present = true;
                    bs->format = PK_FMT_UNBOUND_BOX;
                    memset(bs->raw, 0, sizeof(bs->raw));
                    memcpy(bs->raw, j.raw, UNBOUND_BOX_SIZE);
                    changed = true;
                }
            }
            snprintf(msg, msg_size, "Deposito interrotto completato: il Pokémon è nella banca");
        }
    } else {
        if (in_slot || pc_contains(&save, j.raw)) {
            // Il salvataggio ha gia' il Pokemon: la banca non deve piu' averlo.
            if (bank_has(bs, j.raw)) {
                memset(bs, 0, sizeof(*bs));
                changed = true;
            }
            snprintf(msg, msg_size, "Prelievo interrotto completato: il Pokémon è nel gioco");
        } else {
            // Il salvataggio non e' stato scritto: la banca l'ha ancora (non era stata toccata).
            snprintf(msg, msg_size, "Prelievo interrotto annullato: il Pokémon è rimasto nella banca");
        }
    }
    bool ok = !changed || bank_save(&bk, bank_path);
    bank_free(&bk);
    gen3_save_free(&save);
    if (!ok) {
        snprintf(msg, msg_size, "Spostamento in sospeso: banca non scrivibile");
        return RECOVER_FAILED;
    }
    remove(journal_path);
    return RECOVER_DONE;
}

const char *xfer_status_str(xfer_status s) {
    switch (s) {
    case XFER_OK: return "Fatto";
    case XFER_ERR_EMPTY: return "Nessun Pokémon qui";
    case XFER_ERR_OCCUPIED: return "Posto occupato";
    case XFER_ERR_READONLY: return "Il Preset è in sola lettura";
    case XFER_ERR_FORMAT: return "Pokémon di un altro gioco";
    case XFER_ERR_CHECKSUM: return "Versione del salvataggio non riconosciuta";
    case XFER_ERR_CHANGED: return "Il salvataggio è cambiato: riaprilo";
    case XFER_ERR_BACKUP: return "Backup non riuscito";
    case XFER_ERR_WRITE_BANK: return "Scrittura della banca non riuscita";
    case XFER_ERR_WRITE_SAVE: return "Scrittura del salvataggio non riuscita";
    case XFER_ERR_PENDING: return "Scrittura a metà: verrà sistemata al riavvio";
    case XFER_ERR_ARGS: return "Posto non valido";
    }
    return "Errore";
}
