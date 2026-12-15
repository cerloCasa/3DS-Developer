// GuessTheWord - indovina la parola italiana di 5 lettere in 6 tentativi.
//
// Ogni giorno c'e' una parola del giorno (uguale su ogni console, ricavata
// dalla data), poi parole extra illimitate. Le parole indovinate danno
// Monete di gioco del 3DS: vedi core/progress.h per le regole.
//
// Schermo superiore: griglia dei tentativi e messaggi.
// Schermo inferiore: tastiera QWERTY (touch o pulsanti) e comandi.
//
// Comandi:
//   D-Pad / Circle Pad  sposta il cursore sulla tastiera
//   A                   premi il tasto (a partita finita: nuova parola)
//   B                   cancella una lettera
//   R                   invia il tentativo
//   Y                   modalita' difficile (solo prima del primo tentativo)
//   X                   statistiche
//   START               esci

#include <3ds.h>
#include <citro2d.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "game.h"
#include "playcoins.h"
#include "progress.h"
#include "words.h"

#define TOP_W 400
#define BOT_W 320
#define SCR_H 240

#define SAVE_DIR  "sdmc:/3ds/guesstheword"
#define SAVE_FILE SAVE_DIR "/salvataggio.txt"
#define SAVE_TMP  SAVE_DIR "/salvataggio.tmp"

// --- Colori ---------------------------------------------------------------

#define COL_BG       C2D_Color32(0x1B, 0x1E, 0x27, 0xFF)
#define COL_PANEL    C2D_Color32(0x2A, 0x2F, 0x3B, 0xFF)
#define COL_BORDER   C2D_Color32(0x45, 0x4B, 0x5A, 0xFF)
#define COL_TYPING   C2D_Color32(0x8A, 0x91, 0xA3, 0xFF)
#define COL_WHITE    C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF)
#define COL_GREY     C2D_Color32(0x9A, 0xA0, 0xB0, 0xFF)
#define COL_DIM      C2D_Color32(0x5C, 0x62, 0x70, 0xFF)
#define COL_CORRECT  C2D_Color32(0x2B, 0xA5, 0x8F, 0xFF)
#define COL_PRESENT  C2D_Color32(0xE3, 0xA2, 0x1A, 0xFF)
#define COL_ABSENT   C2D_Color32(0x3A, 0x3F, 0x4B, 0xFF)
#define COL_KEY      C2D_Color32(0x5A, 0x61, 0x72, 0xFF)
#define COL_ERROR    C2D_Color32(0xE5, 0x48, 0x4D, 0xFF)
#define COL_COIN     C2D_Color32(0xF2, 0xC9, 0x4C, 0xFF)

// --- Griglia (schermo superiore) -----------------------------------------

#define CELL      26
#define CELL_GAP  3
#define GRID_W    (WORD_LEN * CELL + (WORD_LEN - 1) * CELL_GAP)
#define GRID_X    ((TOP_W - GRID_W) / 2)
#define GRID_Y    40

// --- Tastiera (schermo inferiore) ----------------------------------------

#define KEY_W     28
#define KEY_H     34
#define KEY_GAP   3
#define WIDE_W    44
#define KB_Y      52
#define KB_ROWS   3

#define K_ENTER   '\n'
#define K_DELETE  '\b'

static const char *const KB_LAYOUT[KB_ROWS] = {
	"qwertyuiop",
	"asdfghjkl",
	"\nzxcvbnm\b",
};

typedef struct {
	int x, y, w, h;
} rect;

static rect key_rect(int row, int col)
{
	const char *keys = KB_LAYOUT[row];
	int n = (int)strlen(keys);
	int total = 0;
	for (int i = 0; i < n; i++)
		total += (keys[i] == K_ENTER || keys[i] == K_DELETE) ? WIDE_W : KEY_W;
	total += (n - 1) * KEY_GAP;

	int x = (BOT_W - total) / 2;
	for (int i = 0; i < col; i++)
		x += ((keys[i] == K_ENTER || keys[i] == K_DELETE) ? WIDE_W : KEY_W) + KEY_GAP;
	int w = (keys[col] == K_ENTER || keys[col] == K_DELETE) ? WIDE_W : KEY_W;
	return (rect){ x, KB_Y + row * (KEY_H + KEY_GAP), w, KEY_H };
}

