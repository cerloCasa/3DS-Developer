// shop.h - negozio della Pokebanca: prezzi, Monete di gioco e acquisti sicuri (fase 6).
//
// I prezzi arrivano da negozio.ini (stesso formato e stesse regole del
// prototipo). Le Monete di gioco stanno in gamecoin.dat (dati extra condivisi
// f000000b del 3DS): totale a 16 bit all'offset 4, mai oltre 300.
//
// Ogni acquisto o vendita tocca due cose: il Pokemon (salvataggio o banca) e
// le monete. Un journal permette di completare l'operazione se l'app si ferma
// a meta': prima si cambia il Pokemon, poi le monete.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "transfer.h"

#define COINS_MAX 300
#define SHOP_LIMITS_MAX 7
#define SHOP_TIERS_MAX (SHOP_LIMITS_MAX + 1)

typedef struct {
    unsigned nlimits;
    uint16_t limits[SHOP_LIMITS_MAX];   // BST: fascia i se limits[i-1] <= BST < limits[i]
    uint16_t sell[SHOP_TIERS_MAX];
    unsigned iv_every, bonus_iv, bonus_shiny;
    uint16_t egg[SHOP_TIERS_MAX];
    unsigned iv, ev, ev_amount, candy, pack, pack_count, move, nature, shiny;
} shop_cfg;

#define SHOP_MSG_MAX 32
typedef struct {
    char text[SHOP_MSG_MAX][128];
    bool warn[SHOP_MSG_MAX]; // true = permette di creare monete (anti-sfruttamento)
    unsigned n, nwarn;
} shop_msgs;

void shop_cfg_default(shop_cfg *c);
// Legge il testo di un negozio.ini: chiavi mancanti o non valide -> predefinite.
void shop_cfg_parse(shop_cfg *c, const char *text, shop_msgs *m);
// Legge il file; false se non esiste (c resta ai predefiniti).
bool shop_cfg_load(shop_cfg *c, const char *path, shop_msgs *m);

unsigned shop_tier(const shop_cfg *c, unsigned bst);
typedef struct {
    unsigned base, ivb, shiny, total;
} shop_sell_price;
shop_sell_price shop_sell(const shop_cfg *c, unsigned bst, unsigned perfect_ivs, bool shiny);
unsigned shop_sell_max(const shop_cfg *c);
unsigned shop_egg_price(const shop_cfg *c, unsigned family_max_bst);
unsigned shop_egg_min(const shop_cfg *c);
unsigned shop_egg_max(const shop_cfg *c);

typedef enum {
    SI_SELL, SI_EGG, SI_IV_UP, SI_IV_DOWN, SI_EV_UP, SI_EV_DOWN, SI_CANDY, SI_PACK, SI_MOVE, SI_NATURE, SI_SHINY,
    SI_COUNT
} shop_item;
unsigned shop_item_price(const shop_cfg *c, shop_item it); // 0 per vendita e uovo (dipendono dal Pokemon)
unsigned shop_item_min_price(const shop_cfg *c, shop_item it);

// --- Monete di gioco ---------------------------------------------------------
// Accesso al file gamecoin.dat, fornito dalla piattaforma (3DS: dati extra; PC: file).
typedef struct {
    void *ctx;
    bool (*load)(void *ctx, uint8_t *buf, size_t max, size_t *size);
    bool (*store)(void *ctx, const uint8_t *buf, size_t size);
} wallet;

#define GAMECOIN_MAX_SIZE 64
bool wallet_read(wallet *w, uint16_t *coins);
// Cambia solo il totale (offset 4) e rilegge per verifica. backup_dir: copia
// del file originale prima della prima scrittura (se *backed_up e' false).
bool wallet_write(wallet *w, uint16_t coins, const char *backup_dir, bool *backed_up);

// Portafoglio su file normale (test su PC).
bool wallet_file_load(void *path, uint8_t *buf, size_t max, size_t *size);
bool wallet_file_store(void *path, const uint8_t *buf, size_t size);

// --- Transazioni ----------------------------------------------------------------
typedef enum {
    SHOP_OK = 0,
    SHOP_NO_COINS,     // monete insufficienti
    SHOP_COIN_LIMIT,   // si supererebbero 300 monete
    SHOP_WALLET,       // Monete di gioco non leggibili o non scrivibili
    SHOP_MON,          // scrittura del Pokemon non riuscita (vedi xfer)
    SHOP_PENDING,      // Pokemon cambiato ma monete non aggiornate: si sistema al riavvio
} shop_status;

typedef struct {
    xfer_ctx *x;
    wallet *w;
    const char *journal_path;
    const char *backup_dir;
    bool coins_backed_up;
    xfer_status last_xfer; // dettaglio dell'errore SHOP_MON
} shop_ctx;

// Cambia lo slot (PC se !bank, altrimenti banca) da `old` a `neu` (NULL = vuoto)
// e aggiunge `delta` monete (negativo = prezzo).
shop_status shop_commit(shop_ctx *s, bool bank, unsigned box, unsigned slot, const uint8_t *old, const uint8_t *neu,
                        int delta);
const char *shop_status_str(const shop_ctx *s, shop_status st);

// All'avvio: completa un acquisto o una vendita interrotti.
recover_result shop_recover(const char *journal_path, const char *bank_path, wallet *w, char *msg, unsigned msg_size);
