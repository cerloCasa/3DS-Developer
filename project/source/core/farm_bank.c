#include "farm_bank.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "events.h"
#include "gen3save.h"
#include "pkedit.h"
#include "savefile.h"
#include "unbound.h"

int fbank_test_crash = 0;

const char *fbank_status_str(fbank_status s) {
    switch (s) {
    case FBANK_OK: return "Fatto";
    case FBANK_ERR_ARGS: return "Posto non valido";
    case FBANK_ERR_EMPTY: return "Il posto della banca e' vuoto";
    case FBANK_ERR_OCCUPIED: return "Il posto della banca e' occupato";
    case FBANK_ERR_FORMAT: return "Questo Pokemon non puo' venire in fattoria";
    case FBANK_ERR_BUSY: return "Non si puo' spedire adesso";
    case FBANK_ERR_NO_TRAINER: return "Serve prima l'allenatore: leggilo da un salvataggio";
    case FBANK_ERR_NO_BALL: return "Ball esaurita";
    case FBANK_ERR_NO_PID: return "Impossibile creare il Pokemon";
    case FBANK_ERR_POKEBANCA: return "La Pokebanca ha un'operazione a meta': aprila prima";
    case FBANK_ERR_CHANGED: return "La banca e' cambiata: va riletta";
    case FBANK_ERR_CORRUPT: return "banca.pkb danneggiata: non si tocca";
    case FBANK_ERR_BACKUP: return "Backup non riuscito";
    case FBANK_ERR_WRITE_FARM: return "Scrittura della fattoria non riuscita";
    case FBANK_ERR_WRITE_BANK: return "Scrittura della banca non riuscita";
    case FBANK_ERR_PENDING: return "Scambio a meta': si completa al prossimo avvio";
    }
    return "?";
}

// --- Journal ------------------------------------------------------------------------
#define J_MAGIC "FKJRNL1"
enum { J_RECEIVE = 1, J_SEND = 2 };

typedef struct {
    uint8_t op;
    uint32_t mon_id;
    uint16_t box, slot;
    uint8_t raw[UNBOUND_BOX_SIZE];  // record che lascia (arrivo) o raggiunge (spedizione) la banca
    uint32_t old_pid, old_otid;     // spedizione: identita' in fattoria e quella definitiva
    uint32_t new_pid, new_otid;
    char ball[FD_KEY];              // spedizione: risorsa Ball consumata ("" = nessuna)
} journal;

#define J_SIZE (8 + 1 + 4 + 4 + UNBOUND_BOX_SIZE + 16 + FD_KEY)

static bool journal_write(const char *path, const journal *j) {
    uint8_t d[J_SIZE] = {0};
    uint8_t *p = d;
    memcpy(p, J_MAGIC, 8), p += 8;
    *p++ = j->op;
    wr32(p, j->mon_id), p += 4;
    wr16(p, j->box), p += 2;
    wr16(p, j->slot), p += 2;
    memcpy(p, j->raw, UNBOUND_BOX_SIZE), p += UNBOUND_BOX_SIZE;
    wr32(p, j->old_pid), p += 4;
    wr32(p, j->old_otid), p += 4;
    wr32(p, j->new_pid), p += 4;
    wr32(p, j->new_otid), p += 4;
    memcpy(p, j->ball, strlen(j->ball));
    return savefile_write(path, d, sizeof(d));
}

static bool journal_read(const char *path, journal *j) {
    size_t n;
    uint8_t *d = savefile_read(path, &n);
    bool ok = d && n == J_SIZE && !memcmp(d, J_MAGIC, 8) && (d[8] == J_RECEIVE || d[8] == J_SEND);
    if (ok) {
        const uint8_t *p = d + 8;
        j->op = *p++;
        j->mon_id = rd32(p), p += 4;
        j->box = rd16(p), p += 2;
        j->slot = rd16(p), p += 2;
        memcpy(j->raw, p, UNBOUND_BOX_SIZE), p += UNBOUND_BOX_SIZE;
        j->old_pid = rd32(p), p += 4;
        j->old_otid = rd32(p), p += 4;
        j->new_pid = rd32(p), p += 4;
        j->new_otid = rd32(p), p += 4;
        memcpy(j->ball, p, FD_KEY);
        j->ball[FD_KEY - 1] = '\0';
    }
    free(d);
    return ok;
}

