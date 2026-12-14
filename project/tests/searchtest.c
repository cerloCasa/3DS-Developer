// searchtest - prova su PC della ricerca fra PC e banca (fase 8).
//
//   searchtest <cartella con .sav e .gba> <cartella dati>
//
// La banca e' creata in memoria: nessun file viene scritto.
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "library.h"

static int fails = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (c) printf("  ok   %s\n", #c);                                                                              \
        else {                                                                                                         \
            printf("  FAIL %s  (riga %d)\n", #c, __LINE__);                                                         \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

static library lib;
static session ses;

int main(int argc, char **argv) {
    if (argc < 3) {
        printf("uso: searchtest <cartella salvataggi> <cartella dati>\n");
        return 2;
    }
    gamedata gd;
    if (!gamedata_load(&gd, argv[2])) return 1;
    const char *dirs[] = {argv[1]};
    library_scan_dirs(&lib, dirs, 1);
    CHECK(lib.count >= 1 && lib.items[0].supported);
    bank bk;
    bank_init_empty(&bk, 3);
    CHECK(session_open(&ses, &lib.items[0], &gd, &bk));

    // Primo Pokemon del PC: lo copiamo due volte nella banca, una resa cromatica.
    unsigned pb = 0, ps = 0;
    bool found = false;
    for (unsigned b = 0; b < UNBOUND_BOX_COUNT && !found; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS && !found; k++)
            if (ses.boxes[b][k].m.present && !ses.boxes[b][k].m.is_egg) pb = b, ps = k, found = true;
    CHECK(found);
    uint8_t raw[UNBOUND_BOX_SIZE];
    CHECK(unbound_box_raw(&ses.save, pb, ps, raw));
    const pk_mon *pm = &ses.boxes[pb][ps].m;
    const char *sp = gd_species_name(&gd, pm->species);
    printf("  Pokemon di prova: %s (%s) nel box %u, posto %u\n", pm->nickname, sp, pb + 1, ps + 1);

    bk.boxes[1].slots[4].present = true;
    bk.boxes[1].slots[4].format = PK_FMT_UNBOUND_BOX;
    memcpy(bk.boxes[1].slots[4].raw, raw, sizeof(raw));
    uint8_t sh[UNBOUND_BOX_SIZE];
    memcpy(sh, raw, sizeof(sh));
    bool was_shiny = pke_is_shiny(sh);
    if (!was_shiny) CHECK(pke_make_shiny(sh, &gd) == PKE_OK);
    pke_iv(sh, 0, 31); // IV PS a 31 (pke_iv si ferma al massimo)
    for (int i = 0; i < 31; i++) pke_iv(sh, 1, 1);
    bk.boxes[2].slots[0].present = true;
    bk.boxes[2].slots[0].format = PK_FMT_UNBOUND_BOX;
    memcpy(bk.boxes[2].slots[0].raw, sh, sizeof(sh));
    session_bank_changed(&ses);

    search_hit hits[2000];
    search_filter f = {0};
    unsigned pc = session_pc_count(&ses);
    CHECK(search_filter_empty(&f));
    CHECK(session_search(&ses, &f, hits, 2000) == pc + 2);
    CHECK(hits[pc].bank && hits[pc].box == 1 && hits[pc].slot == 4);

    // Nome della specie in maiuscolo e solo una parte
    char part[32];
    snprintf(part, sizeof(part), "%.3s", sp);
    for (char *c = part; *c; c++)
        if (*c >= 'a' && *c <= 'z') *c -= 32;
    snprintf(f.text, sizeof(f.text), "%s", part);
    unsigned same = 0;
    for (unsigned b = 0; b < UNBOUND_BOX_COUNT; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++) {
            char a[48];
            snprintf(a, sizeof(a), "%s", ses.boxes[b][k].m.present ? gd_species_name(&gd, ses.boxes[b][k].m.species) : "");
            same += ses.boxes[b][k].m.present && strncasecmp(a, part, 3) == 0;
        }
    unsigned n = session_search(&ses, &f, hits, 2000);
    printf("  \"%s\": %u risultati\n", f.text, n);
    CHECK(n >= same + 2);
    f.where = SEARCH_BANK;
    CHECK(session_search(&ses, &f, hits, 2000) == 2);
    f.where = SEARCH_PC;
    CHECK(session_search(&ses, &f, hits, 2000) == n - 2);

    // Cromatici e IV perfetti
    f = (search_filter){.shiny = true, .where = SEARCH_BANK};
    n = session_search(&ses, &f, hits, 2000);
    CHECK(n == (was_shiny ? 2u : 1u) && hits[n - 1].box == 2);
    f = (search_filter){.min_perfect = 2, .where = SEARCH_BANK};
    CHECK(session_search(&ses, &f, hits, 2000) >= 1);
    f.min_perfect = 6;
    f.text[0] = 0;
    unsigned six = session_search(&ses, &f, hits, 2000);
    CHECK(six <= 2);

    // Testo che non c'e', limite dei risultati, scheda di un risultato
    f = (search_filter){0};
    snprintf(f.text, sizeof(f.text), "zzzqqq");
    CHECK(session_search(&ses, &f, hits, 2000) == 0);
    f.text[0] = 0;
    CHECK(session_search(&ses, &f, hits, 1) == pc + 2);
    search_hit h = {true, 2, 0};
    mon_view v;
    CHECK(session_hit_view(&ses, &h, &v) && v.shiny && v.m.ivs[1] == 31);
    h.slot = 1;
    CHECK(!session_hit_view(&ses, &h, &v));

    session_close(&ses);
    bank_free(&bk);
    gamedata_free(&gd);
    printf("\n%d errori\n", fails);
    return fails != 0;
}
