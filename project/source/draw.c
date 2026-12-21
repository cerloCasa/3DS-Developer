#include "draw.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "uisheet.h"     // generato da tex3ds (gfx/uisheet.t3s): indici delle immagini
#include "uisheet_t3x.h" // generato da bin2s: il foglio incorporato nell'eseguibile

static C2D_SpriteSheet g_sheet;
static C2D_TextBuf g_text;
static float g_line_h; // altezza di riga del font di sistema a scala 1
static const gbarom *g_rom;
static u32 g_frame;

// --- Tipi ------------------------------------------------------------------

// Numerazione CFRU -> riga della tabella sotto (-1 = tipo sconosciuto).
static int type_row(uint8_t t) {
    if (t <= 8) return t;
    if (t >= 10 && t <= 17) return t - 1;
    if (t == 23) return 17;
    return -1;
}

#define TI(n) {uisheet_type18_##n##_idx, uisheet_type14_##n##_idx, uisheet_type11_##n##_idx}
static const int TYPE_IMG[18][3] = {
    TI(normal), TI(fighting), TI(flying), TI(poison), TI(ground), TI(rock), TI(bug), TI(ghost), TI(steel),
    TI(fire), TI(water), TI(grass), TI(electric), TI(psychic), TI(ice), TI(dragon), TI(dark), TI(fairy),
};

// Colori dei tipi del prototipo (TYPE_COLORS), stesso ordine.
static const u32 TYPE_RGB[18] = {
    0x9a9a7a, 0xc0392b, 0x8aa0e8, 0x9b59b6, 0xc79a4a, 0xa8913c, 0x93b31f, 0x6c5a9c, 0x8a9bb0,
    0xe8743b, 0x3e8ee0, 0x4fae4f, 0xe0b21e, 0xe85a8a, 0x5cc4d6, 0x5b4fd8, 0x5a4a40, 0xe08ad6,
};

u32 draw_type_color(uint8_t cfru_type) {
    int r = type_row(cfru_type);
    u32 c = r < 0 ? 0x777777 : TYPE_RGB[r];
    return C2D_Color32(c >> 16, (c >> 8) & 0xff, c & 0xff, 0xff);
}

// --- Base ------------------------------------------------------------------

bool draw_init(void) {
    g_sheet = C2D_SpriteSheetLoadFromMem(uisheet_t3x, uisheet_t3x_size);
    if (!g_sheet) return false;
    g_text = C2D_TextBufNew(8192);
    C2D_Text t;
    C2D_TextParse(&t, g_text, "Ag");
    float w;
    C2D_TextGetDimensions(&t, 1.0f, 1.0f, &w, &g_line_h);
    C2D_TextBufClear(g_text);
    return true;
}

void draw_exit(void) {
    draw_sprite_cache_clear();
    if (g_text) C2D_TextBufDelete(g_text);
    if (g_sheet) C2D_SpriteSheetFree(g_sheet);
}

void draw_frame_begin(void) {
    C2D_TextBufClear(g_text);
    g_frame++;
}

void draw_set_rom(const gbarom *rom) {
    if (rom != g_rom) draw_sprite_cache_clear();
    g_rom = rom;
}

void draw_rect(float x, float y, float w, float h, u32 color) {
    C2D_DrawRectSolid(x, y, 0, w, h, color);
}

void draw_gradient_v(float x, float y, float w, float h, u32 top, u32 bottom) {
    C2D_DrawRectangle(x, y, 0, w, h, top, top, bottom, bottom);
}

void draw_rrect(float x, float y, float w, float h, float r, u32 color) {
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r < 1) {
        draw_rect(x, y, w, h, color);
        return;
    }
    draw_rect(x + r, y, w - 2 * r, h, color);
    draw_rect(x, y + r, r, h - 2 * r, color);
    draw_rect(x + w - r, y + r, r, h - 2 * r, color);
    C2D_DrawCircleSolid(x + r, y + r, 0, r, color);
    C2D_DrawCircleSolid(x + w - r, y + r, 0, r, color);
    C2D_DrawCircleSolid(x + r, y + h - r, 0, r, color);
    C2D_DrawCircleSolid(x + w - r, y + h - r, 0, r, color);
}

