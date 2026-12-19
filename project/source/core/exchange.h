// exchange.h - sportello di cambio fra Pokedollari (in fattoria.pkf) e Monete di
// gioco del 3DS (gamecoin.dat).
//
// Un cambio tocca due file. Come per gli scambi con la banca:
//   journal -> Monete di gioco -> fattoria -> si cancella il journal.
// Ogni cambio ha un numero (farm.exchange_seq): all'avvio fx_recover guarda le
// Monete e il numero salvato nella partita e completa o annulla.
// I valori stanno in fattoria.ini ([cambio]): 100 ₽ per una Moneta, 50 ₽ per
// rivenderla, tetto di 300 Monete.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "shop.h"

#define FX_JOURNAL FARM_DIR "/cambio.jrn"

typedef enum {
    FX_OK = 0,
    FX_ARGS,
    FX_NO_MONEY,      // Pokedollari insufficienti
    FX_NO_COINS,      // Monete di gioco insufficienti
    FX_COIN_LIMIT,    // si supererebbe il tetto delle Monete
    FX_WALLET,        // Monete di gioco non leggibili o non scrivibili
    FX_BACKUP,
    FX_PENDING,       // cambio a meta': si completa al prossimo avvio
} fx_status;

const char *fx_status_str(fx_status s);

typedef struct {
    farm *farm;
    const farmdata *fd;
    const char *farm_path;
    wallet *w;
    const char *journal_path;
    const char *backup_dir;   // NULL = niente backup (test)
    bool coins_backed_up, farm_backed_up;
} fx_ctx;

void fx_init(fx_ctx *c, farm *f, const farmdata *fd, const char *farm_path, wallet *w, const char *journal_path,
             const char *backup_dir);
// ₽ -> Monete: costa coins x prezzo_moneta.
fx_status fx_buy_coins(fx_ctx *c, unsigned coins);
// Monete -> ₽: rende coins x valore_moneta.
fx_status fx_sell_coins(fx_ctx *c, unsigned coins);

typedef enum { FX_RECOVER_NONE, FX_RECOVER_DONE, FX_RECOVER_FAILED } fx_recover_result;
// Da chiamare all'avvio, prima di caricare la partita.
fx_recover_result fx_recover(const char *journal_path, const char *farm_path, const farmdata *fd, wallet *w, char *msg,
                             unsigned msg_size);

extern int fx_test_crash; // solo per i test: spegnimento dopo le Monete (1)
