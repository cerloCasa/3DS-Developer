// draw.h - primitive grafiche dell'interfaccia (citro2d).
//
// Coordinate in pixel dello schermo, come nel prototipo HTML
// (prototype/ui-fase2.html): 400x240 sopra, 320x240 sotto.
#pragma once

#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>

#include "gbarom.h"

// Palette del prototipo (colori opachi: le trasparenze CSS sono gia' fuse sul blu).
#define COL_NAVY    C2D_Color32(0x16, 0x20, 0x3f, 0xff)
#define COL_NAVY2   C2D_Color32(0x0f, 0x16, 0x30, 0xff)
#define COL_PANEL   C2D_Color32(0x1d, 0x2a, 0x4d, 0xff)
#define COL_PANEL2  C2D_Color32(0x24, 0x34, 0x5e, 0xff)
#define COL_LINE    C2D_Color32(0x33, 0x46, 0x7a, 0xff)
#define COL_TEXT    C2D_Color32(0xee, 0xf2, 0xfb, 0xff)
#define COL_MUTED   C2D_Color32(0x9e, 0xad, 0xcc, 0xff)
#define COL_TEAL    C2D_Color32(0x1f, 0xa3, 0xb8, 0xff)
#define COL_GOLD    C2D_Color32(0xf6, 0xc4, 0x40, 0xff)
#define COL_BAR     C2D_Color32(0x0d, 0x14, 0x30, 0xff)
#define COL_DEEP    C2D_Color32(0x0b, 0x11, 0x26, 0xff)
#define COL_CELL    C2D_Color32(0x1b, 0x24, 0x43, 0xff)
#define COL_CELLBD  C2D_Color32(0x23, 0x2c, 0x4a, 0xff)
#define COL_CHIP    C2D_Color32(0x2c, 0x35, 0x51, 0xff)
#define COL_CHIPG   C2D_Color32(0x38, 0x39, 0x40, 0xff)
#define COL_ME      C2D_Color32(0x33, 0x36, 0x40, 0xff)
#define COL_MALE    C2D_Color32(0x5a, 0xa9, 0xff, 0xff)
#define COL_FEMALE  C2D_Color32(0xff, 0x7a, 0xa8, 0xff)
#define COL_EMPTY   C2D_Color32(0x4a, 0x52, 0x6c, 0xff)
#define COL_GREEN   C2D_Color32(0x3e, 0xcf, 0x8e, 0xff)
#define COL_RED     C2D_Color32(0xff, 0x8a, 0x8d, 0xff)

// Glifi dei pulsanti nel font di sistema.
#define GLYPH_A    "\uE000"
#define GLYPH_B    "\uE001"
#define GLYPH_X    "\uE002"
#define GLYPH_Y    "\uE003"
#define GLYPH_L    "\uE004"
#define GLYPH_R    "\uE005"
#define GLYPH_DPAD "\uE006"

typedef enum { EMBLEM_UNBOUND, EMBLEM_EMERALD, EMBLEM_FIRERED, EMBLEM_GENERIC } emblem_id;
typedef enum { ICON_TYPE18, ICON_TYPE14, ICON_TYPE11 } type_icon_size;
typedef enum { MON_ICON, MON_FRONT } mon_kind;

enum { ALIGN_LEFT = 0, ALIGN_CENTER = 1, ALIGN_RIGHT = 2 };

bool draw_init(void);
void draw_exit(void);
void draw_frame_begin(void); // svuota il buffer dei testi dinamici

// La ROM da cui leggere sprite e icone (NULL = solo segnaposto).
void draw_set_rom(const gbarom *rom);

void draw_rect(float x, float y, float w, float h, u32 color);
void draw_gradient_v(float x, float y, float w, float h, u32 top, u32 bottom);
void draw_rrect(float x, float y, float w, float h, float r, u32 color);
// Riquadro arrotondato con bordo di spessore `bw`.
void draw_panel(float x, float y, float w, float h, float r, u32 fill, u32 border, float bw);

// Testo UTF-8. `px` e' la dimensione CSS del prototipo; y e' il bordo
// superiore della riga. Se max_w > 0 il testo viene stretto in orizzontale.
float draw_text(float x, float y, float px, u32 color, int align, float max_w, const char *s);
float draw_textf(float x, float y, float px, u32 color, int align, float max_w, const char *fmt, ...)
    __attribute__((format(printf, 7, 8)));
float draw_text_width(float px, const char *s);

void draw_type_icon(float x, float y, uint8_t cfru_type, type_icon_size size);
u32 draw_type_color(uint8_t cfru_type);
// Icona da 18 px della categoria di una mossa (0 fisica, 1 speciale, 2 stato).
void draw_category_icon(float x, float y, uint8_t category);
void draw_emblem(float x, float y, emblem_id e, int size); // size: 96, 30 o 14
void draw_shiny(float x, float y, int size);                // 16 o 10
void draw_vault(float x, float y);
void draw_lock(float x, float y);

// Pokemon in un riquadro (x, y, w, h): disco con i colori dei tipi + sprite.
// `disc` = margini del disco in frazioni del riquadro (alto, lati, basso).
typedef struct { float top, side, bottom; } disc_inset;
void draw_mon(float x, float y, float w, float h, disc_inset disc, unsigned species, const uint8_t types[2],
              bool shiny, mon_kind kind, const char *name);

// Sagoma scura (specie non ancora sbloccata nel negozio).
void draw_mon_dark(float x, float y, float w, float h, unsigned species, mon_kind kind);

void draw_sprite_cache_clear(void);
