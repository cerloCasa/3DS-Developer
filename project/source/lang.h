// lang.h - testi dell'interfaccia (romfs:/lang/it.txt e en.txt).
//
// Ogni riga e' "chiave = testo". Le righe vuote e quelle che iniziano con # si
// saltano; nel testo "\n" diventa un a capo. Una chiave che manca nella lingua
// scelta si cerca in italiano, e se manca anche li' si mostra la chiave stessa:
// cosi' un testo dimenticato si vede subito senza far cadere l'app.
#pragma once

#include <stdbool.h>

#include "farmdata.h"

bool lang_load(fd_lang lang);   // false se il file non si legge (restano le chiavi)
void lang_free(void);
fd_lang lang_current(void);

const char *T(const char *key);
