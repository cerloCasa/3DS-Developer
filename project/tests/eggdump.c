// eggdump - elenco delle uova comprabili (per controllare le forme speciali).
#include <stdio.h>
#include "library.h"
static library lib;
static session ses;
int main(int argc, char **argv) {
    gamedata gd;
    if (argc < 3 || !gamedata_load(&gd, argv[2])) return 2;
    const char *dirs[] = {argv[1]};
    library_scan_dirs(&lib, dirs, 1);
    if (!lib.count || !session_open(&ses, &lib.items[0], &gd, NULL)) return 2;
    unsigned n;
    const egg_entry *e = session_egg_list(&ses, &n);
    printf("%u uova\n", n);
    for (unsigned i = 0; i < n; i++)
        printf("%4u #%-4u %-14s fam %3u%s%s\n", e[i].species, e[i].dex, gd_species_name(&gd, e[i].species),
               e[i].family_bst, e[i].unlocked_by ? "  SBLOCCATO da " : "", e[i].unlocked_by ? gd_species_name(&gd, e[i].unlocked_by) : "");
    return 0;
}
