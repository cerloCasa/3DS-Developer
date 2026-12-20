// pixart.h - grafica in pixel art della Pokefattoria (atlante gfx/art.t3s, fase 8, blocco 5).
//
// Le immagini sono disegnate da tools/grafica.py: icone delle risorse (24x24), luoghi
// della mappa (32x32) e meteo (12x12). Si legano alle chiavi di risorse.tsv e
// luoghi.tsv all'avvio; le risorse senza immagine tornano al tassello con due lettere.
#pragma once

#include <stdbool.h>

#include "farmdata.h"

bool pixart_init(void);
void pixart_exit(void);
void pixart_bind(const farmdata *fd);   // dopo farmdata_load

// false se la risorsa (o il luogo) non ha un'immagine.
bool pixart_res(int res, float x, float y, float size);
bool pixart_place(int place, float x, float y, float size);
void pixart_weather(int weather, float x, float y);
