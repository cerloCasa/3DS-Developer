// shoptest - prova su PC del nucleo del negozio: configurazione, prezzi,
// Monete di gioco e transazioni con recupero.
//
//   shoptest <file.sav originale> <cartella di lavoro> <negozio.ini>
//
// Lavora solo su copie dentro la cartella di lavoro: l'originale non si tocca.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bank.h"
#include "bytes.h"
#include "gen3save.h"
#include "pkedit.h"
#include "savefile.h"
#include "shop.h"
#include "transfer.h"
#include "unbound.h"

extern int shop_test_crash;

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (c) {                                                                                                       \
            printf("  ok   %s\n", #c);                                                                             \
        } else {                                                                                                       \
            printf("  FAIL %s  (riga %d)\n", #c, __LINE__);                                                         \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

static char SAV[512], BANK[512], JRN[512], SJRN[512], BAK[512], COIN[512];

static void set_coins_file(uint16_t v) {
    uint8_t d[20] = {0};
    memcpy(d, "\x00\x00\x00\x00", 4);
    wr16(d + 4, v);
    savefile_write(COIN, d, sizeof(d));
}

static uint16_t coins_on_disk(void) {
    size_t n;
    uint8_t *d = savefile_read(COIN, &n);
    uint16_t v = d && n >= 6 ? rd16(d + 4) : 0xFFFF;
    free(d);
    return v;
}

static void reset(const char *orig) {
    size_t n;
    uint8_t *d = savefile_read(orig, &n);
    if (!d) {
        printf("originale non leggibile\n");
        exit(2);
    }
    savefile_write(SAV, d, n);
    free(d);
    remove(BANK);
    remove(JRN);
    remove(SJRN);
}

static bool find_mon(const gen3_save *s, unsigned *box, unsigned *slot, uint8_t *raw) {
    for (unsigned b = 0; b < UNBOUND_BOX_COUNT; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++)
            if (unbound_box_raw(s, b, k, raw) && !unbound_box_slot_empty(raw) && !pke_is_egg(raw)) {
                *box = b;
                *slot = k;
                return true;
            }
    return false;
}

static bool slot_is(const char *path, unsigned box, unsigned slot, const uint8_t *want) {
    gen3_save s;
    if (gen3_save_load(&s, path) != GEN3_OK) return false;
    uint8_t r[UNBOUND_BOX_SIZE];
    bool ok = unbound_box_raw(&s, box, slot, r) && unbound_checksums_ok(&s);
    if (ok) ok = want ? memcmp(r, want, UNBOUND_BOX_SIZE) == 0 : unbound_box_slot_empty(r);
    gen3_save_free(&s);
    return ok;
}

static void test_config(const char *ini) {
    printf("== configurazione\n");
    shop_cfg c, d;
    shop_msgs m;
    shop_cfg_default(&d);
    CHECK(shop_cfg_load(&c, ini, &m));
    CHECK(m.n == 0);
    CHECK(memcmp(&c, &d, sizeof(c)) == 0); // il file incluso = i predefiniti
    CHECK(!shop_cfg_load(&c, "/non/esiste.ini", &m));

    shop_cfg_parse(&c, "[strumenti]\ncromatico = 5\nnatura = abc\n", &m);
    CHECK(c.shiny == 5);
    CHECK(c.nature == 10);
    CHECK(m.nwarn == 1); // cromatico 5 <= bonus 10
    shop_cfg_parse(&c, "[uovo]\nfasce = 1, 2, 3, 4\n", &m);
    CHECK(m.nwarn == 4); // ogni fascia rivendibile in guadagno
    shop_cfg_parse(&c, "[fasce]\nlimiti = 500, 400, 580\n", &m);
    CHECK(c.nlimits == 3 && c.limits[0] == 400);
    shop_cfg_parse(&c, "[fasce]\nlimiti = 300\n[vendita]\nfasce=1,5\n[uovo]\nfasce = 8, 30\n", &m);
    CHECK(c.nlimits == 1 && c.limits[0] == 300 && c.sell[1] == 5 && c.egg[1] == 30);
    CHECK(m.nwarn == 0);
    shop_cfg_parse(&c, "[vendita]\niv_perfetti_ogni = 0\n", &m);
    CHECK(c.iv_every == 3); // 0 non valido: niente divisione per zero
}

static void test_prices(void) {
    printf("== prezzi\n");
    shop_cfg c;
    shop_cfg_default(&c);
    CHECK(shop_tier(&c, 399) == 0 && shop_tier(&c, 400) == 1 && shop_tier(&c, 579) == 2 && shop_tier(&c, 580) == 3);
    shop_sell_price p = shop_sell(&c, 600, 6, true);
    CHECK(p.base == 8 && p.ivb == 2 && p.shiny == 10 && p.total == 20);
    CHECK(shop_sell(&c, 300, 2, false).total == 1);
    CHECK(shop_sell_max(&c) == 20);
    CHECK(shop_egg_price(&c, 600) == 40); // Gible
    CHECK(shop_egg_price(&c, 535) == 20); // Zubat
    CHECK(shop_egg_min(&c) == 6 && shop_egg_max(&c) == 40);
    CHECK(shop_item_price(&c, SI_IV_DOWN) == 1 && shop_item_price(&c, SI_SHINY) == 60);
    CHECK(shop_item_min_price(&c, SI_EGG) == 6);
}

static void test_wallet(void) {
    printf("== Monete di gioco\n");
    wallet w = {COIN, wallet_file_load, wallet_file_store};
    uint16_t v;
    set_coins_file(123);
    CHECK(wallet_read(&w, &v) && v == 123);
    bool backed = false;
    CHECK(wallet_write(&w, 300, BAK, &backed) && backed);
    CHECK(coins_on_disk() == 300);
    CHECK(!wallet_write(&w, 301, NULL, NULL));
    set_coins_file(999); // valore impossibile: non si tocca
    CHECK(!wallet_read(&w, &v));
    CHECK(!wallet_write(&w, 5, NULL, NULL) && coins_on_disk() == 999);
}

static void test_commit(const char *orig) {
    printf("== acquisti e vendite\n");
    reset(orig);
    gen3_save s;
    bank bk;
    CHECK(gen3_save_load(&s, SAV) == GEN3_OK);
    CHECK(bank_load(&bk, BANK) == BANK_NEW);
    xfer_ctx x;
    xfer_init(&x, &s, SAV, &bk, BANK, JRN, NULL);
    wallet w = {COIN, wallet_file_load, wallet_file_store};
    shop_ctx sc = {.x = &x, .w = &w, .journal_path = SJRN, .backup_dir = BAK};

    unsigned box, slot;
    uint8_t old[UNBOUND_BOX_SIZE], neu[UNBOUND_BOX_SIZE];
    CHECK(find_mon(&s, &box, &slot, old));
    memcpy(neu, old, sizeof(neu));
    if (pke_iv(neu, 0, 1) != PKE_OK) CHECK(pke_iv(neu, 0, -1) == PKE_OK);
    CHECK(memcmp(neu, old, sizeof(neu)) != 0);

    // IV +1 per 1 moneta
    set_coins_file(10);
    CHECK(shop_commit(&sc, false, box, slot, old, neu, -1) == SHOP_OK);
    CHECK(coins_on_disk() == 9);
    CHECK(slot_is(SAV, box, slot, neu));
    CHECK(!savefile_exists(SJRN));

    // Monete insufficienti: nulla cambia
    set_coins_file(0);
    CHECK(shop_commit(&sc, false, box, slot, neu, old, -1) == SHOP_NO_COINS);
    CHECK(slot_is(SAV, box, slot, neu) && coins_on_disk() == 0);

    // Oltre 300: la vendita non si fa
    set_coins_file(295);
    CHECK(shop_commit(&sc, false, box, slot, neu, NULL, 8) == SHOP_COIN_LIMIT);
    CHECK(slot_is(SAV, box, slot, neu));

    // Il Pokemon non e' piu' quello atteso: nessuna moneta spesa
    set_coins_file(50);
    CHECK(shop_commit(&sc, false, box, slot, old, neu, -1) == SHOP_MON);
    CHECK(coins_on_disk() == 50 && !savefile_exists(SJRN));

    // Vendita: slot vuoto, monete in piu'
    CHECK(shop_commit(&sc, false, box, slot, neu, NULL, 3) == SHOP_OK);
    CHECK(slot_is(SAV, box, slot, NULL) && coins_on_disk() == 53);

    // Uovo nello slot vuoto (qui il vecchio Pokemon fa da "uovo")
    CHECK(shop_commit(&sc, false, box, slot, NULL, old, -20) == SHOP_OK);
    CHECK(slot_is(SAV, box, slot, old) && coins_on_disk() == 33);

    // Nella banca
    CHECK(shop_commit(&sc, true, 0, 0, NULL, neu, -1) == SHOP_OK);
    {
        bank b2;
        CHECK(bank_load(&b2, BANK) == BANK_OK);
        CHECK(b2.boxes[0].slots[0].present && memcmp(b2.boxes[0].slots[0].raw, neu, UNBOUND_BOX_SIZE) == 0);
        bank_free(&b2);
    }
    CHECK(coins_on_disk() == 32);

    // Interruzione dopo il Pokemon: al riavvio le monete si sistemano
    char msg[160];
    shop_test_crash = 1;
    CHECK(shop_commit(&sc, false, box, slot, old, neu, -5) == SHOP_PENDING);
    shop_test_crash = 0;
    CHECK(coins_on_disk() == 32 && savefile_exists(SJRN));
    CHECK(shop_recover(SJRN, BANK, &w, msg, sizeof(msg)) == RECOVER_DONE);
    printf("       %s\n", msg);
    CHECK(coins_on_disk() == 27 && !savefile_exists(SJRN));
    CHECK(shop_recover(SJRN, BANK, &w, msg, sizeof(msg)) == RECOVER_NONE);
    gen3_save_free(&s);
    bank_free(&bk);
}

static void test_interrupted_before(const char *orig) {
    printf("== interruzione prima del Pokemon\n");
    reset(orig);
    gen3_save s;
    bank bk;
    CHECK(gen3_save_load(&s, SAV) == GEN3_OK);
    CHECK(bank_load(&bk, BANK) == BANK_NEW);
    xfer_ctx x;
    xfer_init(&x, &s, SAV, &bk, BANK, JRN, NULL);
    wallet w = {COIN, wallet_file_load, wallet_file_store};
    shop_ctx sc = {.x = &x, .w = &w, .journal_path = SJRN, .backup_dir = NULL};
    unsigned box, slot;
    uint8_t old[UNBOUND_BOX_SIZE], neu[UNBOUND_BOX_SIZE];
    CHECK(find_mon(&s, &box, &slot, old));
    memcpy(neu, old, sizeof(neu));
    if (pke_iv(neu, 1, 1) != PKE_OK) CHECK(pke_iv(neu, 1, -1) == PKE_OK);
    set_coins_file(40);
    shop_test_crash = 1;
    CHECK(shop_commit(&sc, false, box, slot, old, neu, -1) == SHOP_PENDING);
    shop_test_crash = 0;
    gen3_save_free(&s);
    bank_free(&bk);
    // Il journal resta, ma rimettiamo il salvataggio com'era: come se il
    // Pokemon non fosse mai stato scritto.
    size_t n;
    uint8_t *d = savefile_read(orig, &n);
    savefile_write(SAV, d, n);
    free(d);
    char msg[160];
    CHECK(shop_recover(SJRN, BANK, &w, msg, sizeof(msg)) == RECOVER_DONE);
    printf("       %s\n", msg);
    CHECK(coins_on_disk() == 40 && !savefile_exists(SJRN));
    CHECK(slot_is(SAV, box, slot, old));
}

int main(int argc, char **argv) {
    if (argc < 4) {
        printf("uso: shoptest <file.sav> <cartella di lavoro> <negozio.ini>\n");
        return 2;
    }
    savefile_mkdirs(argv[2]);
    snprintf(SAV, sizeof(SAV), "%s/test.sav", argv[2]);
    snprintf(BANK, sizeof(BANK), "%s/banca.pkb", argv[2]);
    snprintf(JRN, sizeof(JRN), "%s/journal.dat", argv[2]);
    snprintf(SJRN, sizeof(SJRN), "%s/negozio.jrn", argv[2]);
    snprintf(BAK, sizeof(BAK), "%s/backup", argv[2]);
    snprintf(COIN, sizeof(COIN), "%s/gamecoin.dat", argv[2]);
    test_config(argv[3]);
    test_prices();
    test_wallet();
    test_commit(argv[1]);
    test_interrupted_before(argv[1]);
    printf("\n%d errori\n", fails);
    return fails != 0;
}