static const rect BTN_HARD  = { 8, 8, 148, 30 };
static const rect BTN_STATS = { 164, 8, 148, 30 };
static const rect BTN_NEXT  = { 60, 176, 200, 40 };

static bool in_rect(rect r, int x, int y)
{
	return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

// --- Stato dell'app --------------------------------------------------------

static word_list g_solutions, g_guesses;
static progress g_prog;
static char g_input[WORD_LEN + 1];
static int g_input_len;
static int g_coins = -1;          // saldo del sistema, -1 se non leggibile

static char g_msg[96];
static u32 g_msg_color;
static int g_msg_frames;          // 0: messaggio fisso

static int g_kb_row, g_kb_col;
static bool g_show_stats;

static C2D_TextBuf g_textbuf;

static void set_msg(const char *text, u32 color, int frames)
{
	snprintf(g_msg, sizeof(g_msg), "%s", text);
	g_msg_color = color;
	g_msg_frames = frames;
}

static int today(void)
{
	// Sul 3DS time() restituisce l'ora locale dell'orologio di sistema.
	return (int)(time(NULL) / 86400);
}

// --- Salvataggio -----------------------------------------------------------

static void save(void)
{
	mkdir("sdmc:/3ds", 0777);
	mkdir(SAVE_DIR, 0777);

	FILE *f = fopen(SAVE_TMP, "w");
	if (!f) {
		set_msg("Impossibile salvare sulla SD", COL_ERROR, 180);
		return;
	}
	bool ok = progress_write(&g_prog, f);
	ok = (fclose(f) == 0) && ok;
	if (!ok) {
		set_msg("Impossibile salvare sulla SD", COL_ERROR, 180);
		return;
	}
	// Sulla SD rename non sovrascrive: si toglie prima il vecchio file.
	// Se si spegne a meta', load() riprende dal file temporaneo.
	remove(SAVE_FILE);
	rename(SAVE_TMP, SAVE_FILE);
}

static void load(void)
{
	const char *paths[] = { SAVE_FILE, SAVE_TMP };
	for (int i = 0; i < 2; i++) {
		FILE *f = fopen(paths[i], "r");
		if (!f)
			continue;
		bool ok = progress_read(&g_prog, f);
		fclose(f);
		if (ok)
			return;
	}
	progress_init(&g_prog);
}

// --- Partite ---------------------------------------------------------------

static const char *daily_word(int day)
{
	int n = g_solutions.count;
	return words_get(&g_solutions, ((day % n) + n) % n);
}

static void copy_word(char *dst, const char *src)
{
	memcpy(dst, src, WORD_LEN);
	dst[WORD_LEN] = '\0';
}

// Parte la prossima partita: la parola del giorno se non e' ancora stata
// iniziata, altrimenti una parola extra. Si salva subito, cosi' chiudere
// il gioco non cambia la parola.
static void start_next_game(void)
{
	bool hard = g_prog.has_game && g_prog.cur.hard;  // si ricorda l'ultima scelta
	char word[WORD_LEN + 1];

	progress_set_today(&g_prog, today());
	if (progress_daily_available(&g_prog)) {
		copy_word(word, daily_word(g_prog.day));
		progress_start_daily(&g_prog, word);
	} else {
		const char *daily = daily_word(g_prog.day);
		int i = rand() % g_solutions.count;
		if (g_solutions.count > 1 && memcmp(words_get(&g_solutions, i), daily, WORD_LEN) == 0)
			i = (i + 1) % g_solutions.count;
		copy_word(word, words_get(&g_solutions, i));
		progress_start_extra(&g_prog, word);
	}
	g_prog.cur.hard = hard;
	g_input_len = 0;
	g_input[0] = '\0';
	g_msg[0] = '\0';
	save();
}

// Da' le monete vinte, senza superare il massimo del sistema: quelle in
// piu' sono perse.
static void give_reward(int reward, int tries)
{
	char text[96];

	if (reward <= 0) {
		snprintf(text, sizeof(text), "Indovinata in %d! Premi di oggi finiti", tries);
		set_msg(text, COL_CORRECT, 0);
		return;
	}

	int balance = PLAYCOINS_read();
	if (balance < 0) {
		set_msg("Monete di gioco non accessibili: premio perso", COL_ERROR, 0);
		return;
	}

	int room = PLAYCOINS_MAX - balance;
	int given = reward < room ? reward : room;
	if (given > 0 && !PLAYCOINS_add(given)) {
		set_msg("Errore nello scrivere le monete: premio perso", COL_ERROR, 0);
		return;
	}
	g_coins = balance + given;
	g_prog.coins += given;

	if (given == reward)
		snprintf(text, sizeof(text), "Indovinata in %d! +%d monete", tries, given);
	else if (given > 0)
		snprintf(text, sizeof(text), "+%d monete: saldo a %d, %d perse", given, PLAYCOINS_MAX, reward - given);
	else
		snprintf(text, sizeof(text), "Hai già %d monete: premio perso", PLAYCOINS_MAX);
	set_msg(text, given > 0 ? COL_COIN : COL_ERROR, 0);
}

static void submit(void)
{
	game *g = &g_prog.cur;
	if (g->status != GAME_PLAYING)
		return;
	if (g_input_len < WORD_LEN) {
		set_msg("Servono 5 lettere", COL_ERROR, 120);
		return;
	}
	if (!words_contains(&g_guesses, g_input)) {
		set_msg("Parola non nel dizionario", COL_ERROR, 120);
		return;
	}
	char why[64];
	if (g->hard && !game_hard_ok(g, g_input, why, sizeof(why))) {
		set_msg(why, COL_ERROR, 150);
		return;
	}

	game_add_guess(g, g_input);
	g_input_len = 0;
	g_input[0] = '\0';

	if (g->status != GAME_PLAYING) {
		// Si salva prima di dare le monete: se il gioco si chiudesse a meta',
		// la partita risulta comunque finita e non si puo' vincere due volte.
		int reward = progress_finish(&g_prog);
		save();
		if (g->status == GAME_WON)
			give_reward(reward, g->count);
		else {
			char text[64];
			snprintf(text, sizeof(text), "La parola era %c%c%c%c%c",
			         g->answer[0] - 32, g->answer[1] - 32, g->answer[2] - 32,
			         g->answer[3] - 32, g->answer[4] - 32);
			set_msg(text, COL_ERROR, 0);
		}
	} else {
		g_msg[0] = '\0';
	}
	save();
}

static void press_key(char k)
{
	if (g_prog.cur.status != GAME_PLAYING)
		return;
	if (k == K_ENTER)
		submit();
	else if (k == K_DELETE) {
		if (g_input_len > 0)
			g_input[--g_input_len] = '\0';
	} else if (g_input_len < WORD_LEN) {
		g_input[g_input_len++] = k;
		g_input[g_input_len] = '\0';
	}
}

static bool hard_toggle_allowed(void)
{
	return g_prog.cur.status == GAME_PLAYING && g_prog.cur.count == 0;
}

static void toggle_hard(void)
{
	if (!hard_toggle_allowed()) {
		set_msg("La difficoltà si cambia prima del primo tentativo", COL_ERROR, 150);
		return;
	}
	g_prog.cur.hard = !g_prog.cur.hard;
	save();
}

// --- Disegno ---------------------------------------------------------------

static void text(const char *s, float x, float y, float scale, u32 color, u32 flags)
{
	C2D_Text t;
	C2D_TextParse(&t, g_textbuf, s);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0.5f, scale, scale, color);
}

