// summary.h - riepilogo "Mentre eri via..." del tempo simulato all'apertura.
//
// Righe di testo gia' pronte (in italiano) dal sim_report: tempo passato, produzione,
// laboratori, Pokemon, viaggi, economia e, una per una, gli imprevisti. E' anche la
// prima pagina del registro degli eventi (fase 8).
#pragma once

#include <stdbool.h>

#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "sim.h"

#define SUMMARY_LINE 96
#define SUMMARY_MAX 64
#define SUMMARY_MIN_MINUTES 30  // sotto questa assenza il riepilogo si mostra solo con un imprevisto

typedef struct {
    char text[SUMMARY_LINE];
} summary_line;

// Vale la pena mostrarlo? (assenza lunga, orologio indietro o almeno un imprevisto)
bool summary_worth(const sim_report *r);
// Scrive fino a `max` righe; la prima e' il titolo. Restituisce le righe scritte.
unsigned summary_build(const farmdata *fd, const gamedata *gd, const sim_report *r, summary_line *out, unsigned max);
// Una riga per un imprevisto.
void summary_incident(const farmdata *fd, const gamedata *gd, const sim_incident *x, char *buf, size_t size);
