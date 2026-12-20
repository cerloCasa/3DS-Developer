// ui.c - stile legno e carta e controlli comuni (vedi ui.h).
#include "ui.h"

#include "pixart.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "lang.h"

ui_input IN;

// Con una finestra aperta solo la finestra sente il pennino.
static bool g_modal_scope;

// --- Ingresso --------------------------------------------------------------------

void ui_input_scan(void) {
    hidScanInput();
    IN.down = hidKeysDown();
    IN.held = hidKeysHeld();
    IN.up = hidKeysUp();
    IN.tdown = (IN.down & KEY_TOUCH) != 0;
    IN.theld = (IN.held & KEY_TOUCH) != 0;
    IN.tup = (IN.up & KEY_TOUCH) != 0;
    if (IN.theld || IN.tdown) {
        touchPosition tp;
        hidTouchRead(&tp);
        IN.tx = tp.px;
        IN.ty = tp.py;
        if (IN.tdown) IN.tx0 = IN.tx, IN.ty0 = IN.ty;
    }
}

void ui_input_eat(void) {
    IN.down = IN.up = 0;
    IN.tdown = IN.tup = false;
}

bool ui_tap(float x, float y, float w, float h) {
    if (ui_modal_active() && !g_modal_scope) return false;
    return IN.tdown && IN.tx >= x && IN.tx < x + w && IN.ty >= y && IN.ty < y + h;
}

// --- Disegno ---------------------------------------------------------------------

void ui_wood_bg(void) {
    draw_rect(0, 0, TOP_W, SCR_H, COL_WOOD);
    // Venature delle assi: righe un po' piu' chiare ogni 30 px.
    for (int y = 0; y < SCR_H; y += 30) draw_rect(0, (float)y, TOP_W, 2, COL_WOOD2);
}

void ui_paper(float x, float y, float w, float h) {
    draw_rrect(x + 2, y + 3, w, h, 8, COL_SHADE);
    draw_panel(x, y, w, h, 8, COL_PAPER, COL_WOOD2, 2);
}

void ui_tag(float x, float y, float w, float h, u32 fill) { draw_panel(x, y, w, h, 5, fill, COL_WOOD, 1); }

void ui_button(float x, float y, float w, float h, const char *label, bool selected, bool enabled) {
    u32 fill = !enabled ? COL_DISABLED : selected ? COL_SUN : COL_WOOD3;
    draw_rrect(x + 1, y + 2, w, h, 7, COL_SHADE);
    draw_panel(x, y, w, h, 7, fill, selected ? COL_WOOD : COL_WOOD2, selected ? 2 : 1);
    float px = h >= 28 ? 13 : 11;
    draw_text(x + w / 2, y + (h - px * 1.25f) / 2, px, enabled ? COL_INK : COL_INK2, ALIGN_CENTER, w - 8, label);
}

bool ui_button_tap(float x, float y, float w, float h, const char *label, bool selected, bool enabled) {
    ui_button(x, y, w, h, label, selected, enabled);
    return enabled && ui_tap(x, y, w, h);
}

void ui_badge(float x, float y, unsigned n) {
    if (!n) return;
    char buf[8];
    snprintf(buf, sizeof(buf), n > 99 ? "99+" : "%u", n);
    float w = draw_text_width(10, buf) + 8;
    if (w < 16) w = 16;
    draw_panel(x - w / 2, y - 8, w, 16, 8, COL_BERRY, COL_PAPER, 1);
    draw_text(x, y - 7, 10, COL_PAPER, ALIGN_CENTER, 0, buf);
}

void ui_bubble(float x, float y) {
    draw_panel(x - 8, y - 18, 16, 15, 5, COL_PAPER, COL_INK, 1);
    draw_rect(x - 2, y - 4, 4, 4, COL_PAPER);
    draw_text(x, y - 18, 11, COL_BERRY, ALIGN_CENTER, 0, "!");
}

void ui_bar(float x, float y, float w, float h, float v, u32 color) {
    if (v < 0) v = 0;
    if (v > 1) v = 1;
    draw_rrect(x, y, w, h, h / 2, COL_TRACK);
    if (v > 0.01f) draw_rrect(x, y, w * v < h ? h : w * v, h, h / 2, color);
}

void ui_stars(float x, float y, unsigned stars) {
    // Tre pallini (il font di sistema non ha sempre la stella).
    for (unsigned k = 0; k < 3; k++) draw_panel(x + k * 9, y + 2, 7, 7, 3.5f, k < stars ? COL_SUN : COL_TRACK, COL_WOOD, 1);
}

