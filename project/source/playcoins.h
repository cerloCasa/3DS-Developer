// playcoins.h - Monete di gioco del 3DS (gamecoin.dat nei dati extra condivisi f000000b).
#pragma once

#include <stdbool.h>

#include "shop.h"

// Apre l'archivio dei dati extra condivisi. false se il sistema non da' accesso
// (in quel caso il negozio mostra "Monete di gioco non accessibili").
bool playcoins_open(wallet *w);
void playcoins_close(void);
