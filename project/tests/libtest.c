// libtest - prova su PC di library.c: ricerca dei salvataggi, sessione e famiglie.
//
//   libtest <cartella con .sav e .gba> <cartella dati>
#include <stdio.h>
#include <stdlib.h>

#include "library.h"

static library lib;
static session ses;

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "uso: %s <cartella salvataggi> <cartella dati>\n", argv[0]);
        return 2;
    }
    gamedata gd;
    if (!gamedata_load(&gd, argv[2])) return 1;
    const char *dirs[] = {argv[1]};
    library_scan_dirs(&lib, dirs, 1);
    printf("%u salvataggi\n", lib.count);
    for (unsigned i = 0; i < lib.count; i++) {
        const save_entry *e = &lib.items[i];
        printf("  %-20s %-40s supportato=%d rom=%d allenatore=%s squadra=%u pc=%u\n", game_name(e->game), e->file,
               e->supported, e->rom_ok, e->trainer, e->party_count, e->pc_count);
    }
    for (unsigned i = 0; i < lib.count; i++) {
        if (!lib.items[i].supported) continue;
        if (!session_open(&ses, &lib.items[i], &gd, NULL)) {
            printf("apertura fallita: %s\n", lib.items[i].file);
            return 1;
        }
        printf("\n== %s (ROM: %s)\n", lib.items[i].file, ses.has_rom ? gbarom_profile_name(&ses.rom) : "no");
        for (unsigned p = 0; p < ses.party_count; p++) {
            const mon_view *v = &ses.party[p];
            printf("%-10s %-10s Lv%-3u %c %s/%s%s\n   famiglia:", v->m.nickname, v->species_name, v->level, v->gender,
                   pk_type_name(v->types[0]), pk_type_name(v->types[1]), v->shiny ? " cromatico" : "");
            family_member fam[FAMILY_MAX];
            unsigned nf = session_family(&ses, v->m.species, fam);
            for (unsigned k = 0; k < nf; k++)
                printf(" [%u] %s%s%s%s", fam[k].stage, gd_species_name(&gd, fam[k].species), fam[k].how[0] ? " (" : "",
                       fam[k].how, fam[k].how[0] ? ")" : "");
            printf("\n");
        }
        unsigned boxed = 0;
        for (unsigned b = 0; b < LIB_BOXES; b++) boxed += session_box_count(&ses, b);
        printf("Pokemon nei box (Preset compreso): %u\n", boxed);
        // Famiglie con rami: Eevee (133), Snorunt (346), Gloom (44) e uno stadio intermedio (Golbat 42).
        unsigned probe[] = {133, 346, 44, 42};
        for (unsigned k = 0; k < 4; k++) {
            family_member fam[FAMILY_MAX];
            unsigned nf = session_family(&ses, probe[k], fam);
            printf("%s:", gd_species_name(&gd, probe[k]));
            for (unsigned j = 0; j < nf; j++) printf(" [%u] %s", fam[j].stage, gd_species_name(&gd, fam[j].species));
            printf("\n");
        }
        session_close(&ses);
    }
    gamedata_free(&gd);
    return 0;
}
