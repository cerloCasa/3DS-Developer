// net.h - chiamate al backend di FantaVincenzo (https://fantavincenzo.cerlo.it/api).
//
// Convenzioni del backend (docs/endpoint-backend.html del sito):
//   - JSON in entrata e in uscita, campi in snake_case;
//   - successo  { "stato": true, ... };
//   - errore    { "stato": false, "errore": "...", "codice": "...", "dettagli": [...] };
//   - accesso con HTTP Basic, le credenziali partono a ogni richiesta.
#pragma once

#include <jansson.h>
#include <stdbool.h>

#define API_BASE "https://fantavincenzo.cerlo.it/api"

// Esito di una chiamata. Se ok e' falso, `codice` e `messaggio` dicono perche':
// i codici del backend (es. MERCATO_CHIUSO) o quelli locali RETE, RISPOSTA_NON_VALIDA.
typedef struct {
    bool ok;
    long http;
    char codice[32];
    char messaggio[256];
} api_esito;

bool net_init(void);
void net_exit(void);

// Credenziali per le richieste successive (NULL = nessuna).
void net_set_credenziali(const char *username, const char *password);

// GET di `percorso` (es. "/stato", "/formazione?giornata=11").
// Con successo *out e' la risposta intera (da liberare con json_decref).
api_esito api_get(const char *percorso, json_t **out);

// PUT o POST con il corpo JSON `body` (non viene liberato). *out puo' essere NULL.
api_esito api_send(const char *metodo, const char *percorso, json_t *body, json_t **out);

// --- Lettura comoda dei campi JSON -----------------------------------------

const char *js(json_t *o, const char *chiave);      // "" se manca o non e' una stringa
long long ji(json_t *o, const char *chiave);        // 0 se manca
double jd(json_t *o, const char *chiave);           // 0 se manca
bool jnull(json_t *o, const char *chiave);          // vero se manca o e' null
bool jb(json_t *o, const char *chiave);
json_t *jo(json_t *o, const char *chiave);          // NULL se manca o e' null
json_t *ja(json_t *o, const char *chiave);          // array o NULL

// Codifica per la query string (spazi, accenti...).
void url_encode(const char *in, char *out, size_t out_size);
