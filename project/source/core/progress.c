#include "progress.h"

#include <stdlib.h>
#include <string.h>

void progress_init(progress *p)
{
	memset(p, 0, sizeof(*p));
	p->day = -1;
	p->last_daily_win = -1;
}

void progress_set_today(progress *p, int today)
{
	if (p->day == today)
		return;
	p->day = today;
	p->daily_started = false;
	p->extra_paid = 0;
}

bool progress_daily_available(const progress *p)
{
	return !p->daily_started;
}

void progress_start_daily(progress *p, const char *answer)
{
	game_start(&p->cur, answer, true, p->day);
	p->has_game = true;
	p->daily_started = true;
}

void progress_start_extra(progress *p, const char *answer)
{
	game_start(&p->cur, answer, false, p->day);
	p->has_game = true;
}

int progress_finish(progress *p)
{
	const game *g = &p->cur;
	if (g->status == GAME_PLAYING)
		return 0;

	p->played++;
	int reward = 0;

	if (g->status == GAME_WON) {
		p->won++;
		p->dist[g->count - 1]++;

		if (g->daily) {
			// La serie continua se l'ultima vittoria e' del giorno prima.
			p->streak = (p->last_daily_win == g->day - 1) ? p->streak + 1 : 1;
			if (p->streak > p->best_streak)
				p->best_streak = p->streak;
			p->last_daily_win = g->day;
			reward = REWARD_DAILY + (g->hard ? REWARD_DAILY_HARD : 0);
		} else if (p->extra_paid < REWARD_EXTRA_COUNT) {
			p->extra_paid++;
			reward = REWARD_EXTRA;
		}
	} else if (g->daily) {
		p->streak = 0;
	}
	return reward;
}

int progress_current_streak(const progress *p)
{
	return (p->last_daily_win >= p->day - 1) ? p->streak : 0;
}

int progress_extra_left(const progress *p)
{
	return REWARD_EXTRA_COUNT - p->extra_paid;
}

// --- Salvataggio ----------------------------------------------------------

bool progress_write(const progress *p, FILE *f)
{
	const game *g = &p->cur;
	fprintf(f, "# GuessTheWord - salvataggio\n");
	fprintf(f, "giorno = %d\n", p->day);
	fprintf(f, "giorno_iniziato = %d\n", p->daily_started);
	fprintf(f, "extra_premiate = %d\n", p->extra_paid);

	fprintf(f, "partita = %d\n", p->has_game);
	fprintf(f, "partita_parola = %s\n", g->answer);
	fprintf(f, "partita_del_giorno = %d\n", g->daily);
	fprintf(f, "partita_difficile = %d\n", g->hard);
	fprintf(f, "partita_giorno = %d\n", g->day);
	fprintf(f, "partita_stato = %d\n", (int)g->status);
	fprintf(f, "partita_tentativi =");
	for (int i = 0; i < g->count; i++)
		fprintf(f, " %s", g->guesses[i]);
	fprintf(f, "\n");

	fprintf(f, "giocate = %d\n", p->played);
	fprintf(f, "vinte = %d\n", p->won);
	fprintf(f, "distribuzione =");
	for (int i = 0; i < MAX_TRIES; i++)
		fprintf(f, " %d", p->dist[i]);
	fprintf(f, "\n");
	fprintf(f, "serie = %d\n", p->streak);
	fprintf(f, "serie_migliore = %d\n", p->best_streak);
	fprintf(f, "ultima_vittoria = %d\n", p->last_daily_win);
	fprintf(f, "monete = %d\n", p->coins);
	return !ferror(f);
}

static bool parse_int(const char *s, int *out)
{
	char *end;
	long v = strtol(s, &end, 10);
	while (*end == ' ' || *end == '\t')
		end++;
	if (end == s || *end != '\0')
		return false;
	*out = (int)v;
	return true;
}

