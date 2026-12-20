// events.h - registro degli eventi (fase 8, blocco 1).
//
// Anello degli ultimi FARM_EVENTS eventi nel file della partita: raccolte, vendite,
// ordini, imprevisti, schiuse, aste, Gazzette, arrivi e partenze della banca,
// minigiochi. L'interfaccia mostra gli ultimi 7 giorni; il riepilogo "Mentre eri
// via..." (summary.h) e' la prima pagina.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "sim.h"

#define EVENTS_DAYS 7

void events_add(farm *f, const farm_event *e);
// Evento k-esimo dal piu' recente (0 = l'ultimo). NULL oltre la fine.
const farm_event *events_get(const farm *f, unsigned k);
// Eventi degli ultimi EVENTS_DAYS giorni prima di `now`.
unsigned events_recent(const farm *f, int64_t now);
// Ogni minuto della simulazione: la Gazzetta delle 6.
void events_minute(farm *f, int64_t t);
