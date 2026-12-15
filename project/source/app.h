// app.h - stato condiviso fra le schermate e loro punti d'ingresso.
//
// Ogni schermata ha il suo ciclo e restituisce quella successiva.
#pragma once

#include <jansson.h>
#include <stdbool.h>

#include "net.h"

typedef enum { SCR_HOME, SCR_LIVE, SCR_FORMAZIONE, SCR_MERCATO, SCR_LOGIN, SCR_ESCI } screen_id;

typedef struct {
    char username[64];
    char nome[64];          // nome dell'allenatore
    long long squadra_id;   // 0 se l'utente non ha una fantasquadra
    char squadra[64];
    json_t *stato;          // GET /api/stato, aggiornato dalla home
} app_state;

extern app_state g_app;

screen_id login_run(void);
screen_id home_run(void);
screen_id live_run(void);
screen_id formazione_run(void);
screen_id mercato_run(void);

// Ruoli Mantra nell'ordine del campo (Por, Dc, B, Dd, Ds, E, M, C, W, T, A, Pc).
int ruolo_ordine(const char *ruolo);
// "Dc/E" dai ruoli di un giocatore (array JSON di stringhe).
void ruoli_testo(json_t *ruoli, char *out, size_t n);
// Il ruolo piu' arretrato del giocatore, per ordinare.
int ruoli_min(json_t *ruoli);
// Colore del reparto del ruolo.
unsigned ruolo_colore(const char *ruolo);

// Mostra un errore della chiamata. Se le credenziali non valgono piu' restituisce vero:
// chi chiama deve tornare al login.
bool mostra_errore(const char *titolo, const api_esito *e);
