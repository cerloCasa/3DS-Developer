// orders.h - clienti, ordini, contratti e clienti speciali della Pokefattoria.
//
// Ordini normali: fino a FARM_ORDERS aperti, uno nuovo ogni 4-8 ore da un cliente
// sbloccato, con 1-3 dei suoi prodotti preferiti che la fattoria sa fare. Pagano da
// x2 a x3 il prezzo base (+4% per cuore del cliente), danno reputazione e scadono
// dopo 24-72 ore. Un ordine scaduto toglie 2 punti di affinita'.
// Affinita': +1 punto per ordine consegnato; cuori a 3, 8, 15, 25 e 40 punti.
//   1 cuore: lettera; 2: prestiti del cliente -10%; 3: ricetta segreta (fase 6);
//   4: premio unico per posta; 5: un ordine speciale che vale molto (una volta).
// Fiera: ogni domenica alle 8 un ordine grande che scade a mezzanotte.
// Cliente speciale: al massimo un ordine al mese, dalla sua reputazione (7): prodotti
// avanzati in grandi quantita', 7 giorni di tempo, un leggendario preciso in premio.
// Contratti (dalla reputazione 4): ogni lunedi' una proposta; 4 consegne settimanali
// pagate x1,5 il prezzo base; saltare una settimana rompe il contratto.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "sim.h"

#define ORDERS_GAP_MIN (4 * 60)
#define ORDERS_GAP_MAX (8 * 60)
#define ORDERS_EXPIRE_LOSS 2
#define ORDERS_LEGEND_DAYS 7
#define ORDERS_GRAND_FAIR_REP 10  // grande fiera del paese (livello 5): valore x8 invece di x4
#define ORDERS_CONTRACT_REPUTATION 4
#define ORDERS_HEART_BONUS 0.04f   // paga in piu' per cuore
#define ORDERS_LOAN_DISCOUNT 0.10f // dal secondo cuore

unsigned orders_hearts(const farm *f, int client);
uint16_t orders_heart_points(unsigned heart); // punti per il cuore 1..5
// La fattoria sa produrre la risorsa adesso (campo o laboratorio posseduto e di livello giusto).
bool orders_can_make(const farm *f, const farmdata *fd, int res);
// Unita' in magazzino con almeno quelle stelle.
uint32_t orders_stock(const farm *f, int res, unsigned min_stars);
// Il cliente e' disponibile (reputazione) per ordini normali.
bool orders_client_open(const farm *f, const farmdata *fd, int client);

// Ogni minuto della simulazione: ordini nuovi e scaduti, fiera, cliente speciale, contratti.
void orders_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep);

typedef enum {
    ORD_OK = 0,
    ORD_NONE,         // nessun ordine in quel posto
    ORD_MISSING,      // mancano prodotti (o stelle)
    ORD_EXPIRED,
} orders_status;

typedef struct {
    uint32_t money;
    uint8_t rep;
    unsigned levels_up;   // livelli di reputazione guadagnati
    unsigned heart;       // cuore appena raggiunto (0 = nessuno)
} orders_result;

orders_status orders_deliver(farm *f, const farmdata *fd, unsigned slot, int64_t now, orders_result *out);

// --- Contratti -------------------------------------------------------------------------
int32_t orders_week(int64_t minute); // numero della settimana (da lunedi')
// Leggendario da dare: una specie per nome, meglio se manca alla collezione (0 = nessuno).
unsigned orders_pick_legend(const farm *f, const farmdata *fd, const gamedata *gd, uint32_t seed);
// Giorno del mese da cui puo' arrivare il cliente speciale (alle 9).
unsigned orders_legend_day(int year, int month);
typedef enum {
    CONTRACT_OK = 0,
    CONTRACT_NONE,        // nessuna proposta o nessun contratto attivo
    CONTRACT_ACTIVE,      // c'e' gia' un contratto
    CONTRACT_DONE_WEEK,   // consegna della settimana gia' fatta
    CONTRACT_MISSING,
} contract_status;
contract_status orders_contract_accept(farm *f, int64_t now);
// Consegna della settimana: paga subito; alla quarta il premio arriva per posta.
contract_status orders_contract_deliver(farm *f, const farmdata *fd, int64_t now, uint32_t *paid);
