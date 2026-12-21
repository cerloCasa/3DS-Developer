// home.c - mappa della fattoria (schermo superiore) e menu a griglia della home.
//
// La mappa e' fissa: i luoghi stanno su una griglia di 5 colonne, prima i campi, poi i
// laboratori, poi i servizi, nell'ordine di luoghi.tsv. Se non entra nello schermo
// scorre in verticale seguendo il cursore. La luce cambia con l'ora: alba, giorno,
// tramonto e notte. Con il 3D acceso edifici, lavoratori e fumetti si staccano un po'
// dal terreno (parallasse fra i due occhi); nomi e intestazioni restano piatti.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "audio.h"
#include "story.h"
#include "lang.h"
#include "pixart.h"

#define MAP_COLS 5
#define TILE_W 70
#define TILE_H 46
#define GAP_X 8
#define GAP_Y 18        // spazio sotto ogni luogo per il nome
#define HEAD_H 16       // titolo di ogni gruppo
#define MAP_TOP 22      // sotto l'intestazione dello schermo superiore
#define MAP_X0 ((TOP_W - (MAP_COLS * TILE_W + (MAP_COLS - 1) * GAP_X)) / 2)

static struct {
    bool ready;
    float x[FD_MAX_PLACES], y[FD_MAX_PLACES];
    float head_y[3];
    float h;            // altezza della mappa
    float scroll;       // scorrimento attuale (si avvicina a quello voluto)
} M;

static void layout(void) {
    if (M.ready) return;
    float y = 4;
    for (int kind = 0; kind < 3; kind++) {
        M.head_y[kind] = y;
        y += HEAD_H;
        unsigned col = 0;
        for (unsigned p = 0; p < A.fd.place_count && p < FD_MAX_PLACES; p++) {
            if ((int)A.fd.places[p].kind != kind) continue;
            M.x[p] = MAP_X0 + col * (TILE_W + GAP_X);
            M.y[p] = y;
            if (++col == MAP_COLS) {
                col = 0;
                y += TILE_H + GAP_Y;
            }
        }
        if (col) y += TILE_H + GAP_Y;
        y += 4;
    }
    M.h = y;
    M.ready = true;
}

// Spostamento orizzontale degli oggetti sollevati per l'occhio che si sta disegnando.
static float g_eye;
static bool g_eye_main = true; // solo il primo occhio fa avanzare lo scorrimento

void map_set_eye(float shift, bool main_pass) {
    g_eye = shift;
    g_eye_main = main_pass;
}

// --- Cursore -------------------------------------------------------------------------

void map_move_cursor(int dx, int dy) {
    layout();
    int cur = A.place;
    float cx = M.x[cur] + TILE_W / 2, cy = M.y[cur] + TILE_H / 2;
    int best = -1;
    float best_score = 1e9f;
    for (unsigned p = 0; p < A.fd.place_count && p < FD_MAX_PLACES; p++) {
        if ((int)p == cur) continue;
        float ex = M.x[p] + TILE_W / 2 - cx, ey = M.y[p] + TILE_H / 2 - cy;
        float along = ex * dx + ey * dy;                  // nella direzione voluta
        float across = fabsf(dx ? ey : ex);               // di lato
        if (along <= 1) continue;
        float score = along + across * 2.5f;
        if (score < best_score) best_score = score, best = (int)p;
    }
    if (best >= 0) A.place = best;
}

// --- Disegno -------------------------------------------------------------------------

// Deposito: barretta in basso, piu' piena quanto piu' e' pieno.
static void draw_fill(float x, float y, int p, const farm_place *fp) {
    if (A.fd.places[p].kind == PLACE_SERVICE) return; // i servizi non hanno deposito
    unsigned cap = farm_capacity(&A.f, &A.fd, p);
    if (!cap) return;
    float fill = (float)farm_stock_total(&fp->deposit) / (float)cap;
    if (fill > 1) fill = 1;
    draw_rect(x + 6, y + TILE_H - 6, TILE_W - 12, 3, C2D_Color32(0x5a, 0x3a, 0x20, 0xff));
    draw_rect(x + 6, y + TILE_H - 6, (TILE_W - 12) * fill, 3, fill >= 1 ? COL_BERRY : COL_SUN);
}