u32 ui_cat_color(fd_res_cat cat) {
    switch (cat) {
    case RES_RAW: return COL_LEAF;
    case RES_PRODUCT: return COL_WOOD3;
    case RES_FOOD: return COL_BERRY;
    case RES_TOOL: return C2D_Color32(0x8a, 0x9b, 0xb0, 0xff);
    case RES_CONSUMABLE: return COL_WATER;
    case RES_POKEMON: return COL_SUN;
    default: return C2D_Color32(0xb0, 0x8a, 0xd0, 0xff);
    }
}

void ui_res_icon(float x, float y, float size, const farmdata *fd, int res) {
    if (res < 0 || (unsigned)res >= fd->res_count) {
        draw_rrect(x, y, size, size, size / 5, COL_DISABLED);
        return;
    }
    if (pixart_res(res, x, y, size)) return;
    const fd_res *r = &fd->res[res];
    draw_panel(x, y, size, size, size / 5, ui_cat_color(r->cat), COL_WOOD, 1);
    // Prime due lettere del nome (anche accentate: si copia il primo carattere UTF-8 intero).
    const char *name = r->name[lang_current()];
    char ab[8] = {0};
    unsigned n = 0, chars = 0;
    for (const char *p = name; *p && chars < 2 && n < sizeof(ab) - 1; chars++) {
        if (*p == ' ') break;
        unsigned len = (unsigned char)*p >= 0xF0 ? 4 : (unsigned char)*p >= 0xE0 ? 3 : (unsigned char)*p >= 0xC0 ? 2 : 1;
        if (n + len >= sizeof(ab)) break;
        memcpy(ab + n, p, len);
        n += len;
        p += len;
    }
    float px = size * 0.45f;
    draw_text(x + size / 2, y + (size - px * 1.25f) / 2, px, COL_INK, ALIGN_CENTER, size - 2, ab);
}

float ui_text_wrap(float x, float y, float w, float px, u32 color, const char *text) {
    char line[256];
    float lh = px * 1.3f, h = 0;
    const char *p = text;
    while (*p) {
        // Prende parole finche' la riga entra.
        size_t n = 0, last_space = 0;
        const char *q = p;
        while (*q && *q != '\n' && n < sizeof(line) - 1) {
            line[n] = *q;
            line[n + 1] = '\0';
            if (*q == ' ') last_space = n;
            if (draw_text_width(px, line) > w && last_space) {
                n = last_space;
                q = p + last_space + 1;
                break;
            }
            n++;
            q++;
        }
        line[n] = '\0';
        draw_text(x, y + h, px, color, ALIGN_LEFT, w, line);
        h += lh;
        if (*q == '\n') q++;
        if (q == p) break;
        p = q;
    }
    return h;
}

int ui_tabs(float x, float y, float w, const char *const *labels, unsigned n, unsigned sel) {
    float tw = w / (float)n;
    int hit = -1;
    for (unsigned k = 0; k < n; k++) {
        float tx = x + tw * k;
        bool on = k == sel;
        draw_panel(tx + 1, y + (on ? 0 : 2), tw - 2, on ? 22 : 20, 6, on ? COL_PAPER : COL_WOOD3, COL_WOOD, 1);
        draw_text(tx + tw / 2, y + 4, 11, on ? COL_INK : COL_INK2, ALIGN_CENTER, tw - 6, labels[k]);
        if (ui_tap(tx, y, tw, 22)) hit = (int)k;
    }
    return hit;
}

void ui_scrollbar(float x, float y, float h, unsigned top, unsigned visible, unsigned count) {
    if (count <= visible) return;
    draw_rrect(x, y, 4, h, 2, COL_TRACK);
    float th = h * visible / count, ty = y + (h - th) * top / (count - visible);
    draw_rrect(x, ty, 4, th, 2, COL_WOOD2);
}

void ui_money(char *out, size_t size, int64_t v) {
    char digits[32];
    bool neg = v < 0;
    snprintf(digits, sizeof(digits), "%lld", (long long)(neg ? -v : v));
    size_t len = strlen(digits), o = 0;
    if (neg && o + 1 < size) out[o++] = '-';
    for (size_t i = 0; i < len && o + 1 < size; i++) {
        if (i && (len - i) % 3 == 0 && o + 1 < size) out[o++] = lang_current() == LANG_IT ? '.' : ',';
        if (o + 1 < size) out[o++] = digits[i];
    }
    out[o] = '\0';
}