static bool parse_word(const char *s, char *out)
{
	for (int i = 0; i < WORD_LEN; i++)
		if (s[i] < 'a' || s[i] > 'z')
			return false;
	memcpy(out, s, WORD_LEN);
	out[WORD_LEN] = '\0';
	return true;
}

bool progress_read(progress *p, FILE *f)
{
	progress_init(p);
	game *g = &p->cur;
	bool any = false, has_answer = false;
	char line[256];

	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = '\0';
		char *eq = strchr(line, '=');
		if (line[0] == '#' || !eq)
			continue;

		// Chiave senza spazi finali, valore senza spazi iniziali.
		char *k_end = eq;
		while (k_end > line && (k_end[-1] == ' ' || k_end[-1] == '\t'))
			k_end--;
		*k_end = '\0';
		char *key = line, *val = eq + 1;
		while (*val == ' ' || *val == '\t')
			val++;

		int v;
		bool ok = true;
		if (!strcmp(key, "partita_parola"))
			ok = has_answer = parse_word(val, g->answer);
		else if (!strcmp(key, "partita_tentativi")) {
			g->count = 0;
			char *tok = strtok(val, " \t");
			while (tok && g->count < MAX_TRIES) {
				if (strlen(tok) != WORD_LEN || !parse_word(tok, g->guesses[g->count]))
					break;
				g->count++;
				tok = strtok(NULL, " \t");
			}
		} else if (!strcmp(key, "distribuzione")) {
			char *tok = strtok(val, " \t");
			for (int i = 0; i < MAX_TRIES && tok; i++, tok = strtok(NULL, " \t"))
				if (parse_int(tok, &v) && v >= 0)
					p->dist[i] = v;
		} else if (!parse_int(val, &v))
			ok = false;
		else if (!strcmp(key, "giorno"))                p->day = v;
		else if (!strcmp(key, "giorno_iniziato"))       p->daily_started = v != 0;
		else if (!strcmp(key, "extra_premiate"))        p->extra_paid = (v < 0) ? 0 : (v > REWARD_EXTRA_COUNT ? REWARD_EXTRA_COUNT : v);
		else if (!strcmp(key, "partita"))               p->has_game = v != 0;
		else if (!strcmp(key, "partita_del_giorno"))    g->daily = v != 0;
		else if (!strcmp(key, "partita_difficile"))     g->hard = v != 0;
		else if (!strcmp(key, "partita_giorno"))        g->day = v;
		else if (!strcmp(key, "partita_stato"))         g->status = (v >= GAME_PLAYING && v <= GAME_LOST) ? (game_status)v : GAME_PLAYING;
		else if (!strcmp(key, "giocate"))               p->played = v;
		else if (!strcmp(key, "vinte"))                 p->won = v;
		else if (!strcmp(key, "serie"))                 p->streak = v;
		else if (!strcmp(key, "serie_migliore"))        p->best_streak = v;
		else if (!strcmp(key, "ultima_vittoria"))       p->last_daily_win = v;
		else if (!strcmp(key, "monete"))                p->coins = v;
		else
			ok = false;
		any = any || ok;
	}

	// Una partita senza parola valida non si puo' riprendere.
	if (!has_answer)
		p->has_game = false;
	// Lo stato deve essere coerente con i tentativi salvati.
	if (p->has_game && g->status == GAME_PLAYING && g->count >= MAX_TRIES)
		g->status = GAME_LOST;
	return any;
}

// --- Date -----------------------------------------------------------------

// Algoritmo "civil_from_days" di Howard Hinnant.
void progress_date(int day, int *year, int *month, int *mday)
{
	long z = (long)day + 719468;
	long era = (z >= 0 ? z : z - 146096) / 146097;
	long doe = z - era * 146097;
	long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	long y = yoe + era * 400;
	long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	long mp = (5 * doy + 2) / 153;
	long d = doy - (153 * mp + 2) / 5 + 1;
	long m = mp < 10 ? mp + 3 : mp - 9;
	*year = (int)(y + (m <= 2));
	*month = (int)m;
	*mday = (int)d;
}