static void draw_field(float x, float y, int p, const farm_place *fp) {
    if (pixart_place(p, x + TILE_W / 2 - 18 + g_eye, y + 1, 36)) {
        draw_fill(x, y, p, fp);
        return;
    }
    draw_rrect(x, y, TILE_W, TILE_H, 6, COL_SOIL);
    u32 crop = fp->choice >= 0 ? ui_cat_color(A.fd.res[fp->choice].cat) : COL_LEAF;
    if (A.fd.places[p].greenhouse) {
        draw_panel(x + 3, y + 3, TILE_W - 6, TILE_H - 6, 5, C2D_Color32(0xd8, 0xf0, 0xf4, 0xff), COL_PAPER, 1);
        crop = COL_LEAF;
    }
    // File di piante: piu' piene quanto piu' e' pieno il deposito.
    unsigned cap = farm_capacity(&A.f, &A.fd, p);
    float fill = cap ? (float)farm_stock_total(&fp->deposit) / (float)cap : 0;
    for (int r = 0; r < 4; r++) {
        float ry = y + 7 + r * 9.5f;
        draw_rect(x + 6, ry + 3, TILE_W - 12, 2, C2D_Color32(0x7a, 0x50, 0x2c, 0xff));
        int plants = 2 + (int)(fill * 5);
        for (int k = 0; k < plants; k++) draw_rrect(x + 8 + k * 8.5f, ry, 6, 6, 3, crop);
    }
}

static void draw_building(float x, float y, int p, u32 roof, const farm_place *fp) {
    if (pixart_place(p, x + TILE_W / 2 - 18 + g_eye, y + 1, 36)) {
        if (fp->broken) {
            // Guasto: fumo grigio sopra il tetto.
            for (int k = 0; k < 3; k++)
                draw_rrect(x + TILE_W / 2 + 6 + k * 4 + g_eye * 1.3f, y + 2 - k * 3, 7, 6, 3, C2D_Color32(0x50, 0x50, 0x58, 0xd0));
        }
        draw_fill(x, y, p, fp);
        return;
    }
    draw_rect(x + 6, y + 16, TILE_W - 12, TILE_H - 16, COL_PAPER2);
    draw_rect(x + 6, y + 16, TILE_W - 12, 2, COL_WOOD2);
    draw_rrect(x + 2, y + 4, TILE_W - 4, 15, 4, roof);
    draw_rect(x + TILE_W / 2 - 6, y + TILE_H - 16, 12, 16, COL_WOOD);
    draw_rect(x + 12, y + 24, 10, 8, COL_SKY);
    draw_rect(x + TILE_W - 22, y + 24, 10, 8, COL_SKY);
    if (fp->broken) {
        draw_rect(x + 10, y + 20, TILE_W - 20, 3, COL_INK);
        draw_rect(x + 14, y + 30, TILE_W - 28, 3, COL_INK);
    }
}

// Stato sul luogo: pallino del colore dello stato e il tempo del prossimo evento (campi:
// deposito pieno; laboratori: partita pronta), o la parola se e' fermo.
static void draw_status_pill(float x, float y, int p) {
    const place_info *pi = place_info_of(p);
    if (pi->state == PST_SERVICE || pi->state == PST_NOT_OWNED) return;
    char buf[24];
    if (pi->state == PST_WORKING) {
        int32_t m = A.fd.places[p].kind == PLACE_FIELD ? pi->full_min : pi->next_min;
        fmt_eta(buf, sizeof(buf), m < 0 ? PLACE_INFO_HORIZON : m);
    } else {
        snprintf(buf, sizeof(buf), "%s", place_state_name(pi->state));
    }
    float tw = draw_text_width(9, buf);
    if (tw > TILE_W - 20) tw = TILE_W - 20;
    float w = tw + 14, px = x + TILE_W - w - 2 + g_eye, py = y + TILE_H - 19;
    draw_rrect(px, py, w, 11, 5.5f, C2D_Color32(0x2b, 0x21, 0x18, 0xc0));
    draw_rrect(px + 3, py + 3, 5, 5, 2.5f, place_state_color(pi->state));
    draw_text(px + 10, py, 9, COL_PAPER, ALIGN_LEFT, TILE_W - 20, buf);
}

