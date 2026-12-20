// endday.h - Fine giornata (fase 8, blocco 1).
//
// La routine di ogni giorno in un colpo, con i passi che si possono spegnere:
//   1. raccoglie tutti i depositi;
//   2. riempie le code dei laboratori con la ricetta scelta, finche' bastano gli
//      ingredienti;
//   3. vende le eccedenze sopra la soglia scelta per ogni risorsa (solo quelle con una
//      soglia), senza toccare cio' che serve a ordini, contratto, opera in corso e
//      laboratori;
//   4. rifocilla i Pokemon sotto il 50% di energia fino all'80% (al massimo 4 cibi a testa):
//      prima il cibo preferito, poi uno neutro, poi uno qualsiasi che non sia sgradito.
// L'anteprima fa la stessa cosa su una copia della partita.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

#define EOD_FEED_BELOW 50.0f   // si nutre chi e' sotto questa energia...
#define EOD_FEED_UPTO 80.0f    // ...finche' non arriva qui
#define EOD_FEED_MAX 4         // cibi al massimo per Pokemon
#define EOD_LINES 24

typedef struct {
    int16_t res;
    uint32_t qty;
    uint64_t money;
} eod_line;

typedef struct {
    uint32_t collected;     // unita' raccolte
    uint32_t sold_units;
    uint64_t money;         // ₽ delle vendite
    unsigned sold_n;
    eod_line sold[EOD_LINES];
    unsigned queued;        // ricette messe in coda
    unsigned fed;           // Pokemon nutriti
    unsigned food_n;
    eod_line food[EOD_LINES]; // cibo usato (money = 0)
} eod_report;

// Soglia: tiene `keep` unita' e vende il resto. false se la lista e' piena o la risorsa
// non si vende.
bool eod_set_keep(farm *f, const farmdata *fd, int res, uint32_t keep);
void eod_clear_keep(farm *f, int res);
int eod_keep_index(const farm *f, int res); // -1 = nessuna soglia

// Esegue i passi `steps` (EOD_*) all'ora `now`.
void eod_run(farm *f, const farmdata *fd, const gamedata *gd, int64_t now, unsigned steps, eod_report *r);
// Anteprima su una copia: la partita non cambia. false se la copia non riesce.
bool eod_preview(const farm *f, const farmdata *fd, const gamedata *gd, int64_t now, unsigned steps, eod_report *r);

// Solo il passo 4 (anche dal Magazzino: "Dai a tutti gli stanchi"). Restituisce i Pokemon
// nutriti; in r (puo' essere NULL) aggiunge fed e il cibo usato.
unsigned eod_feed(farm *f, const farmdata *fd, eod_report *r);
