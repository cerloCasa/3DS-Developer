// banktest - prova su PC di scrittura del salvataggio, banca e spostamenti.
//
//   banktest <file.sav originale> <cartella di lavoro>
//
// Lavora solo su copie dentro la cartella di lavoro: l'originale non si tocca.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bank.h"
#include "gen3save.h"
#include "savefile.h"
#include "transfer.h"
#include "unbound.h"

extern int xfer_test_crash;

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

static char SAV[512], BANK[512], JRN[512], BAK[512], WORK[256];

static void reset_files(const char *orig) {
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
}

// Il salvataggio sul disco e' valido e il gioco lo accetterebbe?
static bool disk_save_ok(gen3_save *out) {
    if (gen3_save_load(out, SAV) != GEN3_OK) return false;
    return unbound_detect(out) && unbound_checksums_ok(out);
}

static unsigned copies(const gen3_save *s, const uint8_t *raw) {
    uint8_t r[UNBOUND_BOX_SIZE];
    unsigned n = 0;
    for (unsigned b = 0; b <= UNBOUND_PRESET_BOX; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++)
            n += unbound_box_raw(s, b, k, r) && memcmp(r, raw, UNBOUND_BOX_SIZE) == 0;
    return n;
}

// Primo Pokemon presente una sola volta nel PC (la fixture ha dei doppioni
// apposta, e il recupero li considera "ancora nel gioco").
static bool find_mon(const gen3_save *s, unsigned *box, unsigned *slot, uint8_t *raw) {
    for (unsigned b = 0; b < UNBOUND_BOX_COUNT; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++)
            if (unbound_box_raw(s, b, k, raw) && !unbound_box_slot_empty(raw) && copies(s, raw) == 1) {
                *box = b;
                *slot = k;
                return true;
            }
    return false;
}

static bool find_empty(const gen3_save *s, unsigned from, unsigned *box, unsigned *slot) {
    uint8_t r[UNBOUND_BOX_SIZE];
    for (unsigned b = from; b < UNBOUND_BOX_COUNT; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++)
            if (unbound_box_raw(s, b, k, r) && unbound_box_slot_empty(r)) {
                *box = b;
                *slot = k;
                return true;
            }
    return false;
}

static unsigned pc_total(const gen3_save *s) {
    uint8_t r[UNBOUND_BOX_SIZE];
    unsigned n = 0;
    for (unsigned b = 0; b <= UNBOUND_PRESET_BOX; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++) n += unbound_box_raw(s, b, k, r) && !unbound_box_slot_empty(r);
    return n;
}

