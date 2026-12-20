// lists.h - filtri, ricerca e ordinamenti delle liste (fase 8, blocco 1).
//
// Liste di Pokemon (fattoria, Dormitorio, scelta per un posto): filtri per tipo,
// tratto, mestiere, energia, umore e "solo liberi", ordinamenti per resa nel posto,
// livello, mestiere, energia e umore, con i preferiti in cima a scelta.
// Magazzino: filtri per categoria, ordinamenti per valore, quantita', nome, prezzo di
// oggi rispetto al base e "a cosa serve"; risorse ferme e quantita' che servono a
// ordini, contratti e opere.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

// --- Pokemon ------------------------------------------------------------------------------

typedef struct {
    uint32_t types;         // bit dei tipi CFRU (0 = tutti); basta uno dei tipi
    uint32_t traits;        // TRAIT_* richiesti tutti (0 = nessuno)
    int16_t job_place;      // mestiere in quel luogo (-1 = nessun filtro)...
    uint8_t job_min;        // ...almeno a questo livello
    uint8_t energy_min, energy_max; // 0..100 (max 0 = 100)
    uint8_t boredom_max;    // malus d'umore massimo in % (0..15; 255 = nessun filtro)
    bool only_free;         // solo quelli a riposo, non in viaggio
    bool no_eggs;
} monlist_filter;

typedef enum {
    MON_SORT_NONE = 0,  // ordine della fattoria
    MON_SORT_RATE,      // resa prevista nel luogo `place` (la migliore in cima)
    MON_SORT_LEVEL,
    MON_SORT_JOB,       // livello del mestiere nel luogo `place`
    MON_SORT_ENERGY,
    MON_SORT_MOOD,      // i meno annoiati in cima
} monlist_sort;

void monlist_filter_none(monlist_filter *flt);
bool monlist_match(const farm *f, const farmdata *fd, const gamedata *gd, const monlist_filter *flt, unsigned mon,
                   int64_t now);
// Indici dei Pokemon (al massimo `max`). `place` serve agli ordinamenti per resa e mestiere.
// Resa all'ora del Pokemon nel luogo (dove lavora, o come se ci lavorasse nel primo posto).
float monlist_rate_in(farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int place, int64_t now);
unsigned monlist_build(farm *f, const farmdata *fd, const gamedata *gd, const monlist_filter *flt, monlist_sort sort,
                       int place, bool favorites_first, int64_t now, uint16_t *out, unsigned max);

// --- Magazzino ----------------------------------------------------------------------------

enum { NEED_ORDER = 1 << 0, NEED_CONTRACT = 1 << 1, NEED_WORK = 1 << 2 };

// Unita' che servono a ordini aperti, alla consegna del contratto di questa settimana e
// all'opera del paese in corso. *why = NEED_* (puo' essere NULL).
uint32_t stock_needed(const farm *f, const farmdata *fd, int res, int64_t now, uint8_t *why);
// Usata da una ricetta scelta o in coda in un laboratorio posseduto.
bool stock_in_use(const farm *f, const farmdata *fd, int res);
// Ferma: in magazzino, ma non serve a nessuna ricetta attiva, ordine, contratto o opera.
bool stock_idle(const farm *f, const farmdata *fd, int res, int64_t now);

typedef enum {
    STOCK_SORT_VALUE = 0,   // valore totale al prezzo di oggi
    STOCK_SORT_QTY,
    STOCK_SORT_NAME,
    STOCK_SORT_TREND,       // prezzo di oggi rispetto al base, i migliori in cima
    STOCK_SORT_USE,         // prima quelle che servono, poi quelle usate, poi le ferme
} stock_sort;

typedef struct {
    int16_t res;
    uint32_t qty;           // tutte le stelle
    uint64_t value;         // al prezzo di oggi (1 stella)
    float trend;            // prezzo di oggi / prezzo base (0 se non si vende)
    uint32_t need;          // unita' che servono (stock_needed)
    uint32_t missing;       // quante ne mancano
    uint8_t why;            // NEED_*
    bool in_use, idle;
} stock_entry;

// cats = bit (1 << fd_res_cat) delle categorie da mostrare (0 = tutte).
unsigned stock_list(const farm *f, const farmdata *fd, int64_t now, uint32_t cats, stock_sort sort, fd_lang lang,
                    stock_entry *out, unsigned max);
