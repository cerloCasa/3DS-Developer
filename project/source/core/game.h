// game.h - Una partita: parola da indovinare, tentativi e colori.
//
// Non dipende dal 3DS: si compila anche sul PC per i test (tests/).
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define WORD_LEN  5
#define MAX_TRIES 6

typedef enum {
	MARK_NONE = 0,  // lettera non ancora provata
	MARK_ABSENT,    // non c'e' nella parola
	MARK_PRESENT,   // c'e', ma in un'altra posizione
	MARK_CORRECT,   // c'e', in questa posizione
} mark;

typedef enum {
	GAME_PLAYING = 0,
	GAME_WON,
	GAME_LOST,
} game_status;

typedef struct {
	char answer[WORD_LEN + 1];                 // minuscole a-z
	char guesses[MAX_TRIES][WORD_LEN + 1];
	int count;                                  // tentativi fatti
	bool daily;                                 // parola del giorno o extra
	bool hard;                                  // modalita' difficile
	int day;                                    // giorno in cui e' iniziata (giorni dal 1970)
	game_status status;
} game;

// Nuova partita con la parola indicata (5 lettere minuscole).
void game_start(game *g, const char *answer, bool daily, int day);

// Colori di un tentativo rispetto alla soluzione. Le lettere doppie
// contano quante volte compaiono davvero: con soluzione "palla" e
// tentativo "lilla" la prima L e' assente.
void game_score(const char *answer, const char *guess, mark out[WORD_LEN]);

// Modalita' difficile: il tentativo deve rispettare gli indizi gia' trovati
// (lettere verdi al loro posto, lettere gialle usate). Se non li rispetta
// scrive il motivo in msg e ritorna false.
bool game_hard_ok(const game *g, const char *guess, char *msg, size_t msg_size);

// Aggiunge un tentativo gia' controllato e aggiorna lo stato della partita.
void game_add_guess(game *g, const char *guess);

// Colore migliore trovato finora per una lettera (per la tastiera).
mark game_letter_mark(const game *g, char letter);
