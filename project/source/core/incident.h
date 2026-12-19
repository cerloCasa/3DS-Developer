// incident.h - imprevisti della Pokefattoria: selvatici e guardie, guasti, sorprese,
// e il Bestiario dei selvatici.
//
// Al massimo un imprevisto ogni 12 ore: il seme di ogni mezza giornata decide se
// accade (probabilita' in fattoria.ini, [imprevisti]), a che minuto e di che tipo.
// Al minuto fissato si risolve con lo stato di quel momento, quindi la simulazione
// resta deterministica comunque la si divida.
//
// - Selvatico: entra in un campo comprato con il deposito non vuoto (non la Serra, non
//   con il Repellente). Lo Spaventapasseri accanto al campo lo mette in fuga nel 50% dei
//   casi; la guardia del campo vince con il 50% + 5% per livello di differenza (dal 10%
//   al 95%; Coraggioso +10 livelli). Vinto, il selvatico aspetta 24 ore fra i regali;
//   altrimenti mangia dal 10 al 25% del deposito, partendo dalle stelle piu' basse.
// - Guasto: un laboratorio comprato con una ricetta si ferma, con probabilita'
//   (5 - livello) / 4 (0 al livello 5, 0 con il Kit attivo). Si ripara con 1 Attrezzi
//   (livelli 1-2) o 2 (livelli 3-4), oppure con un Kit di riparazione.
// - Sorpresa: una risorsa rara nel deposito di un campo che ne ha (45), un visitatore che
//   lascia 200-2.000 ₽ (45) o un uovo misterioso per posta, di una forma base della fascia
//   sbloccata dell'Agenzia (10, serve la ROM). Con l'aura di Jirachi una sorpresa in piu'
//   al giorno, garantita.
// - Bestiario: ogni specie incontrata (imprevisti ed esplorazioni) con le volte vista,
//   cacciata e tenuta. Una specie nuova da' 100 ₽; 10, 25 e 50 specie danno Caramelle Rare
//   per posta.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "aura.h"
#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "sim.h"

#define INCIDENT_WINDOW 720             // minuti: al massimo un imprevisto ogni 12 ore
#define INCIDENT_GUARD_BASE 50          // % di vittoria della guardia a pari livello
#define INCIDENT_GUARD_STEP 5           // % per livello di differenza
#define INCIDENT_GUARD_MIN 10
#define INCIDENT_GUARD_MAX 95
#define INCIDENT_BRAVE_LEVELS 10
#define INCIDENT_SCARECROW 50           // % di fuga con lo Spaventapasseri
#define INCIDENT_EAT_MIN 10             // % del deposito mangiata
#define INCIDENT_EAT_MAX 25
#define INCIDENT_VISITOR_MIN 200
#define INCIDENT_VISITOR_MAX 2000
#define BESTIARY_NEW_MONEY 100

typedef enum { INCIDENT_WILD = 0, INCIDENT_BREAKDOWN, INCIDENT_SURPRISE, INCIDENT_TYPES } incident_type;

// Fine minuto della simulazione: imprevisto della mezza giornata e sorpresa di Jirachi.
void incident_minute(farm *f, const farmdata *fd, const gamedata *gd, const farm_aura_state *au, int64_t t,
                     sim_report *rep);

// Tipo dell'imprevisto della mezza giornata che contiene `t` e il suo minuto (false = nessuno).
bool incident_planned(const farm *f, const farmdata *fd, int64_t t, incident_type *type, int64_t *at);

// --- Guasti ---------------------------------------------------------------------------

typedef enum { REPAIR_OK = 0, REPAIR_ARGS, REPAIR_NOT_BROKEN, REPAIR_NO_STOCK } repair_result;
unsigned incident_repair_cost(const farm *f, int place); // Attrezzi che servono
repair_result incident_repair(farm *f, const farmdata *fd, int place);

// --- Bestiario ------------------------------------------------------------------------

typedef enum { BEAST_SEEN, BEAST_CHASED, BEAST_KEPT } beast_event;
// Registra un incontro; la prima volta da' il premio della specie nuova (e dei traguardi).
void bestiary_note(farm *f, const farmdata *fd, unsigned species, beast_event ev, int64_t t, sim_report *rep);
int bestiary_find(const farm *f, unsigned species); // indice o -1
