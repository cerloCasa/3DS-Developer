#include "game.h"

#include <stdio.h>
#include <string.h>

static const char *const ORDINAL[WORD_LEN] = { "1a", "2a", "3a", "4a", "5a" };

void game_start(game *g, const char *answer, bool daily, int day)
{
	memset(g, 0, sizeof(*g));
	memcpy(g->answer, answer, WORD_LEN);
	g->daily = daily;
	g->day = day;
	g->status = GAME_PLAYING;
}

void game_score(const char *answer, const char *guess, mark out[WORD_LEN])
{
	int left[26] = { 0 };  // lettere della soluzione non ancora abbinate

	for (int i = 0; i < WORD_LEN; i++) {
		if (guess[i] == answer[i])
			out[i] = MARK_CORRECT;
		else {
			out[i] = MARK_ABSENT;
			left[answer[i] - 'a']++;
		}
	}
	for (int i = 0; i < WORD_LEN; i++) {
		if (out[i] == MARK_CORRECT)
			continue;
		int c = guess[i] - 'a';
		if (left[c] > 0) {
			out[i] = MARK_PRESENT;
			left[c]--;
		}
	}
}

bool game_hard_ok(const game *g, const char *guess, char *msg, size_t msg_size)
{
	for (int t = 0; t < g->count; t++) {
		const char *prev = g->guesses[t];
		mark m[WORD_LEN];
		game_score(g->answer, prev, m);

		// Lettere verdi: stessa lettera nella stessa posizione.
		for (int i = 0; i < WORD_LEN; i++) {
			if (m[i] == MARK_CORRECT && guess[i] != prev[i]) {
				snprintf(msg, msg_size, "La %s lettera deve essere %c", ORDINAL[i], prev[i] - 'a' + 'A');
				return false;
			}
		}

		// Lettere gialle e verdi: usate almeno tante volte quante trovate.
		int need[26] = { 0 }, have[26] = { 0 };
		for (int i = 0; i < WORD_LEN; i++) {
			if (m[i] != MARK_ABSENT)
				need[prev[i] - 'a']++;
			have[guess[i] - 'a']++;
		}
		for (int c = 0; c < 26; c++) {
			if (have[c] < need[c]) {
				snprintf(msg, msg_size, "Devi usare la lettera %c", 'A' + c);
				return false;
			}
		}
	}
	return true;
}

void game_add_guess(game *g, const char *guess)
{
	if (g->status != GAME_PLAYING || g->count >= MAX_TRIES)
		return;
	memcpy(g->guesses[g->count], guess, WORD_LEN);
	g->guesses[g->count][WORD_LEN] = '\0';
	g->count++;

	if (memcmp(guess, g->answer, WORD_LEN) == 0)
		g->status = GAME_WON;
	else if (g->count >= MAX_TRIES)
		g->status = GAME_LOST;
}

mark game_letter_mark(const game *g, char letter)
{
	mark best = MARK_NONE;
	for (int t = 0; t < g->count; t++) {
		mark m[WORD_LEN];
		game_score(g->answer, g->guesses[t], m);
		for (int i = 0; i < WORD_LEN; i++)
			if (g->guesses[t][i] == letter && m[i] > best)
				best = m[i];
	}
	return best;
}