float ui_draw_money(float x, float y, float px, u32 color, int align, int64_t v) {
    char num[32];
    ui_money(num, sizeof(num), v);
    float nw = draw_text_width(px, num), pw = draw_text_width(px, "P"), gap = px * 0.25f, w = nw + gap + pw;
    if (align == ALIGN_CENTER) x -= w / 2;
    else if (align == ALIGN_RIGHT) x -= w;
    draw_text(x, y, px, color, ALIGN_LEFT, 0, num);
    float px0 = x + nw + gap;
    draw_text(px0, y, px, color, ALIGN_LEFT, 0, "P");
    float lw = px * 0.12f < 1 ? 1 : px * 0.12f;
    draw_rect(px0 - pw * 0.25f, y + px * 0.62f, pw * 0.95f, lw, color);
    return w;
}

// --- Liste -----------------------------------------------------------------------

void ui_list_fix(ui_list *l, int count, int visible) {
    if (l->sel >= count) l->sel = count - 1;
    if (l->sel < 0) l->sel = 0;
    if (l->sel < l->top) l->top = l->sel;
    if (l->sel >= l->top + visible) l->top = l->sel - visible + 1;
    if (l->top > count - visible) l->top = count - visible;
    if (l->top < 0) l->top = 0;
}

void ui_list_keys(ui_list *l, int count, int visible) {
    if (count <= 0) {
        l->sel = l->top = 0;
        return;
    }
    u32 k = IN.down;
    if (k & KEY_DOWN) l->sel = l->sel + 1 < count ? l->sel + 1 : 0;
    if (k & KEY_UP) l->sel = l->sel > 0 ? l->sel - 1 : count - 1;
    if (k & KEY_RIGHT) l->sel += visible;
    if (k & KEY_LEFT) l->sel -= visible;
    ui_list_fix(l, count, visible);
}

int ui_list_touch(const ui_list *l, float x, float y, float w, float row_h, int visible, int count) {
    if (!IN.tdown || IN.tx < x || IN.tx >= x + w || IN.ty < y) return -1;
    int row = (int)((IN.ty - y) / row_h);
    if (row >= visible) return -1;
    int i = l->top + row;
    return i < count ? i : -1;
}

// --- Messaggi a comparsa ---------------------------------------------------------

#define TOASTS 4
static struct {
    char text[TOASTS][128];
    unsigned n;
    u64 until;  // fine di quello in testa
} g_toast;

void ui_toast(const char *fmt, ...) {
    if (g_toast.n == TOASTS) {
        memmove(g_toast.text[0], g_toast.text[1], sizeof(g_toast.text[0]) * (TOASTS - 1));
        g_toast.n--;
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_toast.text[g_toast.n], sizeof(g_toast.text[0]), fmt, ap);
    va_end(ap);
    if (!g_toast.n) g_toast.until = osGetTime() + 3000;
    g_toast.n++;
}

void ui_toast_draw(void) {
    if (!g_toast.n) return;
    u64 now = osGetTime();
    if (now >= g_toast.until) {
        memmove(g_toast.text[0], g_toast.text[1], sizeof(g_toast.text[0]) * (TOASTS - 1));
        g_toast.n--;
        g_toast.until = now + 3000;
        if (!g_toast.n) return;
    }
    draw_rrect(22, SCR_H - 30, TOP_W - 40, 24, 12, COL_SHADE);
    draw_panel(20, SCR_H - 32, TOP_W - 40, 24, 12, COL_INK, COL_WOOD3, 1);
    draw_text(TOP_W / 2, SCR_H - 28, 12, COL_PAPER, ALIGN_CENTER, TOP_W - 64, g_toast.text[0]);
    if (g_toast.n > 1) ui_badge(TOP_W - 24, SCR_H - 32, g_toast.n - 1);
}

// --- Finestre --------------------------------------------------------------------

static struct {
    bool on, confirm;
    char title[200];
    char items[UI_MENU_MAX][64];
    bool enabled[UI_MENU_MAX];
    unsigned n;
    int sel;
    ui_choice_fn fn;
    void *ctx;
} g_modal;

bool ui_modal_active(void) { return g_modal.on; }

static void modal_close(int choice) {
    g_modal.on = false;
    ui_input_eat();
    if (g_modal.fn) g_modal.fn(choice, g_modal.ctx);
}

void ui_confirm(const char *text, ui_choice_fn on_done, void *ctx) {
    memset(&g_modal, 0, sizeof(g_modal));
    g_modal.on = g_modal.confirm = true;
    snprintf(g_modal.title, sizeof(g_modal.title), "%s", text);
    snprintf(g_modal.items[0], sizeof(g_modal.items[0]), "%s", T("ui.yes"));
    snprintf(g_modal.items[1], sizeof(g_modal.items[1]), "%s", T("ui.no"));
    g_modal.enabled[0] = g_modal.enabled[1] = true;
    g_modal.n = 2;
    g_modal.sel = 1; // il "no" e' il predefinito: un A di troppo non spende nulla
    g_modal.fn = on_done;
    g_modal.ctx = ctx;
    ui_input_eat();
}

