// guide.h - guida a missioni del vecchio fattore e incarichi del giorno.
//
// Guida (guida.tsv): compiti in ordine, uno alla volta. Ogni compito si completa
// guardando lo stato della partita (un luogo comprato, un ordine fatto...) o un
// evento segnato dalle azioni del fattore (raccogliere, nutrire, assumere, portare
// un Pokemon dalla banca), anche se e' successo prima di arrivare a quel compito.
// Ogni compito da' qualche ₽. Finche' la guida non e' finita (o saltata) i clienti
// chiedono solo ordini facili: un prodotto, meta' valore, nessuna stella.
//
// Incarichi del giorno: 3 incarichi dal seme della data, preparati da tasks_refresh
// quando l'app si apre (mai dalla simulazione: i giorni persi non si recuperano).
// Contano solo le azioni e la produzione del giorno degli incarichi. Ogni incarico
// paga subito; tutti e 3 danno un premio in piu' (₽ e un consumabile).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"

// --- Guida ------------------------------------------------------------------------------

bool guide_done(const farm *f, const farmdata *fd);
bool guide_step_ok(const farm *f, const farmdata *fd, unsigned k); // condizione del compito k soddisfatta
// Completa i compiti raggiunti, in ordine. Restituisce quanti ne ha completati ora.
unsigned guide_check(farm *f, const farmdata *fd, int64_t t);
void guide_event(farm *f, uint32_t ev);
void guide_skip(farm *f);

// --- Incarichi del giorno ------------------------------------------------------------------

// Prepara gli incarichi del giorno di `now` se non ci sono gia'. true = nuovi incarichi.
bool tasks_refresh(farm *f, const farmdata *fd, int64_t now);
// Un'azione del fattore o della fattoria al minuto t (vale solo nel giorno degli incarichi).
void tasks_note(farm *f, farm_task_kind kind, int param, uint32_t qty, int64_t t);
unsigned tasks_done_today(const farm *f);
