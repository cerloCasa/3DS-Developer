// ui.h - stile legno e carta e controlli comuni dell'interfaccia della Pokefattoria.
//
// Tutto si disegna con le primitive di draw.h. I controlli sono "immediati": ogni
// fotogramma si disegnano e si chiede se sono stati toccati, senza oggetti da tenere.
#pragma once

#include <3ds.h>
#include <stdbool.h>
#include <stdint.h>

#include "draw.h"
#include "farmdata.h"

#define TOP_W 400
#define BOT_W 320
#define SCR_H 240
#define BAR_H 22    // barra in alto dello schermo inferiore

// Colore opaco come costante (C2D_Color32 non si puo' usare negli inizializzatori statici).
#define UI_RGB(r, g, b) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | 0xFF000000u)

// Legno e carta (palette della pagina di presentazione).
#define COL_WOOD     C2D_Color32(0x6e, 0x47, 0x26, 0xff)
#define COL_WOOD2    C2D_Color32(0x9a, 0x6a, 0x3f, 0xff)
#define COL_WOOD3    C2D_Color32(0xc9, 0x96, 0x65, 0xff)
#define COL_PAPER    C2D_Color32(0xff, 0xf8, 0xec, 0xff)
#define COL_PAPER2   C2D_Color32(0xf3, 0xe6, 0xcc, 0xff)
#define COL_INK      C2D_Color32(0x2b, 0x21, 0x18, 0xff)
#define COL_INK2     C2D_Color32(0x6b, 0x5a, 0x4a, 0xff)
#define COL_LEAF     C2D_Color32(0x3f, 0xae, 0x5a, 0xff)
#define COL_LEAF2    C2D_Color32(0x23, 0x80, 0x3d, 0xff)
#define COL_GRASS    C2D_Color32(0x8c, 0xc8, 0x5a, 0xff)
#define COL_GRASS2   C2D_Color32(0x74, 0xb4, 0x48, 0xff)
#define COL_SOIL     C2D_Color32(0xa8, 0x74, 0x44, 0xff)
#define COL_PATH     C2D_Color32(0xe0, 0xc8, 0x94, 0xff)
#define COL_BERRY    C2D_Color32(0xe2, 0x45, 0x6a, 0xff)
#define COL_SUN      C2D_Color32(0xf2, 0xb7, 0x05, 0xff)
#define COL_WATER    C2D_Color32(0x3a, 0x9b, 0xe0, 0xff)
#define COL_SKY      C2D_Color32(0x8f, 0xd3, 0xff, 0xff)
#define COL_TRACK    C2D_Color32(0xe8, 0xdc, 0xc6, 0xff)
#define COL_SHADE    C2D_Color32(0x00, 0x00, 0x00, 0x60)
#define COL_DISABLED C2D_Color32(0xb8, 0xa8, 0x94, 0xff)

// --- Ingresso --------------------------------------------------------------------

typedef struct {
    u32 down, held, up;
    bool tdown, theld, tup;  // pennino appena appoggiato, tenuto, sollevato
    int tx, ty;              // posizione attuale (o l'ultima, se sollevato)
    int tx0, ty0;            // dove e' stato appoggiato
} ui_input;
extern ui_input IN;

void ui_input_scan(void);
void ui_input_eat(void);    // dopo un cambio di schermata: nessun tasto vale fino al prossimo fotogramma
// Il pennino e' appena stato appoggiato nel rettangolo.
bool ui_tap(float x, float y, float w, float h);

// --- Disegno ---------------------------------------------------------------------

void ui_wood_bg(void);                                         // fondo di legno a tutto schermo
void ui_paper(float x, float y, float w, float h);             // foglio di carta con bordo di legno
void ui_tag(float x, float y, float w, float h, u32 fill);     // cartellino piccolo
void ui_button(float x, float y, float w, float h, const char *label, bool selected, bool enabled);
bool ui_button_tap(float x, float y, float w, float h, const char *label, bool selected, bool enabled);
void ui_badge(float x, float y, unsigned n);                   // numero in un cerchio rosso (n = 0: niente)
void ui_bubble(float x, float y);                              // fumetto "!" sopra un luogo
void ui_bar(float x, float y, float w, float h, float v, u32 color); // barra 0..1
void ui_stars(float x, float y, unsigned stars);
// Icona provvisoria di una risorsa: tassello del colore della categoria con due lettere.
void ui_res_icon(float x, float y, float size, const farmdata *fd, int res);
u32 ui_cat_color(fd_res_cat cat);
// Testo a capo dentro una larghezza; restituisce l'altezza usata.
float ui_text_wrap(float x, float y, float w, float px, u32 color, const char *text);
// Linguette in alto (pagine): restituisce quella toccata o -1.
int ui_tabs(float x, float y, float w, const char *const *labels, unsigned n, unsigned sel);
void ui_scrollbar(float x, float y, float h, unsigned top, unsigned visible, unsigned count);

// Numero con i separatori delle migliaia ("12.345").
void ui_money(char *out, size_t size, int64_t v);
// Importo seguito dal simbolo dei Pokedollari, disegnato a mano (non e' nel font di
// sistema): una P con il trattino. Restituisce la larghezza.
float ui_draw_money(float x, float y, float px, u32 color, int align, int64_t v);

// --- Liste -----------------------------------------------------------------------

typedef struct {
    int sel;     // voce scelta
    int top;     // prima voce visibile
} ui_list;

// Croce su e giu' (e sinistra e destra di una pagina); tiene sel dentro 0..count-1 e visibile.
void ui_list_keys(ui_list *l, int count, int visible);
void ui_list_fix(ui_list *l, int count, int visible);
// Voce toccata col pennino (righe alte row_h da y), -1 se nessuna.
int ui_list_touch(const ui_list *l, float x, float y, float w, float row_h, int visible, int count);

// --- Messaggi a comparsa ---------------------------------------------------------

void ui_toast(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void ui_toast_draw(void);   // in basso sullo schermo superiore

// --- Finestre: conferma e scelta --------------------------------------------------

typedef void (*ui_choice_fn)(int choice, void *ctx); // choice = -1 se annullata

// Domanda si'/no: on_done riceve 1 per si', 0 per no.
void ui_confirm(const char *text, ui_choice_fn on_done, void *ctx);
// Menu con fino a 8 voci; le voci disattivate (enabled[k] false) non si scelgono.
#define UI_MENU_MAX 8
void ui_menu(const char *title, const char *const *items, unsigned n, const bool *enabled, ui_choice_fn on_done,
             void *ctx);
bool ui_modal_active(void);
void ui_modal_input(void);  // al posto dell'input della schermata, se c'e' una finestra
void ui_modal_draw(void);   // sopra lo schermo inferiore