void draw_panel(float x, float y, float w, float h, float r, u32 fill, u32 border, float bw) {
    draw_rrect(x, y, w, h, r, border);
    draw_rrect(x + bw, y + bw, w - 2 * bw, h - 2 * bw, r > bw ? r - bw : 0, fill);
}

// --- Testo -----------------------------------------------------------------

static float px_scale(float px) { return px * 1.25f / g_line_h; }

// Il font di sistema non ha il simbolo ₽ (U+20BD): si scrive una P e la si barra,
// come in ui_draw_money. rub_copy copia il testo con le P al posto dei ₽ e ne segna i byte.
#define RUB_UTF8 "\xE2\x82\xBD"
#define RUB_MAX 8
static unsigned rub_copy(const char *s, char *out, size_t size, size_t *at) {
    unsigned n = 0;
    size_t j = 0;
    while (*s && j + 1 < size) {
        if (!strncmp(s, RUB_UTF8, 3)) {
            if (n < RUB_MAX) at[n++] = j;
            out[j++] = 'P';
            s += 3;
        } else {
            out[j++] = *s++;
        }
    }
    out[j] = '\0';
    return n;
}

static float text_width_raw(float px, const char *s) {
    C2D_Text t;
    C2D_TextParse(&t, g_text, s);
    float w, h, sc = px_scale(px);
    C2D_TextGetDimensions(&t, sc, sc, &w, &h);
    return w;
}

float draw_text_width(float px, const char *s) {
    if (!strstr(s, RUB_UTF8)) return text_width_raw(px, s);
    char buf[256];
    size_t at[RUB_MAX];
    rub_copy(s, buf, sizeof(buf), at);
    return text_width_raw(px, buf);
}

float draw_text(float x, float y, float px, u32 color, int align, float max_w, const char *s) {
    if (!s || !*s) return 0;
    if (strstr(s, RUB_UTF8)) {
        char buf[256];
        size_t at[RUB_MAX];
        unsigned n = rub_copy(s, buf, sizeof(buf), at);
        float full = text_width_raw(px, buf), w = draw_text(x, y, px, color, align, max_w, buf);
        float k = full > 0 ? w / full : 1;  // compressione orizzontale di max_w
        float x0 = align == ALIGN_CENTER ? x - w / 2 : align == ALIGN_RIGHT ? x - w : x;
        float pw = text_width_raw(px, "P") * k, lw = px * 0.12f < 1 ? 1 : px * 0.12f;
        for (unsigned i = 0; i < n; i++) {
            char c = buf[at[i]];
            buf[at[i]] = '\0';
            float px0 = x0 + text_width_raw(px, buf) * k;
            buf[at[i]] = c;
            draw_rect(px0 - pw * 0.25f, y + px * 0.62f, pw * 0.95f, lw, color);
        }
        return w;
    }
    C2D_Text t;
    if (!C2D_TextParse(&t, g_text, s)) return 0;
    float sc = px_scale(px), sx = sc, w, h;
    C2D_TextGetDimensions(&t, sc, sc, &w, &h);
    if (max_w > 0 && w > max_w) {
        sx = sc * max_w / w;
        w = max_w;
    }
    if (align == ALIGN_CENTER) x -= w / 2;
    else if (align == ALIGN_RIGHT) x -= w;
    C2D_DrawText(&t, C2D_WithColor, x, y, 0, sx, sc, color);
    return w;
}

float draw_textf(float x, float y, float px, u32 color, int align, float max_w, const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return draw_text(x, y, px, color, align, max_w, buf);
}

// --- Immagini del foglio ---------------------------------------------------

static void sheet_image(size_t idx, float x, float y, float w, float h, const C2D_ImageTint *tint) {
    C2D_Image img = C2D_SpriteSheetGetImage(g_sheet, idx);
    C2D_DrawImageAt(img, x, y, 0, tint, w / img.subtex->width, h / img.subtex->height);
}

