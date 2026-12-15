// ui.h - primitive grafiche, liste, tastiera, dialoghi e date (citro2d).
//
// Schermo superiore 400x240, inferiore 320x240 (touch).
// Colori presi dal sito: sfondo scuro caldo, oro e arancio.
#pragma once

#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#define TOP_W 400
#define BOT_W 320
#define SCR_H 240

#define COL_BG      C2D_Color32(0x14, 0x0c, 0x07, 0xff)
#define COL_BG2     C2D_Color32(0x1e, 0x13, 0x0a, 0xff)
#define COL_PANEL   C2D_Color32(0x2a, 0x1b, 0x0f, 0xff)
#define COL_PANEL2  C2D_Color32(0x3a, 0x26, 0x15, 0xff)
#define COL_LINE    C2D_Color32(0x4a, 0x33, 0x1d, 0xff)
#define COL_TEXT    C2D_Color32(0xf6, 0xec, 0xdc, 0xff)
#define COL_MUTED   C2D_Color32(0xb3, 0x9c, 0x80, 0xff)
#define COL_GOLD    C2D_Color32(0xf2, 0xc1, 0x4e, 0xff)
#define COL_ORANGE  C2D_Color32(0xe8, 0x76, 0x2c, 0xff)
#define COL_GREEN   C2D_Color32(0x5c, 0xc8, 0x7a, 0xff)
#define COL_RED     C2D_Color32(0xff, 0x6e, 0x6a, 0xff)
#define COL_BLUE    C2D_Color32(0x6a, 0xb4, 0xff, 0xff)
#define COL_PITCH   C2D_Color32(0x1d, 0x3a, 0x22, 0xff)
#define COL_PITCH2  C2D_Color32(0x22, 0x44, 0x28, 0xff)
#define COL_SEL     C2D_Color32(0x5a, 0x3a, 0x12, 0xff)
#define COL_SHADE   C2D_Color32(0x00, 0x00, 0x00, 0xa0)

// Glifi dei pulsanti nel font di sistema.
#define G_A     "\uE000"
#define G_B     "\uE001"
#define G_X     "\uE002"
#define G_Y     "\uE003"
#define G_L     "\uE004"
#define G_R     "\uE005"
#define G_DPAD  "\uE006"
#define G_START "START"
#define G_SEL   "SELECT"

enum { AL_LEFT = 0, AL_CENTER = 1, AL_RIGHT = 2 };

bool ui_init(void);
void ui_exit(void);

// Un fotogramma: ui_frame_begin, poi ui_top / ui_bottom per scegliere lo schermo, poi ui_frame_end.
void ui_frame_begin(void);
void ui_top(void);
void ui_bottom(void);
void ui_frame_end(void);

void ui_rect(float x, float y, float w, float h, u32 c);
void ui_rrect(float x, float y, float w, float h, float r, u32 c);
void ui_panel(float x, float y, float w, float h, float r, u32 fill, u32 border);

// Testo UTF-8: `px` e' l'altezza della riga in pixel, y il bordo superiore.
// Se max_w > 0 il testo piu' largo viene stretto in orizzontale. Restituisce la larghezza.
float ui_text(float x, float y, float px, u32 c, int align, float max_w, const char *s);
float ui_textf(float x, float y, float px, u32 c, int align, float max_w, const char *fmt, ...)
    __attribute__((format(printf, 7, 8)));
float ui_text_w(float px, const char *s);

// Barra del titolo (alta 26) e riga dei comandi in fondo (alta 18), sullo schermo corrente.
void ui_header(float w, const char *titolo, const char *destra);
void ui_footer(float w, const char *comandi);
// Etichetta arrotondata (ruoli, C/VC, stato). Restituisce la larghezza.
float ui_chip(float x, float y, float px, u32 fill, u32 text, const char *s);

// --- Lista scorrevole -------------------------------------------------------

typedef struct {
    int count, sel, scroll;
    float x, y, w, h, row_h;
} ui_list;

void ui_list_setup(ui_list *l, float x, float y, float w, float h, float row_h);
void ui_list_set_count(ui_list *l, int count);
// Su e giu' (con ripetizione), L e R per pagina. Vero se la selezione e' cambiata.
bool ui_list_input(ui_list *l, u32 down);
// Indice della riga toccata, -1 se fuori.
int ui_list_touch(ui_list *l, const touchPosition *tp);
int ui_list_visible(const ui_list *l);
void ui_list_scrollbar(const ui_list *l);

// --- Input ------------------------------------------------------------------

// Tasti premuti nel fotogramma, con ripetizione per le frecce.
typedef struct {
    u32 down, held;
    bool touch;          // tocco appena iniziato
    touchPosition tp;
} ui_input;

void ui_read_input(ui_input *in);
bool ui_touch_in(const ui_input *in, float x, float y, float w, float h);

// --- Tastiera e dialoghi ----------------------------------------------------

bool ui_kb_text(const char *hint, const char *iniziale, char *out, size_t n, bool password);
bool ui_kb_number(const char *hint, int iniziale, int *out);

// Mostra un messaggio finche' non si preme A, B o si tocca lo schermo.
void ui_message(const char *titolo, const char *testo);
// A (o tocco su "Conferma") = vero, B = falso.
bool ui_confirm(const char *titolo, const char *testo);
// Un fotogramma di attesa prima di una chiamata bloccante.
void ui_busy(const char *testo);

// Barra di notifica breve in basso sullo schermo superiore.
void ui_toast(const char *testo, u32 colore);
void ui_toast_draw(void);

// --- Date -------------------------------------------------------------------

// "2026-12-18T17:30:00Z" (UTC) -> secondi nell'ora italiana, confrontabili con ui_now().
// 0 se la stringa non e' valida.
time_t ui_parse_iso(const char *s);
// Ora della console (impostata sull'ora italiana).
time_t ui_now(void);
// "ven 18 dic, 18:30"
void ui_fmt_data(time_t t, char *out, size_t n);
// "18:30"
void ui_fmt_ora(time_t t, char *out, size_t n);
// "3g 15h 58m" o "12m 30s"
void ui_fmt_durata(long secondi, char *out, size_t n);
