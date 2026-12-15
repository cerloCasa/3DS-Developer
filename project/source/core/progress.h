// progress.h - Premi in monete, statistiche e salvataggio su file.
//
// Regole dei premi (decise per GuessTheWord):
//   - parola del giorno indovinata: REWARD_DAILY monete (+1 in modalita' difficile);
//     persa: niente, e non si rigioca;
//   - parole extra: le prime REWARD_EXTRA_COUNT indovinate nel giorno danno
//     REWARD_EXTRA moneta ciascuna, le altre 0; le perse non consumano premi;
//   - nessun controllo sulla data e nessun premio da riscuotere dopo: se il
//     saldo e' gia' al massimo, le monete in piu' sono perse (lo decide main.c).
#pragma once

#include <stdbool.h>
#include <stdio.h>

#include "game.h"

#define REWARD_DAILY       5
#define REWARD_DAILY_HARD  1
#define REWARD_EXTRA       1
#define REWARD_EXTRA_COUNT 5

typedef struct {
	// Contatori del giorno "day" (giorni dal 1970).
	int day;
	bool daily_started;   // parola del giorno di "day" gia' iniziata
	int extra_paid;       // parole extra gia' premiate in "day"

	// Partita in corso o appena finita.
	bool has_game;
	game cur;

	// Statistiche.
	int played, won;
	int dist[MAX_TRIES];      // vittorie per numero di tentativi
	int streak, best_streak;  // parole del giorno vinte di fila
	int last_daily_win;       // giorno dell'ultima parola del giorno vinta (-1: mai)
	int coins;                // monete ricevute in totale
} progress;

void progress_init(progress *p);

// Passa al giorno indicato: se e' cambiato azzera i contatori del giorno.
void progress_set_today(progress *p, int today);

// La parola del giorno di oggi si puo' ancora iniziare?
bool progress_daily_available(const progress *p);

// Inizia una partita e la segna come in corso.
void progress_start_daily(progress *p, const char *answer);
void progress_start_extra(progress *p, const char *answer);

// Registra la fine della partita in corso (vinta o persa): statistiche e
// contatori. Ritorna le monete spettanti (0 se nessuna). Va chiamata una
// sola volta, subito dopo il tentativo che chiude la partita.
int progress_finish(progress *p);

// Serie di vittorie da mostrare oggi (0 se ieri non si e' vinto).
int progress_current_streak(const progress *p);

// Premi extra ancora disponibili oggi.
int progress_extra_left(const progress *p);

// Salvataggio come testo "chiave = valore".
bool progress_write(const progress *p, FILE *f);
// Legge un salvataggio; le chiavi mancanti o non valide restano ai valori
// di progress_init. Ritorna false se il file non contiene nulla di valido.
bool progress_read(progress *p, FILE *f);

// Data dal numero di giorni dal 1970.
void progress_date(int day, int *year, int *month, int *mday);