void draw_type_icon(float x, float y, uint8_t cfru_type, type_icon_size size) {
    static const float PX[3] = {18, 14, 11};
    int r = type_row(cfru_type);
    if (r < 0) {
        C2D_DrawCircleSolid(x + PX[size] / 2, y + PX[size] / 2, 0, PX[size] / 2, draw_type_color(cfru_type));
        return;
    }
    // 11 px usa l'immagine da 11; 14 e 18 le proprie.
    sheet_image(TYPE_IMG[r][size], x, y, PX[size], PX[size], NULL);
}

void draw_emblem(float x, float y, emblem_id e, int size) {
    static const int IDX[4][3] = {
        {uisheet_emblem96_unbound_idx, uisheet_emblem30_unbound_idx, uisheet_emblem14_unbound_idx},
        {uisheet_emblem96_emerald_idx, uisheet_emblem30_emerald_idx, uisheet_emblem14_emerald_idx},
        {uisheet_emblem96_firered_idx, uisheet_emblem30_firered_idx, uisheet_emblem14_firered_idx},
        {uisheet_emblem96_generic_idx, uisheet_emblem30_generic_idx, uisheet_emblem14_generic_idx},
    };
    int s = size >= 96 ? 0 : size >= 30 ? 1 : 2;
    sheet_image(IDX[e][s], x, y, size, size, NULL);
}

void draw_shiny(float x, float y, int size) {
    sheet_image(size >= 16 ? uisheet_shiny16_idx : uisheet_shiny10_idx, x, y, size, size, NULL);
}

void draw_category_icon(float x, float y, uint8_t category) {
    static const size_t IDX[3] = {uisheet_cat18_physical_idx, uisheet_cat18_special_idx, uisheet_cat18_status_idx};
    if (category < 3) sheet_image(IDX[category], x, y, 18, 18, NULL);
}

void draw_vault(float x, float y) { sheet_image(uisheet_vault_idx, x, y, 32, 32, NULL); }
void draw_lock(float x, float y) { sheet_image(uisheet_lock_idx, x, y, 9, 9, NULL); }

// --- Sprite dalla ROM ------------------------------------------------------

#define CACHE_N 80

typedef struct {
    bool used, ok;
    uint16_t species;
    uint8_t kind, shiny;
    u32 stamp;
    C3D_Tex tex;
    Tex3DS_SubTexture sub;
} sprite_entry;

static sprite_entry g_cache[CACHE_N];

void draw_sprite_cache_clear(void) {
    for (int i = 0; i < CACHE_N; i++) {
        if (g_cache[i].used && g_cache[i].ok) C3D_TexDelete(&g_cache[i].tex);
        g_cache[i].used = false;
    }
}

// Copia un'immagine RGBA (0xRRGGBBAA, righe in ordine) in una texture RGBA8 a tile Morton.
static void upload(C3D_Tex *tex, const uint32_t *rgba, unsigned w) {
    u32 *dst = (u32 *)tex->data;
    for (unsigned y = 0; y < w; y++)
        for (unsigned x = 0; x < w; x++) {
            unsigned off = (((y >> 3) * (w >> 3) + (x >> 3)) << 6) +
                           ((x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3));
            dst[off] = rgba[y * w + x];
        }
    C3D_TexFlush(tex);
}