// --- Contesto -------------------------------------------------------------------------

static const char *const NO_JOURNALS[] = {NULL};

void fbank_init(fbank_ctx *c, farm *f, const farmdata *fd, const gamedata *gd, const gbarom *rom,
                const char *bank_path, const char *farm_path, const char *journal_path, const char *backup_dir) {
    memset(c, 0, sizeof(*c));
    c->farm = f;
    c->fd = fd;
    c->gd = gd;
    c->rom = rom;
    c->bank_path = bank_path;
    c->farm_path = farm_path;
    c->journal_path = journal_path;
    c->foreign_journals = NO_JOURNALS;
    c->backup_dir = backup_dir;
    c->backup_keep = 10;
}

static uint32_t file_crc(const char *path) {
    size_t n;
    uint8_t *d = savefile_read(path, &n);
    uint32_t crc = d ? crc32_buf(d, n) : 0;
    free(d);
    return crc;
}

static bool pokebanca_busy(const fbank_ctx *c) {
    for (const char *const *p = c->foreign_journals; p && *p; p++)
        if (savefile_exists(*p)) return true;
    return false;
}

fbank_status fbank_open(fbank_ctx *c) {
    fbank_close(c);
    if (pokebanca_busy(c)) return FBANK_ERR_POKEBANCA;
    bank_status st = bank_load(&c->bank, c->bank_path);
    if (st == BANK_ERR_CORRUPT) return FBANK_ERR_CORRUPT;
    if (st != BANK_OK && st != BANK_NEW) return FBANK_ERR_WRITE_BANK;
    c->bank_open = true;
    c->bank_crc = st == BANK_NEW ? 0 : file_crc(c->bank_path);
    return FBANK_OK;
}

void fbank_close(fbank_ctx *c) {
    if (c->bank_open) bank_free(&c->bank);
    c->bank_open = false;
}

// Controlli prima di toccare i file: nessuno scambio a meta', Pokebanca a riposo,
// banca.pkb ancora quella letta, backup fatti (uno per file a sessione).
static fbank_status before_write(fbank_ctx *c) {
    if (!c->bank_open) return FBANK_ERR_ARGS;
    if (savefile_exists(c->journal_path)) return FBANK_ERR_PENDING;
    if (pokebanca_busy(c)) return FBANK_ERR_POKEBANCA;
    bool exists = savefile_exists(c->bank_path);
    if (exists != (c->bank_crc != 0) || (exists && file_crc(c->bank_path) != c->bank_crc)) return FBANK_ERR_CHANGED;
    if (c->backup_dir) {
        if (!c->bank_backed_up && exists) {
            if (!savefile_backup(c->bank_path, c->backup_dir, c->backup_keep)) return FBANK_ERR_BACKUP;
            c->bank_backed_up = true;
        }
        if (!c->farm_backed_up && savefile_exists(c->farm_path)) {
            if (!savefile_backup(c->farm_path, c->backup_dir, c->backup_keep)) return FBANK_ERR_BACKUP;
            c->farm_backed_up = true;
        }
    }
    return FBANK_OK;
}

static bool write_bank(fbank_ctx *c) {
    if (!bank_save(&c->bank, c->bank_path)) return false;
    c->bank_crc = file_crc(c->bank_path);
    return true;
}

static bank_slot *slot_at(fbank_ctx *c, unsigned box, unsigned slot) {
    return c->bank_open && box < c->bank.box_count && slot < BANK_SLOTS ? &c->bank.boxes[box].slots[slot] : NULL;
}

// --- Arrivo: banca -> fattoria -----------------------------------------------------------