// Testo centrato nel rettangolo.
static void text_in(const char *s, rect r, float scale, u32 color)
{
	C2D_Text t;
	C2D_TextParse(&t, g_textbuf, s);
	C2D_TextOptimize(&t);
	float w, h;
	C2D_TextGetDimensions(&t, scale, scale, &w, &h);
	C2D_DrawText(&t, C2D_WithColor, r.x + (r.w - w) / 2.0f, r.y + (r.h - h) / 2.0f,
	             0.5f, scale, scale, color);
}

static void box(rect r, u32 fill)
{
	C2D_DrawRectSolid(r.x, r.y, 0.0f, r.w, r.h, fill);
}

static void outlined(rect r, u32 border, u32 fill, int thickness)
{
	box(r, border);
	box((rect){ r.x + thickness, r.y + thickness, r.w - 2 * thickness, r.h - 2 * thickness }, fill);
}

static u32 mark_color(mark m)
{
	switch (m) {
	case MARK_CORRECT: return COL_CORRECT;
	case MARK_PRESENT: return COL_PRESENT;
	case MARK_ABSENT:  return COL_ABSENT;
	default:           return COL_KEY;
	}
}

static void draw_top(void)
{
	const game *g = &g_prog.cur;
	char line[96];

	text("GuessTheWord", 8, 6, 0.6f, COL_WHITE, 0);
	if (g_coins >= 0)
		snprintf(line, sizeof(line), "Monete: %d", g_coins);
	else
		snprintf(line, sizeof(line), "Monete: --");
	text(line, TOP_W - 8, 8, 0.5f, COL_COIN, C2D_AlignRight);

	if (g->daily) {
		int y, m, d;
		progress_date(g->day, &y, &m, &d);
		snprintf(line, sizeof(line), "Parola del giorno · %02d/%02d/%04d%s", d, m, y,
		         g->hard ? " · Difficile" : "");
	} else {
		snprintf(line, sizeof(line), "Parola extra · premi di oggi: %d/%d%s",
		         progress_extra_left(&g_prog), REWARD_EXTRA_COUNT, g->hard ? " · Difficile" : "");
	}
	text(line, TOP_W / 2.0f, 24, 0.45f, COL_GREY, C2D_AlignCenter);

	for (int row = 0; row < MAX_TRIES; row++) {
		mark marks[WORD_LEN];
		bool done = row < g->count;
		bool typing = row == g->count && g->status == GAME_PLAYING;
		if (done)
			game_score(g->answer, g->guesses[row], marks);

		for (int col = 0; col < WORD_LEN; col++) {
			rect r = { GRID_X + col * (CELL + CELL_GAP), GRID_Y + row * (CELL + CELL_GAP), CELL, CELL };
			char letter[2] = { 0, 0 };

			if (done) {
				box(r, mark_color(marks[col]));
				letter[0] = g->guesses[row][col] - 32;
			} else if (typing && col < g_input_len) {
				outlined(r, COL_TYPING, COL_BG, 2);
				letter[0] = g_input[col] - 32;
			} else {
				outlined(r, COL_BORDER, COL_BG, 2);
			}
			if (letter[0])
				text_in(letter, r, 0.7f, COL_WHITE);
		}
	}

	if (g_msg[0])
		text(g_msg, TOP_W / 2.0f, 218, 0.5f, g_msg_color, C2D_AlignCenter);
}

