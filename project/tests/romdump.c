// romdump - prova su PC della lettura dalla ROM (gbarom).
//
//   romdump <rom.gba> <cartella dati> <cartella output> [specie...]
//
// Per ogni specie stampa tipi, evoluzioni e mosse per livello, e salva
// icona e sprite (normale e cromatico) come PPM su sfondo grigio.
#include <stdio.h>
#include <stdlib.h>

#include "gamedata.h"
#include "gbarom.h"
#include "pk.h"

static void save_ppm(const char *path, const uint32_t *rgba, unsigned w, unsigned h) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (unsigned i = 0; i < w * h; i++) {
        uint32_t c = rgba[i];
        unsigned char px[3] = {0xC0, 0xC0, 0xC0};
        if (c & 0xFF) px[0] = c >> 24, px[1] = c >> 16, px[2] = c >> 8;
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}

static void dump(const gbarom *rom, const gamedata *gd, const char *outdir, unsigned sp) {
    uint8_t t[2];
    printf("== #%u %s", sp, gd_species_name(gd, sp));
    if (gbarom_species_types(rom, sp, t)) printf("  [%s/%s]", pk_type_name(t[0]), pk_type_name(t[1]));
    const gd_species *s = gd_species_get(gd, sp);
    if (s && gbarom_species_types(rom, sp, t) && (s->types[0] != t[0] || s->types[1] != t[1]))
        printf("  !! tipi TSV diversi: %u/%u", s->types[0], s->types[1]);
    printf("\n");

    gbarom_evo evos[GBAROM_EVOS_MAX];
    unsigned ne = gbarom_evolutions(rom, sp, evos);
    for (unsigned i = 0; i < ne; i++) {
        char txt[64];
        gbarom_evo_text(&evos[i], gd_item_name(gd, evos[i].param), gd_move_name(gd, evos[i].param), txt, sizeof(txt));
        printf("   -> %s (%s)\n", gd_species_name(gd, evos[i].target), txt);
    }

    gbarom_learn ls[128];
    unsigned nl = gbarom_learnset(rom, sp, ls, 128);
    printf("   %u mosse per livello:", nl);
    for (unsigned i = 0; i < nl; i++) {
        gbarom_move mi;
        bool ok = gbarom_move_info(rom, ls[i].move, &mi);
        printf("%s Lv%u %s(%s,%u)", i ? "," : "", ls[i].level, gd_move_name(gd, ls[i].move),
               ok ? pk_type_name(mi.type) : "?", ok ? mi.power : 0);
    }
    printf("\n");

    static uint32_t px[64 * 64];
    char path[512];
    if (gbarom_icon(rom, sp, px)) {
        snprintf(path, sizeof(path), "%s/%u_icon.ppm", outdir, sp);
        save_ppm(path, px, 32, 32);
    } else printf("   !! icona non letta\n");
    for (int shiny = 0; shiny < 2; shiny++) {
        if (gbarom_front(rom, sp, shiny, px)) {
            snprintf(path, sizeof(path), "%s/%u_front%s.ppm", outdir, sp, shiny ? "_shiny" : "");
            save_ppm(path, px, 64, 64);
        } else printf("   !! sprite %s non letto\n", shiny ? "cromatico" : "normale");
    }
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "uso: %s <rom.gba> <cartella dati> <cartella output> [specie...]\n", argv[0]);
        return 2;
    }
    gbarom rom;
    if (!gbarom_open(&rom, argv[1])) {
        fprintf(stderr, "ROM non riconosciuta: %s\n", argv[1]);
        return 1;
    }
    gamedata gd;
    if (!gamedata_load(&gd, argv[2])) {
        fprintf(stderr, "dati non caricati: %s\n", argv[2]);
        return 1;
    }
    printf("Profilo: %s\n", gbarom_profile_name(&rom));

    if (argc > 4) {
        for (int i = 4; i < argc; i++) dump(&rom, &gd, argv[3], (unsigned)strtoul(argv[i], NULL, 10));
    } else {
        // Default: la squadra di prova (Makuhita, Sandshrew di Alola, Gible, Delibird, Zubat)
        // e famiglie con evoluzioni particolari (Eevee, Snorunt).
        static const unsigned DEF[] = {335, 1023, 496, 225, 41, 42, 133, 346};
        for (size_t i = 0; i < sizeof(DEF) / sizeof(DEF[0]); i++) dump(&rom, &gd, argv[3], DEF[i]);
    }

    // Controllo a tappeto: ogni specie del TSV deve avere icona e tipi coerenti.
    unsigned bad_icon = 0, bad_front = 0, bad_types = 0, checked = 0;
    static uint32_t px[64 * 64];
    for (unsigned sp = 1; sp < gd.species_count; sp++) {
        const gd_species *s = gd_species_get(&gd, sp);
        if (!s || !s->name || !s->name[0]) continue;
        checked++;
        uint8_t t[2];
        if (!gbarom_species_types(&rom, sp, t) || t[0] != s->types[0] || t[1] != s->types[1]) bad_types++;
        if (!gbarom_icon(&rom, sp, px)) bad_icon++;
        if (!gbarom_front(&rom, sp, false, px)) bad_front++;
    }
    printf("\nControllo su %u specie: tipi diversi %u, icone mancanti %u, sprite mancanti %u\n", checked,
           bad_types, bad_icon, bad_front);

    gamedata_free(&gd);
    gbarom_close(&rom);
    return 0;
}