fbank_status fbank_receive(fbank_ctx *c, unsigned box, unsigned slot, int *out_mon) {
    if (out_mon) *out_mon = -1;
    bank_slot *src = slot_at(c, box, slot);
    if (!src) return FBANK_ERR_ARGS;
    if (!src->present) return FBANK_ERR_EMPTY;
    if (src->format != PK_FMT_UNBOUND_BOX || pke_is_egg(src->raw)) return FBANK_ERR_FORMAT;
    fbank_status st = before_write(c);
    if (st) return st;

    farm *f = c->farm;
    int m = farm_add_bank(f, c->gd, src->format, src->raw, (uint16_t)box, (uint16_t)slot);
    if (m < 0) return FBANK_ERR_FORMAT;
    journal j = {.op = J_RECEIVE, .mon_id = f->mons[m].id, .box = (uint16_t)box, .slot = (uint16_t)slot};
    memcpy(j.raw, src->raw, UNBOUND_BOX_SIZE);
    if (!journal_write(c->journal_path, &j)) {
        farm_remove_mon(f, (unsigned)m);
        f->next_mon_id--;
        return FBANK_ERR_WRITE_FARM;
    }

    // 1) la fattoria riceve il Pokemon
    if (!farm_save(f, c->fd, c->farm_path)) {
        farm_remove_mon(f, (unsigned)m);
        f->next_mon_id--;
        remove(c->journal_path);
        return FBANK_ERR_WRITE_FARM;
    }
    if (out_mon) *out_mon = m;
    // Registro degli eventi (si salva con la partita la prossima volta).
    farm_event e = {.t = f->last_seen, .kind = EV_BANK_IN, .place = -1, .res = -1, .species = f->mons[m].species};
    events_add(f, &e);
    // 2) la banca lo perde. Da qui in memoria lo scambio e' fatto: se la banca non si
    // scrive, il journal resta e fbank_recover svuota il posto al prossimo avvio.
    memset(src, 0, sizeof(*src));
    if (fbank_test_crash) return FBANK_ERR_PENDING;
    if (!write_bank(c)) return FBANK_ERR_PENDING;
    remove(c->journal_path);
    return FBANK_OK;
}

// --- Spedizione: fattoria -> banca -------------------------------------------------------

// Confronto dei nomi inglesi senza l'accento di "Poke" ("Poké Ball" nei dati, "Poke Ball" nel gioco).
static bool same_name(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a, cb = *b;
        if ((uint8_t)a[0] == 0xC3 && (uint8_t)a[1] == 0xA9) ca = 'e', a++;
        if ((uint8_t)b[0] == 0xC3 && (uint8_t)b[1] == 0xA9) cb = 'e', b++;
        if (ca != cb) return false;
        a++, b++;
    }
    return !*a && !*b;
}

int fbank_ball_of(const farmdata *fd, int res) {
    if (res < 0 || (unsigned)res >= fd->res_count) return -1;
    const char *en = fd->res[res].name[LANG_EN];
    if (!en || !en[0]) return -1;
    for (unsigned b = 0; b < 32; b++)
        if (same_name(pk_ball_name((uint8_t)b), en)) return (int)b;
    return -1;
}

// Record dei box di Unbound per il Pokemon, con l'EXP e l'amicizia guadagnate in fattoria.
static fbank_status build_record(fbank_ctx *c, const farm_mon *m, int ball, uint8_t rec[UNBOUND_BOX_SIZE]) {
    pke_levelup lu;
    if (m->origin == MON_BANK) {
        if (m->format != PK_FMT_UNBOUND_BOX) return FBANK_ERR_FORMAT;
        memcpy(rec, m->raw, UNBOUND_BOX_SIZE);
        uint32_t had = pke_exp(rec);
        if (m->exp > had) pke_add_exp(rec, c->gd, c->rom, m->exp - had, &lu);
        pke_set_friendship(rec, m->friendship);
        return FBANK_OK;
    }
    if (!c->farm->trainer.known) return FBANK_ERR_NO_TRAINER;
    const farm_trainer *ft = &c->farm->trainer;
    pke_trainer t = {.otid = ft->otid, .ot_gender = ft->gender, .language = ft->language, .game = ft->game};
    memcpy(t.ot_name, ft->ot_name, 7);
    pke_newmon n = {
        .species = m->species,
        .level = m->level ? m->level : 1,
        .pid = m->pid,
        .shiny = (m->flags & FARM_MON_SHINY) != 0,
        .hidden_ability = (m->flags & FARM_MON_HIDDEN) != 0,
        .friendship = m->friendship,
        .nickname = (m->flags & FARM_MON_NICKNAMED) ? m->nickname : NULL,
        .ball = (uint8_t)ball,
        .met_location = FBANK_MET_LOCATION,
    };
    n.met_level = n.level;
    memcpy(n.ivs, m->ivs, 6);
    memcpy(n.moves, m->moves, sizeof(n.moves));
    pke_status ps = pke_create_mon(rec, c->gd, c->rom, &t, &n);
    if (ps == PKE_NO_PID) return FBANK_ERR_NO_PID;
    if (ps != PKE_OK) return FBANK_ERR_FORMAT;
    uint32_t had = pke_exp(rec);
    if (m->exp > had) pke_add_exp(rec, c->gd, c->rom, m->exp - had, &lu);
    return FBANK_OK;
}