static void draw_button(rect r, const char *label, bool enabled)
{
	outlined(r, enabled ? COL_BORDER : COL_PANEL, enabled ? COL_PANEL : COL_BG, 1);
	text_in(label, r, 0.5f, enabled ? COL_WHITE : COL_DIM);
}

static void draw_keyboard(void)
{
	const game *g = &g_prog.cur;
	bool playing = g->status == GAME_PLAYING;

	for (int row = 0; row < KB_ROWS; row++) {
		const char *keys = KB_LAYOUT[row];
		for (int col = 0; keys[col]; col++) {
			rect r = key_rect(row, col);
			char k = keys[col];
			char label[8];
			u32 fill = COL_KEY;

			if (k == K_ENTER)
				snprintf(label, sizeof(label), "INVIO");
			else if (k == K_DELETE)
				snprintf(label, sizeof(label), "CANC");
			else {
				label[0] = k - 32;
				label[1] = '\0';
				fill = mark_color(game_letter_mark(g, k));
			}

			bool selected = playing && row == g_kb_row && col == g_kb_col;
			if (selected)
				outlined(r, COL_WHITE, fill, 2);
			else
				box(r, fill);
			text_in(label, r, (k == K_ENTER || k == K_DELETE) ? 0.42f : 0.6f, COL_WHITE);
		}
	}
}