static void draw_place(int p, float x, float y, bool cursor) {
    const farm_place *fp = &A.f.places[p];
    const fd_place *d = &A.fd.places[p];
    // Cursore: cornice gialla sotto il luogo (disegnata dopo, coprirebbe il disegno).
    if (cursor) draw_rrect(x - 3, y - 3, TILE_W + 6, TILE_H + 6, 8, COL_SUN);
    if (fp->owned) {
        // Terreno: verde per i campi, sentiero per gli edifici.
        draw_rrect(x, y, TILE_W, TILE_H, 6, d->kind == PLACE_FIELD ? COL_GRASS2 : COL_PATH);
        if (d->kind == PLACE_FIELD) draw_field(x, y, p, fp);
        else draw_building(x, y, p, d->kind == PLACE_LAB ? COL_BERRY : COL_WATER, fp);
        // Lavoratori: un pallino per ciascuno (sollevati come gli edifici).
        float ex = x + g_eye * 1.5f;
        unsigned w = farm_place_workers(&A.f, p);
        for (unsigned k = 0; k < w && k < 6; k++) draw_panel(ex + 4 + k * 8, y + 2, 7, 7, 3.5f, COL_SUN, COL_INK, 1);
        draw_status_pill(x, y, p);
        if (fp->level > 1) {
            char lv[8];
            snprintf(lv, sizeof(lv), "%u", fp->level);
            draw_panel(ex + TILE_W - 15, y + 2, 13, 13, 6.5f, COL_PAPER, COL_WOOD, 1);
            draw_text(ex + TILE_W - 8.5f, y + 2, 10, COL_INK, ALIGN_CENTER, 0, lv);
        }
    } else {
        // Terreno in vendita: erba con un cartello.
        draw_rrect(x, y, TILE_W, TILE_H, 6, COL_GRASS2);
        draw_rect(x + TILE_W / 2 - 1, y + 22, 3, 18, COL_WOOD);
        ui_tag(x + 8, y + 8, TILE_W - 16, 18, COL_PAPER);
        draw_text(x + TILE_W / 2, y + 10, 10, COL_INK, ALIGN_CENTER, TILE_W - 20, T("map.for_sale"));
    }
    // Nome sotto.
    draw_text(x + TILE_W / 2, y + TILE_H + 1, 10, cursor ? COL_INK : COL_LEAF2, ALIGN_CENTER, TILE_W + GAP_X - 2,
              place_name(p));
    if (fp->owned && place_needs_attention(p)) ui_bubble(x + TILE_W - 6 + g_eye * 2, y + 2);
}

// Luce dell'ora: notte blu, alba e tramonto arancio.
static void draw_daylight(void) {
    int h = A.date.hour;
    u32 tint = 0;
    if (h < 5 || h >= 21) tint = C2D_Color32(0x10, 0x18, 0x50, 0x78);
    else if (h < 7) tint = C2D_Color32(0xff, 0x9a, 0x50, 0x30);
    else if (h >= 18 && h < 21) tint = C2D_Color32(0xff, 0x70, 0x30, h >= 20 ? 0x50 : 0x30);
    if (tint) draw_rect(0, MAP_TOP, TOP_W, SCR_H - MAP_TOP, tint);
}

