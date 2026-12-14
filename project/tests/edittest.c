// edittest - prova su PC del motore di modifica (fase 4) e delle uova (fase 5).
//
//   edittest <cartella con .sav e .gba> <cartella dati> <file .sav di uscita>
//
// Lavora su un salvataggio con Zubat nel box 1 (quello dell'utente) e scrive
// in <uscita> una copia con un uovo e uno Zubat modificato, da provare nel gioco.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "library.h"
#include "pkedit.h"
#include "savefile.h"

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("  FAIL %s  (riga %d)\n", #c, __LINE__);                                                         \
            fails++;                                                                                                   \
        } else {                                                                                                       \
            printf("  ok   %s\n", #c);                                                                             \
        }                                                                                                              \
    } while (0)

static library lib;
static session ses;
static gamedata gd;

static unsigned find_species(const char *name) {
    for (unsigned i = 1; i < gd.species_count; i++)
        if (gd.species[i].name && strcmp(gd.species[i].name, name) == 0) return i;
    return 0;
}

static unsigned ivs_of(const uint8_t *r, unsigned st) { return (rd32(r + 54) >> (5 * st)) & 0x1F; }

static void print_mon(const char *tag, const uint8_t *r) {
    pk_mon m;
    unbound_decode_box(r, &m);
    uint16_t mv[4];
    pke_moves(r, mv);
    printf("  %s: %s Lv%u %s %c%s%s  IV %u/%u/%u/%u/%u/%u  EV %u/%u/%u/%u/%u/%u  mosse %s/%s/%s/%s\n", tag,
           gd_species_name(&gd, m.species), pke_level(r, &gd), pk_nature_name(pk_nature(&m)), pke_gender(r, &gd),
           pke_is_shiny(r) ? " cromatico" : "", m.is_egg ? " UOVO" : "", m.ivs[0], m.ivs[1], m.ivs[2], m.ivs[3],
           m.ivs[4], m.ivs[5], m.evs[0], m.evs[1], m.evs[2], m.evs[3], m.evs[4], m.evs[5], gd_move_name(&gd, mv[0]),
           gd_move_name(&gd, mv[1]), gd_move_name(&gd, mv[2]), gd_move_name(&gd, mv[3]));
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "uso: %s <cartella .sav+.gba> <cartella dati> <uscita.sav>\n", argv[0]);
        return 2;
    }
    if (!gamedata_load(&gd, argv[2])) return 2;
    const char *dirs[] = {argv[1]};
    library_scan_dirs(&lib, dirs, 1);
    if (!lib.count || !session_open(&ses, &lib.items[0], &gd, NULL) || !ses.has_rom) {
        printf("salvataggio o ROM non trovati\n");
        return 2;
    }
    uint8_t orig[58], r[58];
    CHECK(unbound_box_raw(&ses.save, 0, 0, orig) && !unbound_box_slot_empty(orig));
    print_mon("originale", orig);

    printf("== IV\n");
    memcpy(r, orig, 58);
    unsigned atk = ivs_of(r, PK_ATK);
    uint32_t flags = rd32(r + 54) & 0xC0000000u;
    if (atk < 31) {
        CHECK(pke_iv(r, PK_ATK, +1) == PKE_OK && ivs_of(r, PK_ATK) == atk + 1);
        CHECK(pke_iv(r, PK_ATK, -1) == PKE_OK && memcmp(r, orig, 58) == 0);
    }
    for (int i = 0; i < 40; i++) pke_iv(r, PK_SPE, +1);
    CHECK(ivs_of(r, PK_SPE) == 31 && pke_iv(r, PK_SPE, +1) == PKE_LIMIT);
    for (int i = 0; i < 40; i++) pke_iv(r, PK_SPE, -1);
    CHECK(ivs_of(r, PK_SPE) == 0 && pke_iv(r, PK_SPE, -1) == PKE_LIMIT);
    CHECK((rd32(r + 54) & 0xC0000000u) == flags && ivs_of(r, PK_HP) == ivs_of(orig, PK_HP));

    printf("== EV\n");
    memcpy(r, orig, 58);
    for (int i = 0; i < 30; i++) pke_ev(r, PK_ATK, +10);
    CHECK(r[44 + PK_ATK] == 252 && pke_ev(r, PK_ATK, +10) == PKE_LIMIT);
    for (int i = 0; i < 30; i++) pke_ev(r, PK_SPA, +10);
    unsigned tot = 0;
    for (int i = 0; i < 6; i++) tot += r[44 + i];
    CHECK(tot == 510 && pke_ev(r, PK_SPD, +10) == PKE_LIMIT);
    CHECK(pke_ev(r, PK_ATK, -10) == PKE_OK && r[44 + PK_ATK] == 242);
    for (int i = 0; i < 30; i++) pke_ev(r, PK_DEF, -10);
    CHECK(r[44 + PK_DEF] == 0 && pke_ev(r, PK_DEF, -10) == PKE_LIMIT);

    printf("== Natura (25 nature, genere/abilita'/cromatico invariati)\n");
    {
        unsigned bad = 0;
        char g0 = pke_gender(orig, &gd);
        for (unsigned n = 0; n < 25; n++) {
            memcpy(r, orig, 58);
            pke_status st = pke_set_nature(r, &gd, n);
            if (n == rd32(orig) % 25) {
                bad += st != PKE_ALREADY;
                continue;
            }
            bad += st != PKE_OK || rd32(r) % 25 != n || pke_gender(r, &gd) != g0 || (rd32(r) & 1) != (rd32(orig) & 1) ||
                   pke_is_shiny(r) || memcmp(r + 4, orig + 4, 54) != 0;
        }
        CHECK(bad == 0);
    }

    printf("== Cromatico\n");
    memcpy(r, orig, 58);
    CHECK(!pke_is_shiny(r) && pke_make_shiny(r, &gd) == PKE_OK && pke_is_shiny(r));
    CHECK(rd32(r) % 25 == rd32(orig) % 25 && pke_gender(r, &gd) == pke_gender(orig, &gd) && (rd32(r) & 1) == (rd32(orig) & 1));
    CHECK(pke_make_shiny(r, &gd) == PKE_ALREADY);
    CHECK(pke_set_nature(r, &gd, 3) == PKE_OK && pke_is_shiny(r) && rd32(r) % 25 == 3); // resta cromatico
    {
        // Tutte le nature da cromatico, con OTID diversi.
        unsigned bad = 0;
        for (uint32_t ot = 1; ot < 200; ot += 7)
            for (unsigned n = 0; n < 25; n++) {
                uint32_t pid;
                bad += !pke_find_pid(ot * 2654435761u, ot * 40503u, n, true, 'F', 127, 1, &pid) ||
                       pid % 25 != n || (pid & 0xFF) >= 127 || !(pid & 1) ||
                       ((((ot * 40503u) >> 16) ^ ((ot * 40503u) & 0xFFFF) ^ (pid >> 16) ^ (pid & 0xFFFF)) & 0xFFFF) >= 16;
            }
        CHECK(bad == 0);
    }

    printf("== Livello e mosse\n");
    memcpy(r, orig, 58);
    unsigned lv0 = pke_level(r, &gd);
    pke_levelup lu;
    CHECK(pke_level_up(r, &gd, &ses.rom, 1, &lu) == PKE_OK && pke_level(r, &gd) == lv0 + 1 && lu.to == lv0 + 1);
    printf("  Lv %u -> %u: %u imparate, %u saltate\n", lu.from, lu.to, lu.nlearned, lu.nskipped);
    CHECK(pke_level_up(r, &gd, &ses.rom, 5, &lu) == PKE_OK && pke_level(r, &gd) == lv0 + 6);
    for (unsigned i = 0; i < lu.nlearned; i++) printf("  imparata %s\n", gd_move_name(&gd, lu.learned[i]));
    for (unsigned i = 0; i < lu.nskipped; i++) printf("  saltata (mosse piene) %s\n", gd_move_name(&gd, lu.skipped[i]));
    CHECK(pke_level_up(r, &gd, &ses.rom, 200, &lu) == PKE_OK && pke_level(r, &gd) == 100);
    CHECK(pke_level_up(r, &gd, &ses.rom, 1, &lu) == PKE_LIMIT);
    memcpy(r, orig, 58);
    uint16_t learn[64];
    unsigned nl = pke_learnable(r, &ses.rom, learn, 64);
    printf("  mosse comprabili: %u (prima %s)\n", nl, nl ? gd_move_name(&gd, learn[0]) : "-");
    CHECK(nl > 0);
    r[36] = 0xFF; // PP Up su tutte
    uint16_t mv[4];
    pke_moves(orig, mv);
    unsigned slot = 0;
    while (slot < 3 && mv[slot]) slot++;
    CHECK(pke_set_move(r, &ses.rom, 3, learn[0]) == PKE_OK);
    uint16_t mv2[4];
    pke_moves(r, mv2);
    CHECK(mv2[slot] == learn[0] && ((r[36] >> (2 * slot)) & 3) == 0);
    CHECK(pke_set_move(r, &ses.rom, 0, learn[0]) == PKE_KNOWN);
    CHECK(pke_set_move(r, &ses.rom, 0, 1 /* Pound */) == PKE_NOT_LEARNABLE);

    printf("== Uova: chi si puo' comprare\n");
    unsigned zubat = 41, golbat = 42, dratini = 147, mewtwo = 150, pichu = 172, ditto = 132;
    unsigned gible = find_species("Gible"), beldum = find_species("Beldum"), sandshrew = 27;
    uint16_t by;
    CHECK(session_egg_check(&ses, zubat, &by) == PKE_EGG_OK && by == zubat);
    CHECK(session_egg_check(&ses, golbat, &by) == PKE_EGG_NOT_BASE);
    CHECK(session_egg_check(&ses, dratini, &by) == PKE_EGG_LOCKED);
    CHECK(session_egg_check(&ses, mewtwo, &by) == PKE_EGG_NO_BREED);
    CHECK(session_egg_check(&ses, ditto, &by) == PKE_EGG_NO_BREED);
    CHECK(session_egg_check(&ses, pichu, &by) == PKE_EGG_LOCKED); // baby: si alleva, ma Pikachu non e' catturato
    CHECK(gible && session_egg_check(&ses, gible, &by) == PKE_EGG_OK);
    CHECK(session_egg_check(&ses, sandshrew, &by) == PKE_EGG_OK); // sbloccato dal Sandshrew di Alola (stesso numero)
    printf("  Sandshrew sbloccato da %s #%u\n", gd_species_name(&gd, by), by);

    printf("== Uova: costruzione\n");
    pke_trainer t;
    pke_trainer_from_save(&ses.save, &t);
    printf("  allenatore OTID %08X lingua %u gioco %u genere %u\n", (unsigned)t.otid, t.language, t.game, t.ot_gender);
    uint8_t egg[58];
    CHECK(pke_egg_build(egg, &gd, &ses.rom, &t, gible, 'F', 3, 12345) == PKE_OK);
    print_mon("uovo", egg);
    {
        pk_mon m;
        unbound_decode_box(egg, &m);
        gbarom_breeding b;
        gbarom_species_breeding(&ses.rom, gible, &b);
        CHECK(m.present && m.is_egg && m.species == gible && pk_nature(&m) == 3 && pke_gender(egg, &gd) == 'F');
        CHECK(!pke_is_shiny(egg) && m.friendship == b.egg_cycles && m.otid == t.otid && m.ball == 3);
        CHECK(m.evs[0] + m.evs[1] + m.evs[2] + m.evs[3] + m.evs[4] + m.evs[5] == 0 && !m.hidden_ability);
        CHECK(m.moves[0] != 0);
        CHECK(pke_iv(egg, 0, 1) == PKE_EGG && pke_make_shiny(egg, &gd) == PKE_EGG);
    }
    CHECK(pke_egg_build(egg, &gd, &ses.rom, &t, beldum, 'M', 0, 1) == PKE_GENDER);
    CHECK(pke_egg_build(egg, &gd, &ses.rom, &t, beldum, 'N', 0, 1) == PKE_OK);
    CHECK(pke_egg_build(egg, &gd, &ses.rom, &t, zubat, 'N', 0, 1) == PKE_GENDER);
    {
        // 2000 uova a caso: mai cromatiche, sempre natura e genere chiesti, IV vari.
        unsigned bad = 0, perfect = 0, abil1 = 0;
        for (uint32_t seed = 1; seed <= 2000; seed++) {
            unsigned n = seed % 25;
            char g = seed & 1 ? 'M' : 'F';
            if (pke_egg_build(egg, &gd, &ses.rom, &t, zubat, g, n, seed) != PKE_OK) {
                bad++;
                continue;
            }
            bad += pke_is_shiny(egg) || rd32(egg) % 25 != n || pke_gender(egg, &gd) != g || !pke_is_egg(egg);
            perfect += ivs_of(egg, 0) == 31;
            abil1 += rd32(egg) & 1;
        }
        printf("  IV PS = 31 in %u uova su 2000, abilita' 2 in %u\n", perfect, abil1);
        CHECK(bad == 0 && perfect > 20 && perfect < 140 && abil1 > 800 && abil1 < 1200);
    }

    printf("== Scrittura su una copia del salvataggio\n");
    {
        const char *out = argv[3];
        size_t n;
        uint8_t *d = savefile_read(lib.items[0].sav_path, &n);
        CHECK(d && savefile_write(out, d, n));
        free(d);
        gen3_save s;
        CHECK(gen3_save_load(&s, out) == GEN3_OK);
        bank bk;
        bank_init_empty(&bk, 1);
        xfer_ctx c;
        xfer_init(&c, &s, out, &bk, "/tmp/edittest-banca.pkb", "/tmp/edittest-journal.dat", NULL);
        unsigned eb, es;
        CHECK(unbound_pc_find_free(&s, &eb, &es));
        CHECK(pke_egg_build(egg, &gd, &ses.rom, &t, zubat, 'M', 10 /* Timid */, 2026) == PKE_OK); // 15 cicli: si schiude presto
        CHECK(xfer_pc_replace(&c, eb, es, NULL, egg) == XFER_OK);
        CHECK(xfer_pc_replace(&c, eb, es, NULL, egg) == XFER_ERR_OCCUPIED);
        // Zubat: Adamant, cromatico, +1 IV Att, +2 livelli
        memcpy(r, orig, 58);
        pke_set_nature(r, &gd, 3);
        pke_make_shiny(r, &gd);
        pke_iv(r, PK_ATK, +1);
        pke_level_up(r, &gd, &ses.rom, 2, &lu);
        CHECK(xfer_pc_replace(&c, 0, 0, egg /* sbagliato */, r) == XFER_ERR_EMPTY);
        CHECK(xfer_pc_replace(&c, 0, 0, orig, r) == XFER_OK);
        gen3_save_free(&s);
        bank_free(&bk);
        CHECK(gen3_save_load(&s, out) == GEN3_OK && unbound_checksums_ok(&s));
        uint8_t a[58], b[58];
        unbound_box_raw(&s, eb, es, a);
        unbound_box_raw(&s, 0, 0, b);
        CHECK(memcmp(a, egg, 58) == 0 && memcmp(b, r, 58) == 0);
        printf("  uovo nel box %u posto %u\n", eb + 1, es + 1);
        print_mon("Zubat modificato", b);
        gen3_save_free(&s);
    }

    session_close(&ses);
    gamedata_free(&gd);
    printf("\n%s (%d errori)\n", fails ? "FALLITO" : "TUTTO OK", fails);
    return fails ? 1 : 0;
}
