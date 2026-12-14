// pkdump - stampa allenatore, squadra e box di un salvataggio di Pokemon Unbound.
//
// Tool per PC: compila il nucleo della Pokebanca con gcc e lo prova su un
// salvataggio vero, senza passare dal 3DS.
//
//   pkdump <file.sav> <cartella dati> [--all]
//
// --all stampa anche il dettaglio di ogni Pokemon nei box.

#include <stdio.h>
#include <string.h>

#include "gamedata.h"
#include "gen3save.h"
#include "unbound.h"

static const char *const STAT_NAMES[6] = {"PS", "Att", "Dif", "Vel", "AtSp", "DfSp"};

static uint8_t level_of(const gamedata *gd, const pk_mon *m) {
    if (m->level) return m->level;
    const gd_species *s = gd_species_get(gd, m->species);
    return s ? gd_level_from_exp(s->growth, m->exp) : 0;
}

static void print_mon(const gamedata *gd, const pk_mon *m, const char *indent) {
    const gd_species *s = gd_species_get(gd, m->species);
    unsigned ability = gd_species_ability(s, pk_ability_slot(m));
    char gender = s ? pk_gender(m, s->gender) : '?';

    printf("%s%-10s %-12s Lv%3u  %c%s%s\n", indent, m->nickname, gd_species_name(gd, m->species),
           level_of(gd, m), gender, pk_is_shiny(m, UNBOUND_SHINY_THRESHOLD) ? "  *cromatico*" : "",
           m->is_egg ? "  [uovo]" : "");
    printf("%s  specie #%u  natura %s  abilita' %s%s  strumento %s\n", indent, m->species,
           pk_nature_name(pk_nature(m)), gd_ability_name(gd, ability),
           m->hidden_ability ? " (nascosta)" : "", gd_item_name(gd, m->item));
    printf("%s  mosse: %s / %s / %s / %s\n", indent, gd_move_name(gd, m->moves[0]),
           gd_move_name(gd, m->moves[1]), gd_move_name(gd, m->moves[2]), gd_move_name(gd, m->moves[3]));
    printf("%s  IV:", indent);
    for (int i = 0; i < 6; i++) printf(" %s %2u", STAT_NAMES[i], m->ivs[i]);
    printf("\n%s  EV:", indent);
    for (int i = 0; i < 6; i++) printf(" %s %2u", STAT_NAMES[i], m->evs[i]);
    printf("\n%s  OT %s (%05u)  exp %u  amicizia %u  ball %u\n", indent, m->ot_name,
           (unsigned)(m->otid & 0xFFFF), m->exp, m->friendship, m->ball);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "uso: %s <file.sav> <cartella dati> [--all]\n", argv[0]);
        return 2;
    }
    bool all = argc > 3 && strcmp(argv[3], "--all") == 0;

    gen3_save save;
    gen3_status st = gen3_save_load(&save, argv[1]);
    if (st != GEN3_OK) {
        fprintf(stderr, "Errore: %s\n", gen3_status_str(st));
        return 1;
    }
    gamedata gd;
    if (!gamedata_load(&gd, argv[2])) {
        fprintf(stderr, "Errore: tabelle dati non trovate in %s\n", argv[2]);
        return 1;
    }
    if (!unbound_detect(&save)) {
        fprintf(stderr, "Il salvataggio non sembra di Pokemon Unbound (firma 0x%08X)\n", save.signature);
        return 1;
    }

    char trainer[32];
    uint32_t otid;
    unbound_trainer(&save, trainer, sizeof(trainer), &otid);
    printf("Gioco: Pokemon Unbound  (firma 0x%08X, slot %d, salvataggio n. %u)\n", save.signature,
           save.active_slot, save.counter);
    printf("Allenatore: %s  ID %05u\n\n", trainer, (unsigned)(otid & 0xFFFF));

    unsigned n = unbound_party_count(&save);
    printf("== Squadra (%u) ==\n", n);
    for (unsigned i = 0; i < n; i++) {
        pk_mon m;
        unbound_party_get(&save, i, &m);
        print_mon(&gd, &m, "  ");
    }

    unsigned total = 0;
    for (unsigned b = 0; b <= UNBOUND_PRESET_BOX; b++) {
        unsigned count = 0;
        for (unsigned s = 0; s < UNBOUND_BOX_SLOTS; s++) {
            pk_mon m;
            if (unbound_box_get(&save, b, s, &m) && m.present) count++;
        }
        if (!count) continue;
        total += count;
        if (b == UNBOUND_PRESET_BOX) printf("\n== Box Preset (%u) ==\n", count);
        else printf("\n== Box %u (%u) ==\n", b + 1, count);
        for (unsigned s = 0; s < UNBOUND_BOX_SLOTS; s++) {
            pk_mon m;
            if (!unbound_box_get(&save, b, s, &m) || !m.present) continue;
            if (all) {
                printf("  [%2u]\n", s + 1);
                print_mon(&gd, &m, "    ");
            } else {
                printf("  [%2u] %-10s %-12s Lv%3u\n", s + 1, m.nickname, gd_species_name(&gd, m.species),
                       level_of(&gd, &m));
            }
        }
    }
    printf("\nTotale Pokemon nel PC: %u\n", total);

    gamedata_free(&gd);
    gen3_save_free(&save);
    return 0;
}
