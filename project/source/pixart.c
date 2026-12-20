// pixart.c - vedi pixart.h.
#include "pixart.h"

#include <citro2d.h>
#include <string.h>

#include "art_map.h"   // generato da tools/grafica.py (include art.h di tex3ds)
#include "art_t3x.h"   // generato da bin2s

#define PIX_MAX_RES 256

static C2D_SpriteSheet g_art;
static int16_t g_res[PIX_MAX_RES], g_place[FD_MAX_PLACES];

bool pixart_init(void) {
    g_art = C2D_SpriteSheetLoadFromMem(art_t3x, art_t3x_size);
    if (!g_art) return false;
    // Pixel netti anche ingranditi: filtro "nearest" sulla trama dell'atlante.
    C2D_Image img = C2D_SpriteSheetGetImage(g_art, 0);
    C3D_TexSetFilter(img.tex, GPU_NEAREST, GPU_NEAREST);
    return true;
}

void pixart_exit(void) {
    if (g_art) C2D_SpriteSheetFree(g_art);
    g_art = NULL;
}

static int find(const art_entry *t, unsigned n, const char *key) {
    for (unsigned k = 0; k < n; k++)
        if (!strcmp(t[k].key, key)) return (int)t[k].idx;
    return -1;
}

void pixart_bind(const farmdata *fd) {
    for (unsigned r = 0; r < PIX_MAX_RES; r++)
        g_res[r] = r < fd->res_count ? (int16_t)find(ART_RES, sizeof(ART_RES) / sizeof(ART_RES[0]), fd->res[r].key) : -1;
    for (unsigned p = 0; p < FD_MAX_PLACES; p++)
        g_place[p] = p < fd->place_count
                         ? (int16_t)find(ART_PLACES, sizeof(ART_PLACES) / sizeof(ART_PLACES[0]), fd->places[p].key)
                         : -1;
}

static void image(int idx, float x, float y, float w, float h) {
    C2D_Image img = C2D_SpriteSheetGetImage(g_art, (size_t)idx);
    C2D_DrawImageAt(img, x, y, 0, NULL, w / img.subtex->width, h / img.subtex->height);
}

bool pixart_res(int res, float x, float y, float size) {
    if (!g_art || res < 0 || res >= PIX_MAX_RES || g_res[res] < 0) return false;
    image(g_res[res], x, y, size, size);
    return true;
}

bool pixart_place(int place, float x, float y, float size) {
    if (!g_art || place < 0 || place >= FD_MAX_PLACES || g_place[place] < 0) return false;
    image(g_place[place], x, y, size, size);
    return true;
}

void pixart_weather(int weather, float x, float y) {
    unsigned n = sizeof(ART_WEATHER) / sizeof(ART_WEATHER[0]);
    if (!g_art || weather < 0 || (unsigned)weather >= n) return;
    image((int)ART_WEATHER[weather], x, y, 12, 12);
}