static void draw_stats(void)
{
	const progress *p = &g_prog;
	char line[96];

	box((rect){ 0, 0, BOT_W, SCR_H }, COL_BG);
	text("Statistiche", BOT_W / 2.0f, 6, 0.6f, COL_WHITE, C2D_AlignCenter);

	int pct = p->played > 0 ? (p->won * 100 + p->played / 2) / p->played : 0;
	snprintf(line, sizeof(line), "Giocate: %d    Vinte: %d%%", p->played, pct);
	text(line, 12, 32, 0.5f, COL_WHITE, 0);
	snprintf(line, sizeof(line), "Serie: %d    Migliore: %d", progress_current_streak(p), p->best_streak);
	text(line, 12, 50, 0.5f, COL_WHITE, 0);
	snprintf(line, sizeof(line), "Monete ricevute: %d    Premi extra oggi: %d/%d",
	         p->coins, progress_extra_left(p), REWARD_EXTRA_COUNT);
	text(line, 12, 68, 0.45f, COL_COIN, 0);

	int max = 1;
	for (int i = 0; i < MAX_TRIES; i++)
		if (p->dist[i] > max)
			max = p->dist[i];
	for (int i = 0; i < MAX_TRIES; i++) {
		int y = 92 + i * 20;
		snprintf(line, sizeof(line), "%d", i + 1);
		text(line, 14, y, 0.5f, COL_GREY, 0);
		int w = 24 + (260 * p->dist[i]) / max;
		box((rect){ 30, y + 1, w, 16 }, p->dist[i] > 0 ? COL_CORRECT : COL_ABSENT);
		snprintf(line, sizeof(line), "%d", p->dist[i]);
		text(line, 30 + w - 4, y + 1, 0.45f, COL_WHITE, C2D_AlignRight);
	}

	text("Tocca o premi X per tornare", BOT_W / 2.0f, 220, 0.45f, COL_GREY, C2D_AlignCenter);
}

static void draw_bottom(void)
{
	if (g_show_stats) {
		draw_stats();
		return;
	}

	const game *g = &g_prog.cur;
	draw_button(BTN_HARD, g->hard ? "Y  Difficile: Sì" : "Y  Difficile: No", hard_toggle_allowed());
	draw_button(BTN_STATS, "X  Statistiche", true);
	draw_keyboard();

	if (g->status != GAME_PLAYING)
		draw_button(BTN_NEXT, "A  Nuova parola", true);
	else
		text("A tasto · B cancella · R invia · START esci", BOT_W / 2.0f, 196, 0.42f,
		     COL_GREY, C2D_AlignCenter);
}

// --- Comandi ---------------------------------------------------------------

static void move_cursor(int drow, int dcol)
{
	int row = g_kb_row + drow;
	if (row < 0 || row >= KB_ROWS)
		return;
	int len = (int)strlen(KB_LAYOUT[row]);
	int col = g_kb_col + dcol;
	if (drow != 0) {
		// Fra righe di lunghezza diversa si resta sotto la stessa zona.
		rect from = key_rect(g_kb_row, g_kb_col);
		int center = from.x + from.w / 2, best = 0, best_dist = 1 << 30;
		for (int c = 0; c < len; c++) {
			rect r = key_rect(row, c);
			int dist = abs(r.x + r.w / 2 - center);
			if (dist < best_dist) {
				best_dist = dist;
				best = c;
			}
		}
		col = best;
	}
	if (col < 0)
		col = len - 1;
	if (col >= len)
		col = 0;
	g_kb_row = row;
	g_kb_col = col;
}

static void handle_touch(int x, int y)
{
	if (g_show_stats) {
		g_show_stats = false;
		return;
	}
	if (in_rect(BTN_HARD, x, y)) {
		toggle_hard();
		return;
	}
	if (in_rect(BTN_STATS, x, y)) {
		g_show_stats = true;
		return;
	}
	if (g_prog.cur.status != GAME_PLAYING) {
		if (in_rect(BTN_NEXT, x, y))
			start_next_game();
		return;
	}
	for (int row = 0; row < KB_ROWS; row++) {
		for (int col = 0; KB_LAYOUT[row][col]; col++) {
			if (in_rect(key_rect(row, col), x, y)) {
				g_kb_row = row;
				g_kb_col = col;
				press_key(KB_LAYOUT[row][col]);
				return;
			}
		}
	}
}

