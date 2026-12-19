// roster.h - Agenzia della Pokefattoria: fasce, offerte del giorno, assunzioni e congedo.
//
// Le fasce dipendono dal BST (somma delle statistiche base), che sta nella ROM:
// chi chiama passa una tabella bst[specie] (0 = sconosciuto). Sul 3DS si riempie
// dalla ROM come fa la Pokebanca; nei test si puo' leggere dalla ROM di prova.
//
// Ogni numero del Pokedex nazionale conta una volta sola, con la forma che ha
// l'ID piu' basso: niente forme Mega, regionali o costumi fra le offerte.
// I leggendari (leggendari.tsv) non sono mai in vendita.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

typedef enum { TIER_COMMON, TIER_UNCOMMON, TIER_RARE, TIER_VERY_RARE, TIER_COUNT } roster_tier;

#define ROSTER_OFFERS 4         // offerte al giorno (una in piu' con l'aura di Mew)
#define ROSTER_SHINY_PERMILLE 10 // 1%
#define ROSTER_SHINY_PRICE 5    // prezzo x5
#define ROSTER_LEVEL_MIN 5
#define ROSTER_LEVEL_MAX 30
#define ROSTER_DISMISS_PERCENT 20
#define ROSTER_DISMISS_QTY 3    // unita' della risorsa data col congedo

typedef struct {
    uint16_t *ids[TIER_COUNT];  // specie per fascia
    unsigned n[TIER_COUNT];
    const uint16_t *bst;        // tabella del chiamante, non copiata
    unsigned bst_count;
} roster_pool;

bool roster_pool_build(roster_pool *pool, const gamedata *gd, const farmdata *fd, const uint16_t *bst,
                       unsigned bst_count);
void roster_pool_free(roster_pool *pool);

unsigned roster_bst(const roster_pool *pool, unsigned species); // 0 se sconosciuto
int roster_tier_of(unsigned bst);                               // -1 se bst e' 0
unsigned roster_tier_reputation(roster_tier t);                 // reputazione che sblocca la fascia
const char *roster_tier_name(roster_tier t);
// Prezzo di assunzione: dentro la fascia sale con il BST (70%) e con il livello (30%).
uint32_t roster_price(unsigned bst, unsigned level, bool shiny);

// Offerte di un giorno: dipendono solo da data, reputazione e numero di offerte.
void roster_offers_for_day(const roster_pool *pool, int year, int month, int day, unsigned reputation,
                           unsigned count, farm_offer out[]);
// Se il giorno di f->last_seen non e' quello delle offerte salvate, ne prepara di nuove.
void roster_refresh(farm *f, const farmdata *fd, const roster_pool *pool);

typedef enum {
    HIRE_OK = 0,
    HIRE_BAD_OFFER,     // indice non valido
    HIRE_TAKEN,         // gia' assunto oggi
    HIRE_NO_MONEY,
    HIRE_NO_BED,        // Dormitorio pieno
    HIRE_CLOSED,        // sfide "Senza Agenzia" e "Solo banca"
} roster_hire_result;

// Assume l'offerta: paga, occupa un letto e aggiunge il Pokemon interno.
// *mon riceve l'indice del nuovo Pokemon (se non NULL).
roster_hire_result roster_hire(farm *f, const farmdata *fd, const gamedata *gd, unsigned offer, int *mon);

typedef enum {
    DISMISS_OK = 0,
    DISMISS_BAD,        // indice non valido
    DISMISS_NOT_INTERNAL, // i Pokemon della banca tornano in banca, i prestiti al proprietario
    DISMISS_FAVORITE,   // prima va tolta la stella
    DISMISS_AWAY,       // in viaggio
} roster_dismiss_result;

typedef struct {
    uint32_t money;     // 20% del prezzo di fascia
    int res;            // risorsa del luogo dove ha lavorato di piu' (-1 se mai al lavoro)
    unsigned qty;
} roster_dismiss_gain;

// Congedo definitivo di un Pokemon interno (la conferma la chiede l'interfaccia).
roster_dismiss_result roster_dismiss(farm *f, const farmdata *fd, const roster_pool *pool, unsigned mon,
                                     roster_dismiss_gain *gain);

// --- Prestiti -----------------------------------------------------------------------------
// Ogni tanto (40% dei giorni) un NPC offre un lavoratore forte per 24, 48 o 72 ore, in
// cambio di ₽ o di prodotti. Lavora come un interno ma non occupa un letto, non prende
// EXP, non si spedisce e non si congeda; allo scadere torna dal proprietario da solo.
#define ROSTER_LOAN_PERCENT 40
#define ROSTER_LOAN_OTID 0x4C4F414Eu // allenatore dei prestiti (si combina con il PID)

void roster_loan_refresh(farm *f, const farmdata *fd, const roster_pool *pool);

typedef enum {
    LOAN_OK = 0,
    LOAN_NONE,          // nessuna offerta oggi
    LOAN_TAKEN,
    LOAN_MAX,           // gia' 2 prestiti attivi
    LOAN_NO_MONEY,
    LOAN_NO_STOCK,
} roster_loan_result;

unsigned roster_loans_active(const farm *f);
roster_loan_result roster_loan_accept(farm *f, const farmdata *fd, const gamedata *gd, int *mon);