void map_draw(bool cursor, int highlight) {
    layout();
    // Scorrimento: il cursore (o il luogo evidenziato) resta visibile.
    int focus = highlight >= 0 ? highlight : A.place;
    float view_h = SCR_H - MAP_TOP;
    float want = M.scroll;
    if (M.h <= view_h) want = 0;
    else {
        float fy = M.y[focus];
        if (fy - 26 < want) want = fy - 26;
        if (fy + TILE_H + GAP_Y + 8 > want + view_h) want = fy + TILE_H + GAP_Y + 8 - view_h;
        if (want < 0) want = 0;
        if (want > M.h - view_h) want = M.h - view_h;
    }
    if (g_eye_main) {
        M.scroll += (want - M.scroll) * 0.35f;
        if (fabsf(want - M.scroll) < 0.5f) M.scroll = want;
    }

    draw_rect(0, 0, TOP_W, SCR_H, COL_GRASS);
    float oy = MAP_TOP - M.scroll;
    // Sentieri fra i gruppi.
    for (int k = 0; k < 3; k++) {
        float y = oy + M.head_y[k];
        draw_rect(0, y + 2, TOP_W, 11, COL_PATH);
        static const char *const HEADS[3] = {"map.fields", "map.labs", "map.services"};
        draw_text(8, y + 1, 10, COL_WOOD, ALIGN_LEFT, 0, T(HEADS[k]));
    }
    for (unsigned p = 0; p < A.fd.place_count && p < FD_MAX_PLACES; p++) {
        float y = oy + M.y[p];
        if (y > SCR_H || y + TILE_H + GAP_Y < MAP_TOP) continue;
        draw_place((int)p, M.x[p], y, (cursor && (int)p == A.place) || (int)p == highlight);
    }
    draw_daylight();

    // Intestazione: nome della fattoria, titolo e data.
    draw_gradient_v(0, 0, TOP_W, MAP_TOP, COL_WOOD2, COL_WOOD);
    char buf[96];
    const char *name = A.f.story.name[0] ? A.f.story.name : T("app.title");
    const char *title = story_title_name(&A.f, &A.fd, app_lang());
    if (title) snprintf(buf, sizeof(buf), "%s · %s", name, title);
    else snprintf(buf, sizeof(buf), "%s", name);
    draw_text(8, 4, 12, COL_PAPER, ALIGN_LEFT, 250, buf);
    char key[16];
    snprintf(key, sizeof(key), "wday.%d", A.date.wday);
    snprintf(buf, sizeof(buf), "%s %d/%d", T(key), A.date.day, A.date.month);
    draw_text(TOP_W - 8, 4, 12, COL_PAPER, ALIGN_RIGHT, 0, buf);
    if (M.h > SCR_H - MAP_TOP) ui_scrollbar(TOP_W - 5, MAP_TOP + 2, SCR_H - MAP_TOP - 4, (unsigned)M.scroll, (unsigned)view_h, (unsigned)M.h);
}

int map_mini(float x, float y, float w, float h) {
    layout();
    float sx = w / (float)TOP_W, sy = h / M.h;
    float s = sx < sy ? sx : sy;
    float ox = x + (w - TOP_W * s) / 2;
    draw_rrect(x, y, w, h, 6, COL_GRASS);
    int hit = -1;
    for (unsigned p = 0; p < A.fd.place_count && p < FD_MAX_PLACES; p++) {
        const farm_place *fp = &A.f.places[p];
        const fd_place *d = &A.fd.places[p];
        float px = ox + M.x[p] * s, py = y + M.y[p] * s, pw = TILE_W * s, ph = (TILE_H + GAP_Y) * s - 2;
        u32 c = !fp->owned ? COL_GRASS2 : d->kind == PLACE_FIELD ? COL_SOIL : d->kind == PLACE_LAB ? COL_BERRY : COL_WATER;
        bool sel = (int)p == A.place;
        draw_panel(px, py, pw, ph, 3, c, sel ? COL_SUN : COL_WOOD, sel ? 2 : 1);
        draw_text(px + pw / 2, py + ph / 2 - 6, 9, fp->owned ? COL_PAPER : COL_LEAF2, ALIGN_CENTER, pw - 2, place_name((int)p));
        if (fp->owned && place_needs_attention((int)p)) ui_bubble(px + pw - 4, py + 6);
        if (ui_tap(px, py, pw, ph)) hit = (int)p;
    }
    return hit;
}

// --- Home -----------------------------------------------------------------------------

typedef struct {
    const char *key;
    screen_id scr;      // SCR_HOME = non ancora pronta (fase 8, blocco 4)
    u32 color;
} home_button;

static const home_button BUTTONS[8] = {
    {"home.farm", SCR_FARM, UI_RGB(0x3f, 0xae, 0x5a)},
    {"home.store", SCR_STORE, UI_RGB(0xc9, 0x96, 0x65)},
    {"home.market", SCR_MARKET, UI_RGB(0xf2, 0xb7, 0x05)},
    {"home.orders", SCR_ORDERS, UI_RGB(0xe2, 0x45, 0x6a)},
    {"home.agency", SCR_AGENCY, UI_RGB(0x8a, 0x6a, 0xd0)},
    {"home.bank", SCR_BANK, UI_RGB(0x3a, 0x9b, 0xe0)},
    {"home.diary", SCR_DIARY, UI_RGB(0x6e, 0x47, 0x26)},
    {"home.mail", SCR_MAIL, UI_RGB(0xff, 0xcf, 0x3f)},
};

