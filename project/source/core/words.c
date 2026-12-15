#include "words.h"

#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool is_word(const char *s, size_t len)
{
	if (len != WORD_LEN)
		return false;
	for (size_t i = 0; i < len; i++)
		if (s[i] < 'a' || s[i] > 'z')
			return false;
	return true;
}

bool words_load(word_list *list, const char *path)
{
	list->data = NULL;
	list->count = 0;

	FILE *f = fopen(path, "rb");
	if (!f)
		return false;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size <= 0) {
		fclose(f);
		return false;
	}

	char *text = malloc((size_t)size + 1);
	bool ok = text && fread(text, 1, (size_t)size, f) == (size_t)size;
	fclose(f);
	if (!ok) {
		free(text);
		return false;
	}
	text[size] = '\0';

	// Le parole si compattano all'inizio dello stesso buffer: ogni riga
	// valida occupa almeno 6 byte (5 lettere + a capo), quindi non si
	// sovrascrive mai testo non ancora letto.
	int count = 0;
	char *line = text;
	while (*line) {
		char *end = strchr(line, '\n');
		size_t len = end ? (size_t)(end - line) : strlen(line);
		size_t trimmed = len;
		if (trimmed > 0 && line[trimmed - 1] == '\r')
			trimmed--;
		if (is_word(line, trimmed)) {
			memmove(text + count * WORD_LEN, line, WORD_LEN);
			count++;
		}
		if (!end)
			break;
		line = end + 1;
	}

	if (count == 0) {
		free(text);
		return false;
	}
	list->data = text;
	list->count = count;
	return true;
}

void words_free(word_list *list)
{
	free(list->data);
	list->data = NULL;
	list->count = 0;
}

const char *words_get(const word_list *list, int i)
{
	return list->data + (size_t)i * WORD_LEN;
}

bool words_contains(const word_list *list, const char *word)
{
	int lo = 0, hi = list->count - 1;
	while (lo <= hi) {
		int mid = lo + (hi - lo) / 2;
		int c = memcmp(words_get(list, mid), word, WORD_LEN);
		if (c == 0)
			return true;
		if (c < 0)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return false;
}