// Seconda meta' della spedizione, uguale nel caso normale e nel recupero.
static void send_apply_farm(farm *f, const journal *j, int ball_res) {
    int m = farm_mon_find(f, j->mon_id);
    if (m < 0) return;
    farm_event e = {.t = f->last_seen, .kind = EV_BANK_OUT, .place = -1, .res = -1, .species = f->mons[m].species};
    events_add(f, &e);
    farm_remove_mon(f, (unsigned)m);
    farm_rekey(f, j->old_pid, j->old_otid, j->new_pid, j->new_otid);
    if (ball_res >= 0) farm_stock_take(&f->stock, ball_res, 1);
}

fbank_status fbank_send(fbank_ctx *c, unsigned mon, unsigned box, unsigned slot, int ball_res) {
    farm *f = c->farm;
    bank_slot *dst = slot_at(c, box, slot);
    if (!dst || mon >= f->mon_count) return FBANK_ERR_ARGS;
    if (dst->present) return FBANK_ERR_OCCUPIED;
    const farm_mon *m = &f->mons[mon];
    if (farm_mon_is_egg(m) || farm_mon_is_away(m) || m->origin == MON_LOAN) return FBANK_ERR_BUSY;

    int ball = 3; // Poke Ball
    if (m->origin != MON_INTERNAL) ball_res = -1; // torna nella sua Ball
    if (ball_res >= 0) {
        ball = fbank_ball_of(c->fd, ball_res);
        if (ball < 0) return FBANK_ERR_ARGS;
        if (!farm_stock_count(&f->stock, ball_res)) return FBANK_ERR_NO_BALL;
    }
    uint8_t rec[UNBOUND_BOX_SIZE];
    fbank_status st = build_record(c, m, ball, rec);
    if (st) return st;
    st = before_write(c);
    if (st) return st;

    pk_mon pm;
    unbound_decode_box(rec, &pm);
    journal j = {.op = J_SEND, .mon_id = m->id, .box = (uint16_t)box, .slot = (uint16_t)slot,
                 .old_pid = m->pid, .old_otid = m->otid, .new_pid = pm.pid, .new_otid = pm.otid};
    memcpy(j.raw, rec, UNBOUND_BOX_SIZE);
    if (ball_res >= 0) snprintf(j.ball, sizeof(j.ball), "%s", c->fd->res[ball_res].key);
    if (!journal_write(c->journal_path, &j)) return FBANK_ERR_WRITE_BANK;

    // 1) la banca riceve il Pokemon
    memset(dst, 0, sizeof(*dst));
    dst->present = true;
    dst->format = PK_FMT_UNBOUND_BOX;
    memcpy(dst->raw, rec, UNBOUND_BOX_SIZE);
    if (!write_bank(c)) {
        memset(dst, 0, sizeof(*dst));
        remove(c->journal_path);
        return FBANK_ERR_WRITE_BANK;
    }
    // 2) la fattoria lo perde. Anche qui la memoria e' gia' a scambio fatto: se la
    // fattoria non si scrive, fbank_recover lo toglie dal file al prossimo avvio.
    send_apply_farm(f, &j, ball_res);
    if (fbank_test_crash) return FBANK_ERR_PENDING;
    if (!farm_save(f, c->fd, c->farm_path)) return FBANK_ERR_PENDING;
    remove(c->journal_path);
    return FBANK_OK;
}

