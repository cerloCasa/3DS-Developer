// festival.h - feste stagionali: quattro eventi alle stesse date ogni anno.
//
// - Festa dei fiori (20/3 - 3/4): Fiori e Nettare x1,5; ordini di Tinture e Sciarpe colorate.
// - Sagra del raccolto (22/9 - 6/10): Frutteto e Orto x1,5; prezzi del cibo x1,3.
// - Notte delle lanterne (24 - 31/10): Grotta sempre "di notte"; Lanterne con domanda x3
//   e prezzo x1,3; un cliente speciale in piu' il primo giorno alle 9.
// - Mercatino della neve (10 - 26/12): Gelato e Sciarpe x1,5 di prezzo; gli ordini che
//   arrivano danno reputazione doppia.
// Durante una festa ogni Pokemon al lavoro da' 2 punti in piu' alla fattoria didattica.
// I prodotti della festa fatti durante la festa contano per il suo obiettivo del Diario,
// che da' una decorazione ricordo.
#pragma once

#include <stdbool.h>

#include "farmdata.h"
#include "sim.h"

typedef enum { FEST_NONE = -1, FEST_FLOWERS = 0, FEST_HARVEST, FEST_LANTERNS, FEST_SNOW, FEST_COUNT } fest_kind;

#define FEST_ATTRACTION 2       // punti in piu' per Pokemon alla fattoria didattica

fest_kind festival_on(const sim_date *d);
fest_kind festival_at(int64_t t);
const char *festival_name(fest_kind k);
// Inizio della festa k nell'anno (minuto della mezzanotte del primo giorno).
int64_t festival_start(fest_kind k, int year);

float festival_prod_mult(const farmdata *fd, fest_kind k, int place, int res);
float festival_price_mult(const farmdata *fd, fest_kind k, int res);
float festival_demand_mult(const farmdata *fd, fest_kind k, int res);
bool festival_night(const farmdata *fd, fest_kind k, int place);
// Prodotto che conta per l'obiettivo della festa.
bool festival_product(const farmdata *fd, fest_kind k, int res);
// Risorse degli ordini della festa (Festa dei fiori); restituisce quante ne ha scritte.
unsigned festival_order_res(const farmdata *fd, fest_kind k, int16_t *out, unsigned max);
