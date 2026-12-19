// legacy.h - cio' che resta fra una partita e l'altra (fase 7, blocco 3).
//
// Albero delle migliorie: 3 rami da 5 (migliorie.tsv), comprate in ordine con ₽ e
// materiali. Sono permanenti e restano dopo la Rifondazione; gli effetti stanno nei
// moduli che toccano (farm_perk in farm.h).
//
// Rifondazione: con reputazione 10 e tutti i campi al livello 5 si ricomincia con
// l'Orto e 3 lavoratori nuovi. Restano migliorie, collezioni (leggendari, Museo,
// registro dei mestieri, obiettivi, Bestiario, targhe, ricette segrete), statistiche,
// clienti, posta, opere del paese, mestieri e coppie, guida e incarichi, fino a 6
// Pokemon interni scelti. Si perde il resto: ₽, magazzino, luoghi e livelli,
// decorazioni, reputazione, ordini, contratti, viaggi, gli altri Pokemon interni.
// I Pokemon della banca vanno prima rimandati nella banca (fbank, dall'interfaccia):
// con uno di loro in fattoria la Rifondazione non parte. I prestiti tornano dal
// proprietario.
//
// Ogni rifondazione da' un Seme d'oro (+10% di produzione), fino a 5. Le sfide scelte
// alla rifondazione valgono per tutta la nuova partita; arrivando alla rifondazione
// dopo senza abbandonarle danno Semi in piu', fino a 10 in tutto.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"

#define LEGACY_SEED_BONUS 0.10f     // produzione per Seme d'oro
#define LEGACY_RARE_MULT 1.25f      // miglioria "rare"
#define LEGACY_ENERGY_MULT 0.9f     // miglioria "energia"
#define LEGACY_WILD_SKIP 20         // miglioria "selvatici": % di selvatici che non arrivano
#define LEGACY_BREAK_SKIP 30        // miglioria "guasti": % di guasti evitati
#define LEGACY_INGREDIENT_SAVE 10   // miglioria "ingredienti": % di unita' risparmiate
#define LEGACY_STARS_BONUS 0.05f    // miglioria "stelle": probabilita' delle 2 stelle
#define LEGACY_LAB_SPEED 1.1f       // miglioria "lavorazioni"
#define LEGACY_DEMAND_MULT 1.2f     // miglioria "domanda"
#define LEGACY_HALF_MARKET 0.5f     // sfida "Mercato a meta'"
#define LEGACY_CHARM_MULT 3u        // Amuleto cromatico: probabilita' di cromatico x3

// --- Migliorie ----------------------------------------------------------------------------

typedef enum {
    PERK_OK = 0,
    PERK_ERR_ARGS,
    PERK_OWNED,         // gia' comprata
    PERK_LOCKED,        // manca quella prima nello stesso ramo
    PERK_NO_MONEY,
    PERK_NO_STOCK,      // mancano i materiali
} perk_result;

// k = indice in fd->perks.
perk_result perk_can_buy(const farm *f, const farmdata *fd, unsigned k);
perk_result perk_buy(farm *f, const farmdata *fd, unsigned k);
unsigned perk_owned(const farm *f); // migliorie comprate

// Valori che dipendono dalle migliorie.
unsigned legacy_lab_queue(const farm *f);   // posti usabili della coda di un laboratorio
unsigned legacy_orders(const farm *f);      // ordini normali aperti insieme

// --- Semi d'oro e sfide -------------------------------------------------------------------

unsigned legacy_seeds(const farm *f);       // Semi d'oro attivi (0..FARM_SEEDS_MAX)
float legacy_seed_mult(const farm *f);      // 1 + 10% per Seme
unsigned legacy_challenge_seeds(unsigned bit); // Semi in piu' della sfida (CHAL_*)
unsigned legacy_offline_days(const farm *f);   // giorni offline simulati al massimo
unsigned legacy_inc_chance(const farm *f, const farmdata *fd); // % di imprevisto ogni 12 ore
// Abbandona una sfida in corso: la regola smette di valere e non da' Semi.
bool legacy_challenge_quit(farm *f, unsigned bit);

// --- Amuleto cromatico --------------------------------------------------------------------

bool legacy_is_charm(const farmdata *fd, int res);         // la risorsa e' l'Amuleto
// Si puo' preparare solo dopo la prima Rifondazione e una volta sola.
bool legacy_charm_allowed(const farm *f, const farmdata *fd, int res);
unsigned legacy_shiny_mult(const farm *f);                 // x3 con l'Amuleto

// --- Rifondazione -------------------------------------------------------------------------

typedef enum {
    REFOUND_OK = 0,
    REFOUND_REP,        // serve la reputazione 10
    REFOUND_FIELDS,     // servono tutti i campi al livello 5
    REFOUND_BANK,       // Pokemon della banca ancora in fattoria
    REFOUND_KEEP,       // scelta dei Pokemon da tenere non valida
    REFOUND_NO_MEM,
} refound_result;

typedef struct {
    unsigned seeds_won;     // Semi delle sfide completate
    uint8_t completed;      // sfide completate (CHAL_*)
    unsigned kept;          // Pokemon interni tenuti
    unsigned loans;         // prestiti tornati dal proprietario
} refound_info;

refound_result refound_check(const farm *f, const farmdata *fd);
// Tiene i Pokemon interni con gli id in keep (al massimo FARM_KEEP_MAX, 3 con la sfida
// "Solo banca": con quella sostituiscono i lavoratori iniziali). challenges = CHAL_*.
// Avviene all'ora f->last_seen. In caso di errore la partita non cambia.
refound_result refound(farm *f, const farmdata *fd, const gamedata *gd, const uint32_t *keep, unsigned n,
                       uint8_t challenges, refound_info *info);
