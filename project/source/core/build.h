// build.h - acquisto dei luoghi, potenziamenti e consumabili sui luoghi.
//
// Un luogo si compra al prezzo di luoghi.tsv e parte dal livello 1. I potenziamenti
// fino al livello 5 costano ₽ (prezzo del luogo, almeno FD_UPGRADE_MIN_PRICE, per il
// moltiplicatore di potenziamenti.tsv) e dal livello 3 anche materiali dal magazzino.
// Comprare da' BUILD_BUY_REP punti reputazione, ogni potenziamento (livello - 1).
//
// Consumabili (si usano su un luogo, l'effetto si allunga se si usano di nuovo):
//   Concime     un campo all'aperto x1,5 per 24 ore
//   Batteria    un laboratorio x2 per 6 ore
//   Esca        Lago: risorse rare x3 per 12 ore
//   Semi rari   Orto o Prato fiorito: risorse rare x2 per 24 ore
//   Repellente  nessun selvatico in un campo o laboratorio per 48 ore (selvatici: fase 6, blocco 4)
//   Kit         un laboratorio senza guasti per 72 ore (guasti: fase 6, blocco 4)
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"

#define BUILD_BUY_REP 1
#define BUILD_BOOST_FIELD 1.5f
#define BUILD_BOOST_LAB 2.0f
#define BUILD_RARE_BAIT 3.0f
#define BUILD_RARE_SEEDS 2.0f

typedef enum {
    BUILD_OK = 0,
    BUILD_ARGS,
    BUILD_OWNED,        // gia' comprato
    BUILD_NOT_OWNED,
    BUILD_MAX_LEVEL,
    BUILD_NO_MONEY,
    BUILD_NO_MATERIALS,
    BUILD_NO_STOCK,     // consumabile non in magazzino
    BUILD_WRONG_PLACE,  // il consumabile non vale per quel luogo
    BUILD_NOT_CONSUMABLE,
} build_status;
const char *build_status_str(build_status s);

build_status build_buy(farm *f, const farmdata *fd, int place);

// Costo per passare al livello `level` (2..5): ₽ e materiali (puntatore ai dati di farmdata).
uint32_t build_upgrade_price(const farmdata *fd, int place, unsigned level);
const fd_upgrade *build_upgrade_needs(const farmdata *fd, int place, unsigned level);
// Controlla tutto senza cambiare niente (BUILD_OK = si puo').
build_status build_can_upgrade(const farm *f, const farmdata *fd, int place);
build_status build_upgrade(farm *f, const farmdata *fd, int place);

// Consumabili: usa un'unita' del magazzino sul luogo, all'ora f->last_seen.
build_status build_use(farm *f, const farmdata *fd, int place, int res);
// Il consumabile vale per quel luogo?
bool build_use_ok(const farmdata *fd, int place, int res);

// Effetti attivi al minuto t (usati dalla simulazione).
float build_boost(const farm *f, const farmdata *fd, int place, int64_t t);      // Concime / Batteria
float build_rare_boost(const farm *f, const farmdata *fd, int place, int64_t t); // Esca / Semi rari

// Probabilita' di base delle risorse rare di un campo (0 sotto il livello 4 e nella Serra).
float build_rare_base(const farm *f, const farmdata *fd, int place);
