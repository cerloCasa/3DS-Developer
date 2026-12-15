// words.h - Liste di parole (romfs:/parole/, generate da tools/parole.py).
#pragma once

#include <stdbool.h>

typedef struct {
	char *data;   // parole da 5 lettere una dopo l'altra, senza separatori
	int count;
} word_list;

// Legge un file con una parola di 5 lettere a-z per riga (le altre righe
// vengono ignorate). false se il file manca o non contiene parole.
bool words_load(word_list *list, const char *path);
void words_free(word_list *list);

// Parola numero i (5 caratteri, NON terminata da '\0').
const char *words_get(const word_list *list, int i);

// Ricerca binaria: la lista deve essere in ordine alfabetico.
bool words_contains(const word_list *list, const char *word);