// --- Avvio -----------------------------------------------------------------

static void error_screen(C3D_RenderTarget *top, C3D_RenderTarget *bottom, const char *msg)
{
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown() & KEY_START)
			break;
		C2D_TextBufClear(g_textbuf);
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TargetClear(top, COL_BG);
		C2D_SceneBegin(top);
		text("GuessTheWord", TOP_W / 2.0f, 80, 0.8f, COL_WHITE, C2D_AlignCenter);
		text(msg, TOP_W / 2.0f, 120, 0.5f, COL_ERROR, C2D_AlignCenter);
		C2D_TargetClear(bottom, COL_BG);
		C2D_SceneBegin(bottom);
		text("START: esci", BOT_W / 2.0f, 110, 0.5f, COL_GREY, C2D_AlignCenter);
		C3D_FrameEnd(0);
	}
}

int main(void)
{
	gfxInitDefault();
	romfsInit();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();

	C3D_RenderTarget *top    = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget *bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	g_textbuf = C2D_TextBufNew(4096);
	hidSetRepeatParameters(18, 6);
	srand((unsigned)svcGetSystemTick());

	if (!words_load(&g_solutions, "romfs:/parole/soluzioni.txt")
	    || !words_load(&g_guesses, "romfs:/parole/tentativi.txt")) {
		error_screen(top, bottom, "Liste di parole mancanti nella RomFS");
	} else {
		load();
		progress_set_today(&g_prog, today());
		// Una partita in corso riprende; una finita lascia il posto alla prossima.
		if (!g_prog.has_game || g_prog.cur.status != GAME_PLAYING)
			start_next_game();
		else
			save();
		g_coins = PLAYCOINS_read();

		while (aptMainLoop()) {
			hidScanInput();
			u32 down = hidKeysDown();
			u32 repeat = hidKeysDownRepeat();
			bool playing = g_prog.cur.status == GAME_PLAYING;

			if (down & KEY_START)
				break;

			if (down & KEY_TOUCH) {
				touchPosition t;
				hidTouchRead(&t);
				handle_touch(t.px, t.py);
			} else if (g_show_stats) {
				if (down & (KEY_X | KEY_B | KEY_A))
					g_show_stats = false;
			} else {
				if (down & KEY_X)
					g_show_stats = true;
				if (down & KEY_Y)
					toggle_hard();
				if (playing) {
					if (repeat & (KEY_UP | KEY_CPAD_UP))       move_cursor(-1, 0);
					if (repeat & (KEY_DOWN | KEY_CPAD_DOWN))   move_cursor(1, 0);
					if (repeat & (KEY_LEFT | KEY_CPAD_LEFT))   move_cursor(0, -1);
					if (repeat & (KEY_RIGHT | KEY_CPAD_RIGHT)) move_cursor(0, 1);
					if (down & KEY_A)
						press_key(KB_LAYOUT[g_kb_row][g_kb_col]);
					if (repeat & KEY_B)
						press_key(K_DELETE);
					if (down & KEY_R)
						press_key(K_ENTER);
				} else if (down & KEY_A) {
					start_next_game();
				}
			}

			if (g_msg_frames > 0 && --g_msg_frames == 0)
				g_msg[0] = '\0';

			C2D_TextBufClear(g_textbuf);
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			C2D_TargetClear(top, COL_BG);
			C2D_SceneBegin(top);
			draw_top();
			C2D_TargetClear(bottom, COL_BG);
			C2D_SceneBegin(bottom);
			draw_bottom();
			C3D_FrameEnd(0);
		}
	}

	words_free(&g_solutions);
	words_free(&g_guesses);
	C2D_TextBufDelete(g_textbuf);
	C2D_Fini();
	C3D_Fini();
	romfsExit();
	gfxExit();
	return 0;
}
