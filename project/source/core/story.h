// story.h - Storia della fattoria, profilo del 3DS, titoli del fattore, Almanacco
// (fase 7, blocco 4).
//
// Storia: capitoli in ordine (storia.tsv, testi in storia_*.txt). Ogni capitolo si
// sblocca quando valgono le sue condizioni (come quelle degli obiettivi) e quello prima
// e' gia' sbloccato; arriva per posta con il premio. Premi possibili: ₽, una risorsa,
// una ricetta segreta svelata, un luogo a meta' prezzo alla prima compera, un
// leggendario garantito (il finale). La storia non ricomincia dopo la Rifondazione.
//
// Profilo del 3DS: l'interfaccia legge nome e compleanno (CFGU) alla prima apertura e
// li passa a story_set_profile. Il giorno del compleanno (o della fondazione, se il 3DS
// non ne ha uno) arrivano un regalo per posta, il cliente speciale garantito e una
// pagina speciale della Gazzetta.
//
// Titoli: traguardi (titoli.tsv) che restano per sempre; se ne mostra uno a scelta.
//
// Almanacco: voci di risorse, ricette, luoghi, tratti, aure, selvatici e clienti, che
// si scoprono giocando. Si aggiorna a ogni ora piena e quando un laboratorio usa una
// ricetta.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "sim.h"

#define STORY_DISCOUNT 50           // % di sconto del luogo premio
#define STORY_BIRTHDAY_HOUR 9       // ora del cliente speciale del compleanno
#define STORY_BIRTHDAY_MONEY 1000
#define STORY_BIRTHDAY_RES "perle"  // regalo senza la ROM
#define STORY_BIRTHDAY_QTY 10

// --- Storia -------------------------------------------------------------------------------

bool story_chapter_ready(const farm *f, const farmdata *fd, unsigned k); // condizioni del capitolo k
// Sblocca i capitoli pronti, in ordine. Restituisce quanti ne ha sbloccati ora.
unsigned story_check(farm *f, const farmdata *fd, const gamedata *gd, int64_t t);
// Prezzo di un luogo, con lo sconto della storia se tocca a lui.
uint32_t story_place_price(const farm *f, const farmdata *fd, int place);

// --- Titoli -------------------------------------------------------------------------------

bool story_title_got(const farm *f, unsigned k);
unsigned story_titles_check(farm *f, const farmdata *fd); // titoli nuovi
bool story_set_title(farm *f, const farmdata *fd, int k);  // -1 = nessuno; solo titoli sbloccati
const char *story_title_name(const farm *f, const farmdata *fd, fd_lang lang); // NULL = nessuno

// --- Profilo del 3DS e compleanno -----------------------------------------------------------

// Nome in UTF-8 (tagliato a FARM_NAME_MAX - 1 byte senza spezzare un carattere) e
// compleanno; month/day = 0: non impostato. false se la data non esiste.
bool story_set_profile(farm *f, const char *name, unsigned month, unsigned day);
void story_set_name(farm *f, const char *name);
bool story_is_birthday(const farm *f, const sim_date *d);

// Ogni minuto della simulazione: capitoli, titoli e Almanacco all'ora piena, regalo del
// compleanno a mezzanotte.
void story_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep);

// --- Almanacco ----------------------------------------------------------------------------

typedef enum {
    ALM_RES = 0,    // indice di fd->res (senza i Pokemon dei fossili)
    ALM_RECIPE,     // indice di fd->recipes
    ALM_PLACE,      // indice di fd->places
    ALM_TRAIT,      // bit del tratto (0..TRAIT_COUNT-1)
    ALM_AURA,       // fd_aura_kind (1..AURA_COUNT-1)
    ALM_WILD,       // indice di fd->wilds
    ALM_CLIENT,     // indice di fd->clients
    ALM_KIND_COUNT
} almanac_kind;

void almanac_update(farm *f, const farmdata *fd);
void almanac_note_recipe(farm *f, int recipe);
bool almanac_exists(const farmdata *fd, almanac_kind kind, unsigned idx); // la voce c'e'
bool almanac_known(const farm *f, const farmdata *fd, almanac_kind kind, unsigned idx);
unsigned almanac_total(const farmdata *fd, almanac_kind kind);
unsigned almanac_count(const farm *f, const farmdata *fd, almanac_kind kind);
// Collegamenti: ricette che producono la risorsa e ricette che la usano.
unsigned almanac_made_by(const farmdata *fd, int res, int16_t *recipes, unsigned max);
unsigned almanac_used_by(const farmdata *fd, int res, int16_t *recipes, unsigned max);