// --- Allenatore -------------------------------------------------------------------------

bool fbank_trainer_from_save(farm *f, const char *sav_path) {
    gen3_save save;
    if (gen3_save_load(&save, sav_path) != GEN3_OK) return false;
    pke_trainer t;
    pke_trainer_from_save(&save, &t);
    gen3_save_free(&save);
    f->trainer.known = true;
    f->trainer.otid = t.otid;
    memcpy(f->trainer.ot_name, t.ot_name, 7);
    f->trainer.gender = t.ot_gender;
    f->trainer.language = t.language;
    f->trainer.game = t.game;
    return true;
}

// --- Recupero ----------------------------------------------------------------------------

static bool slot_holds(const bank *b, unsigned box, unsigned slot, const uint8_t raw[UNBOUND_BOX_SIZE]) {
    if (box >= b->box_count || slot >= BANK_SLOTS) return false;
    const bank_slot *s = &b->boxes[box].slots[slot];
    return s->present && !memcmp(s->raw, raw, UNBOUND_BOX_SIZE);
}

fbank_recover_result fbank_recover(const char *journal_path, const char *farm_path, const char *bank_path,
                                   const farmdata *fd, char *msg, unsigned msg_size) {
    msg[0] = '\0';
    savefile_recover(journal_path);
    if (!savefile_exists(journal_path)) return FBANK_RECOVER_NONE;
    journal j;
    if (!journal_read(journal_path, &j)) {
        // Journal incompleto: la sua scrittura non e' finita, nessun file e' stato toccato.
        remove(journal_path);
        return FBANK_RECOVER_NONE;
    }
    savefile_recover(farm_path);
    savefile_recover(bank_path);
    farm *f = calloc(1, sizeof(*f)); // ~58 KB: sullo stack del 3DS (32 KB) non ci sta
    if (!f) {
        snprintf(msg, msg_size, "Memoria insufficiente");
        return FBANK_RECOVER_FAILED;
    }
    if (farm_load(f, fd, farm_path) != FARM_OK) {
        free(f);
        snprintf(msg, msg_size, "Scambio a meta': fattoria.pkf non leggibile");
        return FBANK_RECOVER_FAILED;
    }
    bank b;
    memset(&b, 0, sizeof(b));
    bank_status bs = bank_load(&b, bank_path);
    if (bs != BANK_OK && bs != BANK_NEW) {
        farm_free(f);
        free(f);
        snprintf(msg, msg_size, "Scambio a meta': banca.pkb non leggibile");
        return FBANK_RECOVER_FAILED;
    }

    bool ok = true;
    if (j.op == J_RECEIVE) {
        // Il primo file e' la fattoria: se il Pokemon c'e', la banca deve perderlo.
        if (farm_mon_find(f, j.mon_id) >= 0) {
            if (slot_holds(&b, j.box, j.slot, j.raw)) {
                memset(&b.boxes[j.box].slots[j.slot], 0, sizeof(bank_slot));
                ok = bank_save(&b, bank_path);
            }
            snprintf(msg, msg_size, "Arrivo dalla banca completato");
        } else {
            snprintf(msg, msg_size, "Arrivo dalla banca annullato: il Pokemon e' rimasto nella banca");
        }
    } else {
        // Il primo file e' la banca: se il Pokemon c'e', la fattoria deve perderlo.
        if (slot_holds(&b, j.box, j.slot, j.raw)) {
            if (farm_mon_find(f, j.mon_id) >= 0) {
                send_apply_farm(f, &j, j.ball[0] ? fd_res_find(fd, j.ball) : -1);
                ok = farm_save(f, fd, farm_path);
            }
            snprintf(msg, msg_size, "Spedizione nella banca completata");
        } else {
            snprintf(msg, msg_size, "Spedizione annullata: il Pokemon e' rimasto in fattoria");
        }
    }
    farm_free(f);
    free(f);
    bank_free(&b);
    if (!ok) {
        snprintf(msg, msg_size, "Scambio a meta': scrittura non riuscita, si riprova al prossimo avvio");
        return FBANK_RECOVER_FAILED;
    }
    remove(journal_path);
    return FBANK_RECOVER_DONE;
}