#define GRID_X 8
#define GRID_Y (BAR_H + 8)
#define CELL_W 74
#define CELL_H 82
#define CELL_GAP 4

static unsigned button_badge(unsigned k) {
    switch (BUTTONS[k].scr) {
    case SCR_FARM: return badge_farm();
    case SCR_ORDERS: return badge_orders();
    case SCR_MAIL: return badge_mail();
    default: return 0;
    }
}

static void open_button(unsigned k) {
    if (BUTTONS[k].scr == SCR_HOME) {
        ui_toast("%s", T("home.soon"));
        return;
    }
    app_go(BUTTONS[k].scr);
}

static unsigned g_home_sel;

void app_collect_all(void) {
    uint32_t n = farm_collect_all(&A.f);
    if (n) {
        audio_play(SFX_COLLECT);
        ui_toast(T("home.collected"), (unsigned)n);
        app_changed(false);
    } else {
        ui_toast("%s", T("home.nothing"));
    }
}

void home_input(void) {
    if (IN.down & KEY_UP) map_move_cursor(0, -1);
    if (IN.down & KEY_DOWN) map_move_cursor(0, 1);
    if (IN.down & KEY_LEFT) map_move_cursor(-1, 0);
    if (IN.down & KEY_RIGHT) map_move_cursor(1, 0);
    if (IN.down & KEY_A) {
        A.page = 0;
        app_go(SCR_PLACE);
        return;
    }
    if (IN.down & KEY_X) app_collect_all();
    // L e R scelgono un pulsante del menu, Y lo apre (A resta per la mappa).
    if (IN.down & KEY_R) g_home_sel = (g_home_sel + 1) % 8;
    if (IN.down & KEY_L) g_home_sel = (g_home_sel + 7) % 8;
    if (IN.down & KEY_Y) open_button(g_home_sel);
    for (unsigned k = 0; k < 8; k++) {
        float x = GRID_X + (k % 4) * (CELL_W + CELL_GAP), y = GRID_Y + (k / 4) * (CELL_H + CELL_GAP);
        if (ui_tap(x, y, CELL_W, CELL_H)) {
            g_home_sel = k;
            open_button(k);
            return;
        }
    }
}

void home_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    for (unsigned k = 0; k < 8; k++) {
        float x = GRID_X + (k % 4) * (CELL_W + CELL_GAP), y = GRID_Y + (k / 4) * (CELL_H + CELL_GAP);
        bool sel = k == g_home_sel, ready = BUTTONS[k].scr != SCR_HOME;
        draw_rrect(x + 2, y + 3, CELL_W, CELL_H, 10, COL_SHADE);
        draw_panel(x, y, CELL_W, CELL_H, 10, ready ? COL_PAPER : COL_PAPER2, sel ? COL_SUN : COL_WOOD2, sel ? 3 : 2);
        // Icona: tondo del colore della sezione con l'iniziale.
        draw_panel(x + CELL_W / 2 - 20, y + 10, 40, 40, 20, ready ? BUTTONS[k].color : COL_DISABLED, COL_WOOD, 2);
        const char *label = T(BUTTONS[k].key);
        char initial[5] = {0};
        unsigned len = (unsigned char)label[0] >= 0xC0 ? ((unsigned char)label[0] >= 0xE0 ? 3 : 2) : 1;
        memcpy(initial, label, len);
        draw_text(x + CELL_W / 2, y + 17, 18, COL_PAPER, ALIGN_CENTER, 0, initial);
        draw_text(x + CELL_W / 2, y + 56, 11, ready ? COL_INK : COL_INK2, ALIGN_CENTER, CELL_W - 6, label);
        ui_badge(x + CELL_W - 8, y + 8, button_badge(k));
    }
    char buf[96];
    snprintf(buf, sizeof(buf), "%s", T("home.help"));
    draw_text(BOT_W / 2, SCR_H - 34, 10, COL_PAPER, ALIGN_CENTER, BOT_W - 12, buf);
    // Fine giornata: anche dalla home, col pennino.
    if (ui_button_tap(BOT_W / 2 - 70, SCR_H - 20, 140, 18, T("farm.endday"), false, true)) farm_endday_ask();
}
