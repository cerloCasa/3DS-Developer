#include "exchange.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "savefile.h"
#include "stats.h"

int fx_test_crash = 0;

const char *fx_status_str(fx_status s) {
    switch (s) {
    case FX_OK: return "Fatto";
    case FX_ARGS: return "Quantita' non valida";
    case FX_NO_MONEY: return "Pokedollari insufficienti";
    case FX_NO_COINS: return "Monete di gioco insufficienti";
    case FX_COIN_LIMIT: return "Si supererebbe il tetto delle Monete di gioco";
    case FX_WALLET: return "Monete di gioco non accessibili";
    case FX_BACKUP: return "Backup non riuscito";
    case FX_PENDING: return "Cambio a meta': si completa al prossimo avvio";
    }
    return "?";
}

// --- Journal ------------------------------------------------------------------------------
#define J_MAGIC "FKCAMB1"
#define J_SIZE (8 + 4 + 2 + 2 + 8)

typedef struct {
    uint32_t seq;
    uint16_t coins_before, coins_after;
    int64_t money_delta;
} journal;

static bool journal_write(const char *path, const journal *j) {
    uint8_t d[J_SIZE];
    memcpy(d, J_MAGIC, 8);
    wr32(d + 8, j->seq);
    wr16(d + 12, j->coins_before);
    wr16(d + 14, j->coins_after);
    wr32(d + 16, (uint32_t)((uint64_t)j->money_delta & 0xFFFFFFFFu));
    wr32(d + 20, (uint32_t)((uint64_t)j->money_delta >> 32));
    return savefile_write(path, d, sizeof(d));
}

static bool journal_read(const char *path, journal *j) {
    size_t n;
    uint8_t *d = savefile_read(path, &n);
    bool ok = d && n == J_SIZE && !memcmp(d, J_MAGIC, 8);
    if (ok) {
        j->seq = rd32(d + 8);
        j->coins_before = rd16(d + 12);
        j->coins_after = rd16(d + 14);
        j->money_delta = (int64_t)((uint64_t)rd32(d + 16) | (uint64_t)rd32(d + 20) << 32);
    }
    free(d);
    return ok;
}

// --- Cambi --------------------------------------------------------------------------------

void fx_init(fx_ctx *c, farm *f, const farmdata *fd, const char *farm_path, wallet *w, const char *journal_path,
             const char *backup_dir) {
    memset(c, 0, sizeof(*c));
    c->farm = f;
    c->fd = fd;
    c->farm_path = farm_path;
    c->w = w;
    c->journal_path = journal_path;
    c->backup_dir = backup_dir;
}

static fx_status commit(fx_ctx *c, uint16_t before, uint16_t after, int64_t delta) {
    if (savefile_exists(c->journal_path)) return FX_PENDING;
    if (c->backup_dir && !c->farm_backed_up && savefile_exists(c->farm_path)) {
        if (!savefile_backup(c->farm_path, c->backup_dir, 10)) return FX_BACKUP;
        c->farm_backed_up = true;
    }
    farm *f = c->farm;
    journal j = {f->exchange_seq + 1, before, after, delta};
    if (!journal_write(c->journal_path, &j)) return FX_WALLET;
    // 1) le Monete di gioco
    if (!wallet_write(c->w, after, c->backup_dir, &c->coins_backed_up)) {
        remove(c->journal_path);
        return FX_WALLET;
    }
    // 2) la partita. Da qui in memoria il cambio e' fatto: se il file non si scrive,
    // il journal resta e fx_recover lo completa al prossimo avvio.
    f->money += delta;
    stats_coins(f, (int)after - (int)before, f->last_seen);
    f->exchange_seq = j.seq;
    if (fx_test_crash) return FX_PENDING;
    if (!farm_save(f, c->fd, c->farm_path)) return FX_PENDING;
    remove(c->journal_path);
    return FX_OK;
}

fx_status fx_buy_coins(fx_ctx *c, unsigned coins) {
    if (!coins || coins > 9999) return FX_ARGS;
    uint16_t have;
    if (!wallet_read(c->w, &have)) return FX_WALLET;
    if ((unsigned)have + coins > c->fd->cfg.coin_max) return FX_COIN_LIMIT;
    int64_t cost = (int64_t)coins * c->fd->cfg.coin_price;
    if (c->farm->money < cost) return FX_NO_MONEY;
    return commit(c, have, (uint16_t)(have + coins), -cost);
}

fx_status fx_sell_coins(fx_ctx *c, unsigned coins) {
    if (!coins || coins > 9999) return FX_ARGS;
    uint16_t have;
    if (!wallet_read(c->w, &have)) return FX_WALLET;
    if (have < coins) return FX_NO_COINS;
    return commit(c, have, (uint16_t)(have - coins), (int64_t)coins * c->fd->cfg.coin_value);
}

// --- Recupero -----------------------------------------------------------------------------

fx_recover_result fx_recover(const char *journal_path, const char *farm_path, const farmdata *fd, wallet *w, char *msg,
                             unsigned msg_size) {
    msg[0] = '\0';
    savefile_recover(journal_path);
    if (!savefile_exists(journal_path)) return FX_RECOVER_NONE;
    journal j;
    if (!journal_read(journal_path, &j)) {
        remove(journal_path); // journal incompleto: nulla era cambiato
        return FX_RECOVER_NONE;
    }
    savefile_recover(farm_path);
    farm *f = calloc(1, sizeof(*f)); // ~58 KB: sullo stack del 3DS (32 KB) non ci sta
    if (!f) {
        snprintf(msg, msg_size, "Memoria insufficiente");
        return FX_RECOVER_FAILED;
    }
    if (farm_load(f, fd, farm_path) != FARM_OK) {
        free(f);
        snprintf(msg, msg_size, "Cambio a meta': fattoria.pkf non leggibile");
        return FX_RECOVER_FAILED;
    }
    bool ok = true;
    if (f->exchange_seq >= j.seq) {
        snprintf(msg, msg_size, "Cambio completato");
    } else {
        uint16_t coins;
        if (!wallet_read(w, &coins)) {
            farm_free(f);
            free(f);
            snprintf(msg, msg_size, "Cambio a meta': Monete di gioco non accessibili");
            return FX_RECOVER_FAILED;
        }
        if (coins == j.coins_before) {
            snprintf(msg, msg_size, "Cambio annullato: nulla e' cambiato");
        } else {
            // Le Monete sono state scritte: la partita riceve (o paga) i Pokedollari.
            f->money += j.money_delta;
            f->exchange_seq = j.seq;
            ok = farm_save(f, fd, farm_path);
            snprintf(msg, msg_size, "Cambio completato");
        }
    }
    farm_free(f);
    free(f);
    if (!ok) {
        snprintf(msg, msg_size, "Cambio a meta': scrittura non riuscita, si riprova al prossimo avvio");
        return FX_RECOVER_FAILED;
    }
    remove(journal_path);
    return FX_RECOVER_DONE;
}