// Pokemon totali fra gioco e banca, letti dai file: non devono mai cambiare.
static unsigned world_total(void) {
    gen3_save s;
    bank b;
    if (gen3_save_load(&s, SAV) != GEN3_OK) return 9999;
    unsigned n = pc_total(&s);
    gen3_save_free(&s);
    if (bank_load(&b, BANK) > BANK_NEW) return 9999;
    n += bank_total(&b);
    bank_free(&b);
    return n;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "uso: %s <file.sav> <cartella di lavoro>\n", argv[0]);
        return 2;
    }
    snprintf(WORK, sizeof(WORK), "%s", argv[2]);
    savefile_mkdirs(WORK);
    snprintf(SAV, sizeof(SAV), "%s/test.sav", WORK);
    snprintf(BANK, sizeof(BANK), "%s/banca.pkb", WORK);
    snprintf(JRN, sizeof(JRN), "%s/journal.dat", WORK);
    snprintf(BAK, sizeof(BAK), "%s/backup", WORK);

    printf("== Salvataggio originale\n");
    reset_files(argv[1]);
    gen3_save s;
    CHECK(disk_save_ok(&s));
    unsigned total0 = pc_total(&s);
    printf("  Pokemon nel PC: %u\n", total0);
    // Ricalcolo identico: riscrivere i checksum di tutte le sezioni non cambia nulla.
    {
        size_t n;
        uint8_t *orig = savefile_read(SAV, &n);
        uint8_t r[UNBOUND_BOX_SIZE];
        unsigned b, k;
        bool has = find_mon(&s, &b, &k, r);
        if (!has) find_empty(&s, 0, &b, &k), unbound_box_raw(&s, b, k, r);
        unbound_box_set(&s, b, k, r); // stessa roba: tocca le sezioni senza cambiarle
        CHECK(memcmp(orig, s.data, n) == 0);
        free(orig);
    }

    bank bk;
    CHECK(bank_load(&bk, BANK) == BANK_NEW);
    CHECK(bk.box_count == BANK_START_BOXES);
    xfer_ctx c;
    xfer_init(&c, &s, SAV, &bk, BANK, JRN, BAK);

    uint8_t raw[UNBOUND_BOX_SIZE];
    unsigned box, slot;
    if (!find_mon(&s, &box, &slot, raw)) {
        printf("Nel PC non ci sono Pokemon: serve un salvataggio con almeno un Pokemon nei box\n");
        return 1;
    }
    pk_mon before;
    unbound_box_get(&s, box, slot, &before);
    printf("== Deposito di %s (specie %u) dal box %u posto %u\n", before.nickname, before.species, box + 1, slot + 1);
    CHECK(xfer_deposit(&c, box, slot, 0, 0) == XFER_OK);
    CHECK(!savefile_exists(JRN));
    {
        gen3_save d;
        CHECK(disk_save_ok(&d));
        uint8_t r[UNBOUND_BOX_SIZE];
        unbound_box_raw(&d, box, slot, r);
        CHECK(unbound_box_slot_empty(r));
        CHECK(pc_total(&d) == total0 - 1);
        CHECK(memcmp(d.data, s.data, s.size) == 0); // disco == memoria
        gen3_save_free(&d);
        bank b2;
        CHECK(bank_load(&b2, BANK) == BANK_OK);
        CHECK(b2.boxes[0].slots[0].present && memcmp(b2.boxes[0].slots[0].raw, raw, UNBOUND_BOX_SIZE) == 0);
        bank_free(&b2);
    }
    CHECK(xfer_deposit(&c, box, slot, 0, 1) == XFER_ERR_EMPTY);
    CHECK(xfer_deposit(&c, UNBOUND_PRESET_BOX, 0, 0, 1) == XFER_ERR_READONLY);

    printf("== Spostamenti interni alla banca\n");
    CHECK(xfer_move_bank(&c, 0, 0, 3, 7) == XFER_OK);
    CHECK(!bk.boxes[0].slots[0].present && bk.boxes[3].slots[7].present);

    printf("== Prelievo in un altro posto\n");
    unsigned eb, es;
    CHECK(find_empty(&s, 1, &eb, &es));
    CHECK(xfer_withdraw(&c, 3, 7, eb, es) == XFER_OK);
    {
        gen3_save d;
        CHECK(disk_save_ok(&d));
        uint8_t r[UNBOUND_BOX_SIZE];
        unbound_box_raw(&d, eb, es, r);
        CHECK(memcmp(r, raw, UNBOUND_BOX_SIZE) == 0); // byte identici a prima del deposito
        pk_mon after;
        unbound_box_get(&d, eb, es, &after);
        CHECK(after.species == before.species && after.pid == before.pid && after.exp == before.exp);
        CHECK(pc_total(&d) == total0);
        gen3_save_free(&d);
    }
    CHECK(bank_total(&bk) == 0);
    CHECK(world_total() == total0);

    printf("== Spostamento nel PC (con scambio)\n");
    CHECK(xfer_move_pc(&c, eb, es, box, slot) == XFER_OK);
    {
        gen3_save d;
        CHECK(disk_save_ok(&d));
        uint8_t r[UNBOUND_BOX_SIZE];
        unbound_box_raw(&d, box, slot, r);
        CHECK(memcmp(r, raw, UNBOUND_BOX_SIZE) == 0);
        gen3_save_free(&d);
    }
    {
        // Tornato al suo posto: il file deve essere identico all'originale.
        size_t n1, n2;
        uint8_t *a = savefile_read(argv[1], &n1), *b = savefile_read(SAV, &n2);
        CHECK(a && b && n1 == n2 && memcmp(a, b, n1) == 0);
        free(a);
        free(b);
    }
    CHECK(xfer_move_pc(&c, 0, 0, UNBOUND_PRESET_BOX, 0) == XFER_ERR_READONLY);

    printf("== Backup\n");
    {
        unsigned nsav = 0, nbank = 0;
        DIR *d = opendir(BAK);
        struct dirent *de;
        while (d && (de = readdir(d))) {
            nsav += strncmp(de->d_name, "test_", 5) == 0;
            nbank += strncmp(de->d_name, "banca_", 6) == 0;
        }
        if (d) closedir(d);
        printf("  backup: %u del salvataggio, %u della banca\n", nsav, nbank);
        CHECK(nsav == 1); // uno solo per sessione, prima della prima scrittura
        CHECK(nbank == 1);
    }

    printf("== Salvataggio cambiato sulla SD dopo l'apertura\n");
    {
        size_t n;
        uint8_t *d = savefile_read(SAV, &n);
        d[0x10] ^= 1; // come se il gioco avesse salvato
        savefile_write(SAV, d, n);
        CHECK(xfer_deposit(&c, box, slot, 0, 0) == XFER_ERR_CHANGED);
        d[0x10] ^= 1;
        savefile_write(SAV, d, n);
        free(d);
        CHECK(world_total() == total0);
    }
    bank_free(&bk);
    gen3_save_free(&s);

    printf("== Deposito interrotto fra banca e salvataggio\n");
    reset_files(argv[1]);
    CHECK(disk_save_ok(&s));
    bank_load(&bk, BANK);
    xfer_init(&c, &s, SAV, &bk, BANK, JRN, NULL);
    xfer_test_crash = 1;
    CHECK(xfer_deposit(&c, box, slot, 2, 5) == XFER_ERR_PENDING);
    xfer_test_crash = 0;
    CHECK(savefile_exists(JRN));
    CHECK(world_total() == total0 + 1); // il momento pericoloso: copia in due posti
    bank_free(&bk);
    gen3_save_free(&s);
    char msg[160];
    CHECK(xfer_recover(JRN, BANK, msg, sizeof(msg)) == RECOVER_DONE);
    printf("  -> %s\n", msg);
    CHECK(!savefile_exists(JRN));
    CHECK(world_total() == total0);
    {
        bank b2;
        bank_load(&b2, BANK);
        CHECK(!b2.boxes[2].slots[5].present); // annullato: resta nel gioco
        bank_free(&b2);
    }

    printf("== Deposito interrotto dopo la scrittura del salvataggio (journal rimasto)\n");
    reset_files(argv[1]);
    CHECK(disk_save_ok(&s));
    bank_load(&bk, BANK);
    xfer_init(&c, &s, SAV, &bk, BANK, JRN, NULL);
    CHECK(xfer_deposit(&c, box, slot, 1, 1) == XFER_OK);
    {
        // Ricrea il journal come se la cancellazione finale non fosse avvenuta,
        // e perde anche la banca: il recupero deve rimettere il Pokemon in banca.
        bank_free(&bk);
        bank_init_empty(&bk, BANK_START_BOXES);
        bank_save(&bk, BANK);
        bank_free(&bk);
        gen3_save_free(&s);
        // journal: deposito dello stesso Pokemon
        reset_files(argv[1]);
        CHECK(disk_save_ok(&s));
        bank_load(&bk, BANK);
        xfer_init(&c, &s, SAV, &bk, BANK, JRN, NULL);
        xfer_test_crash = 1;
        xfer_deposit(&c, box, slot, 1, 1);
        xfer_test_crash = 0;
        // ora svuota a mano lo slot nel salvataggio (passo 2 completato) e togli dalla banca
        unbound_box_set(&s, box, slot, NULL);
        savefile_write(SAV, s.data, s.size);
        bank_free(&bk);
        bank_init_empty(&bk, BANK_START_BOXES);
        bank_save(&bk, BANK);
        bank_free(&bk);
        gen3_save_free(&s);
        CHECK(world_total() == total0 - 1); // il momento pericoloso opposto: sparito
        CHECK(xfer_recover(JRN, BANK, msg, sizeof(msg)) == RECOVER_DONE);
        printf("  -> %s\n", msg);
        CHECK(world_total() == total0);
        bank b2;
        bank_load(&b2, BANK);
        CHECK(b2.boxes[1].slots[1].present && memcmp(b2.boxes[1].slots[1].raw, raw, UNBOUND_BOX_SIZE) == 0);
        bank_free(&b2);
    }

    printf("== Prelievo interrotto fra salvataggio e banca\n");
    CHECK(disk_save_ok(&s));
    bank_load(&bk, BANK);
    xfer_init(&c, &s, SAV, &bk, BANK, JRN, NULL);
    xfer_test_crash = 1;
    CHECK(xfer_withdraw(&c, 1, 1, box, slot) == XFER_ERR_PENDING);
    xfer_test_crash = 0;
    bank_free(&bk);
    gen3_save_free(&s);
    CHECK(world_total() == total0 + 1);
    CHECK(xfer_recover(JRN, BANK, msg, sizeof(msg)) == RECOVER_DONE);
    printf("  -> %s\n", msg);
    CHECK(world_total() == total0);
    {
        size_t n1, n2;
        uint8_t *a = savefile_read(argv[1], &n1), *b = savefile_read(SAV, &n2);
        CHECK(a && b && n1 == n2 && memcmp(a, b, n1) == 0); // tornato com'era
        free(a);
        free(b);
    }

    printf("== Scrittura atomica: .tmp rimasto dopo la rimozione dell'originale\n");
    {
        char tmp[600];
        snprintf(tmp, sizeof(tmp), "%s.tmp", SAV);
        rename(SAV, tmp);
        CHECK(!savefile_exists(SAV));
        CHECK(savefile_recover(SAV));
        CHECK(disk_save_ok(&s));
        gen3_save_free(&s);
        FILE *f = fopen(tmp, "wb");
        fputs("mezzo file", f);
        fclose(f);
        CHECK(savefile_recover(SAV) && !savefile_exists(tmp)); // .tmp avanzato: eliminato
    }

    printf("== Banca: nomi, box nuovi, file corrotto\n");
    bank_init_empty(&bk, 2);
    bank_rename_box(&bk, 1, "Leggendari");
    CHECK(bank_add_box(&bk) && bk.box_count == 3);
    CHECK(bank_save(&bk, BANK));
    bank_free(&bk);
    CHECK(bank_load(&bk, BANK) == BANK_OK && bk.box_count == 3 && strcmp(bk.boxes[1].name, "Leggendari") == 0 &&
          strcmp(bk.boxes[2].name, "Banca 3") == 0);
    bank_free(&bk);
    {
        size_t n;
        uint8_t *d = savefile_read(BANK, &n);
        d[n - 1] ^= 0xFF;
        FILE *f = fopen(BANK, "wb");
        fwrite(d, 1, n, f);
        fclose(f);
        free(d);
        CHECK(bank_load(&bk, BANK) == BANK_ERR_CORRUPT);
        bank_free(&bk);
    }

    printf("== Giro completo: tutti i box nella banca e ritorno\n");
    reset_files(argv[1]);
    CHECK(disk_save_ok(&s));
    bank_load(&bk, BANK);
    xfer_init(&c, &s, SAV, &bk, BANK, JRN, NULL);
    {
        unsigned moved = 0, bad = 0, from[UNBOUND_BOX_COUNT * UNBOUND_BOX_SLOTS][2];
        uint8_t r[UNBOUND_BOX_SIZE];
        for (unsigned b = 0; b < UNBOUND_BOX_COUNT; b++)
            for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++) {
                if (!unbound_box_raw(&s, b, k, r) || unbound_box_slot_empty(r)) continue;
                unsigned fb, fs;
                if (!bank_find_free(&bk, 0, &fb, &fs) || xfer_deposit(&c, b, k, fb, fs) != XFER_OK) bad++;
                from[moved][0] = b;
                from[moved][1] = k;
                moved++;
            }
        printf("  depositati %u\n", moved);
        CHECK(bad == 0);
        CHECK(pc_total(&s) == total0 - moved); // resta solo il Preset
        CHECK(bank_total(&bk) == moved);
        gen3_save d;
        CHECK(disk_save_ok(&d));
        gen3_save_free(&d);
        // prelievo in ordine: la banca li ha nei primi posti
        for (unsigned i = 0; i < moved; i++)
            if (xfer_withdraw(&c, i / BANK_SLOTS, i % BANK_SLOTS, from[i][0], from[i][1]) != XFER_OK) bad++;
        CHECK(bad == 0);
        CHECK(bank_total(&bk) == 0);
        size_t n1, n2;
        uint8_t *a = savefile_read(argv[1], &n1), *b = savefile_read(SAV, &n2);
        CHECK(a && b && n1 == n2 && memcmp(a, b, n1) == 0);
        free(a);
        free(b);
    }
    bank_free(&bk);
    gen3_save_free(&s);

    printf("\n%s (%d errori)\n", fails ? "FALLITO" : "TUTTO OK", fails);
    return fails ? 1 : 0;
}