static const sprite_entry *sprite_get(unsigned species, mon_kind kind, bool shiny) {
    if (!g_rom) return NULL;
    if (kind == MON_ICON) shiny = false; // le icone non hanno palette cromatica
    int free_i = -1, old_i = 0;
    for (int i = 0; i < CACHE_N; i++) {
        sprite_entry *e = &g_cache[i];
        if (!e->used) {
            if (free_i < 0) free_i = i;
            continue;
        }
        if (e->species == species && e->kind == kind && e->shiny == shiny) {
            e->stamp = g_frame;
            return e->ok ? e : NULL;
        }
        if (e->stamp < g_cache[old_i].stamp || !g_cache[old_i].used) old_i = i;
    }
    int i = free_i >= 0 ? free_i : old_i;
    sprite_entry *e = &g_cache[i];
    if (e->used && e->ok) C3D_TexDelete(&e->tex);

    static uint32_t px[64 * 64];
    unsigned w = kind == MON_FRONT ? 64 : 32;
    bool ok = kind == MON_FRONT ? gbarom_front(g_rom, species, shiny, px) : gbarom_icon(g_rom, species, px);
    *e = (sprite_entry){.used = true, .species = species, .kind = kind, .shiny = shiny, .stamp = g_frame};
    if (ok && C3D_TexInit(&e->tex, w, w, GPU_RGBA8)) {
        C3D_TexSetFilter(&e->tex, GPU_NEAREST, GPU_NEAREST);
        upload(&e->tex, px, w);
        e->sub = (Tex3DS_SubTexture){(u16)w, (u16)w, 0.0f, 1.0f, 1.0f, 0.0f};
        e->ok = true;
    }
    return e->ok ? e : NULL;
}

static void disc_part(size_t idx, float x, float y, float w, float h, u32 rgb) {
    C2D_ImageTint tint;
    // 0.85 di opacita' come nel prototipo.
    C2D_PlainImageTint(&tint, (rgb & 0x00ffffff) | (0xd9u << 24), 1.0f);
    sheet_image(idx, x, y, w, h, &tint);
}

void draw_mon_dark(float x, float y, float w, float h, unsigned species, mon_kind kind) {
    const sprite_entry *sp = sprite_get(species, kind, false);
    if (!sp) {
        C2D_DrawEllipseSolid(x + w * .15f, y + h * .15f, 0, w * .7f, h * .7f, C2D_Color32(0x2a, 0x33, 0x52, 0xff));
        return;
    }
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, C2D_Color32(0, 0, 0, 0x8c), 1.0f);
    C2D_Image img = {(C3D_Tex *)&sp->tex, &sp->sub};
    C2D_DrawImageAt(img, x, y, 0, &tint, w / sp->sub.width, h / sp->sub.height);
}

void draw_mon(float x, float y, float w, float h, disc_inset disc, unsigned species, const uint8_t types[2],
              bool shiny, mon_kind kind, const char *name) {
    u32 c1 = draw_type_color(types[0]), c2 = draw_type_color(types[1]);
    const sprite_entry *sp = sprite_get(species, kind, shiny);
    if (sp) {
        float dx = x + w * disc.side, dy = y + h * disc.top;
        float dw = w * (1 - 2 * disc.side), dh = h * (1 - disc.top - disc.bottom);
        disc_part(uisheet_disc_idx, dx, dy, dw, dh, c1);
        disc_part(uisheet_disc_half_idx, dx, dy, dw, dh, c2);
        C2D_Image img = {(C3D_Tex *)&sp->tex, &sp->sub};
        C2D_DrawImageAt(img, x, y, 0, NULL, w / sp->sub.width, h / sp->sub.height);
    } else {
        // Segnaposto senza ROM: disco pieno con le iniziali.
        disc_part(uisheet_disc_idx, x, y, w, h, c1);
        disc_part(uisheet_disc_half_idx, x, y, w, h, c2);
        char ini[8] = {0};
        if (name) {
            // Prime due lettere (UTF-8: copia fino a 2 code point).
            int cps = 0, n = 0;
            for (const unsigned char *p = (const unsigned char *)name; *p && n < 7; p++) {
                if ((*p & 0xC0) != 0x80 && cps++ == 2) break;
                ini[n++] = (char)*p;
            }
        }
        float px = h * 0.34f;
        draw_text(x + w / 2, y + h / 2 - px * 0.65f, px, COL_TEXT, ALIGN_CENTER, 0, ini);
    }
    if (shiny) {
        if (w >= 64) draw_shiny(x + 4, y + 4, 16);
        else draw_shiny(x - 1, y - 1, 10);
    }
}