void ui_menu(const char *title, const char *const *items, unsigned n, const bool *enabled, ui_choice_fn on_done,
             void *ctx) {
    memset(&g_modal, 0, sizeof(g_modal));
    g_modal.on = true;
    snprintf(g_modal.title, sizeof(g_modal.title), "%s", title ? title : "");
    if (n > UI_MENU_MAX) n = UI_MENU_MAX;
    g_modal.n = n;
    g_modal.sel = -1;
    for (unsigned k = 0; k < n; k++) {
        snprintf(g_modal.items[k], sizeof(g_modal.items[k]), "%s", items[k]);
        g_modal.enabled[k] = !enabled || enabled[k];
        if (g_modal.sel < 0 && g_modal.enabled[k]) g_modal.sel = (int)k;
    }
    if (g_modal.sel < 0) g_modal.sel = 0;
    g_modal.fn = on_done;
    g_modal.ctx = ctx;
    ui_input_eat();
}

// Geometria della finestra: titolo in alto, voci sotto (in riga per la conferma).
#define MODAL_X 20
#define MODAL_W (BOT_W - 40)
static float modal_title_h(void) { return g_modal.title[0] ? 64 : 10; }
static float modal_h(void) {
    return modal_title_h() + (g_modal.confirm ? 40 : g_modal.n * 26.0f + 8);
}
static float modal_y(void) { return (SCR_H - modal_h()) / 2; }
static void item_rect(unsigned k, float *x, float *y, float *w, float *h) {
    float my = modal_y() + modal_title_h();
    if (g_modal.confirm) {
        *w = (MODAL_W - 36) / 2.0f;
        *h = 28;
        *x = MODAL_X + 12 + k * (*w + 12);
        *y = my;
    } else {
        *x = MODAL_X + 12;
        *w = MODAL_W - 24;
        *h = 24;
        *y = my + k * 26.0f;
    }
}

static void modal_input(void);
void ui_modal_input(void) {
    if (!g_modal.on) return;
    g_modal_scope = true;
    modal_input();
    g_modal_scope = false;
}

static void modal_input(void) {
    int n = (int)g_modal.n;
    u32 k = IN.down;
    int step = 0;
    if (g_modal.confirm) step = (k & (KEY_LEFT | KEY_UP)) ? -1 : (k & (KEY_RIGHT | KEY_DOWN)) ? 1 : 0;
    else step = (k & KEY_UP) ? -1 : (k & KEY_DOWN) ? 1 : 0;
    for (int tries = 0; step && tries < n; tries++) {
        g_modal.sel = (g_modal.sel + step + n) % n;
        if (g_modal.enabled[g_modal.sel]) break;
    }
    if (k & KEY_B) {
        modal_close(g_modal.confirm ? 0 : -1);
        return;
    }
    if ((k & KEY_A) && g_modal.enabled[g_modal.sel]) {
        int c = g_modal.sel;
        modal_close(g_modal.confirm ? (c == 0 ? 1 : 0) : c);
        return;
    }
    if (IN.tdown) {
        for (unsigned i = 0; i < g_modal.n; i++) {
            float x, y, w, h;
            item_rect(i, &x, &y, &w, &h);
            if (ui_tap(x, y, w, h) && g_modal.enabled[i]) {
                modal_close(g_modal.confirm ? (i == 0 ? 1 : 0) : (int)i);
                return;
            }
        }
        float my = modal_y();
        if (!ui_tap(MODAL_X, my, MODAL_W, modal_h())) modal_close(g_modal.confirm ? 0 : -1);
    }
}

void ui_modal_draw(void) {
    if (!g_modal.on) return;
    draw_rect(0, 0, BOT_W, SCR_H, C2D_Color32(0, 0, 0, 0x80));
    float y = modal_y();
    ui_paper(MODAL_X, y, MODAL_W, modal_h());
    if (g_modal.title[0]) ui_text_wrap(MODAL_X + 12, y + 8, MODAL_W - 24, 12, COL_INK, g_modal.title);
    for (unsigned i = 0; i < g_modal.n; i++) {
        float x, iy, w, h;
        item_rect(i, &x, &iy, &w, &h);
        ui_button(x, iy, w, h, g_modal.items[i], (int)i == g_modal.sel, g_modal.enabled[i]);
    }
}
