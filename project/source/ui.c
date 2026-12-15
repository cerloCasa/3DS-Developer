#include "ui.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static C3D_RenderTarget *g_top, *g_bot;
static C2D_TextBuf g_text;
static float g_line_h; // altezza di riga del font di sistema a scala 1

static char g_toast[128];
static u32 g_toast_col;
static u64 g_toast_until;

bool ui_init(void) {
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2);
    C2D_Prepare();
    g_top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    g_bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    g_text = C2D_TextBufNew(12288);
    if (!g_top || !g_bot || !g_text) return false;
    C2D_Text t;
    C2D_TextParse(&t, g_text, "Ag");
    float w;
    C2D_TextGetDimensions(&t, 1.0f, 1.0f, &w, &g_line_h);
    C2D_TextBufClear(g_text);
    hidSetRepeatParameters(18, 5);
    return true;
}

void ui_exit(void) {
    if (g_text) C2D_TextBufDelete(g_text);
    C2D_Fini();
    C3D_Fini();
}

void ui_frame_begin(void) {
    C2D_TextBufClear(g_text);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
}

void ui_top(void) {
    C2D_TargetClear(g_top, COL_BG);
    C2D_SceneBegin(g_top);
}

void ui_bottom(void) {
    C2D_TargetClear(g_bot, COL_BG);
    C2D_SceneBegin(g_bot);
}

void ui_frame_end(void) { C3D_FrameEnd(0); }

// --- Forme -----------------------------------------------------------------

void ui_rect(float x, float y, float w, float h, u32 c) { C2D_DrawRectSolid(x, y, 0, w, h, c); }

void ui_rrect(float x, float y, float w, float h, float r, u32 c) {
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r < 1) {
        ui_rect(x, y, w, h, c);
        return;
    }
    ui_rect(x + r, y, w - 2 * r, h, c);
    ui_rect(x, y + r, r, h - 2 * r, c);
    ui_rect(x + w - r, y + r, r, h - 2 * r, c);
    C2D_DrawCircleSolid(x + r, y + r, 0, r, c);
    C2D_DrawCircleSolid(x + w - r, y + r, 0, r, c);
    C2D_DrawCircleSolid(x + r, y + h - r, 0, r, c);
    C2D_DrawCircleSolid(x + w - r, y + h - r, 0, r, c);
}

void ui_panel(float x, float y, float w, float h, float r, u32 fill, u32 border) {
    ui_rrect(x, y, w, h, r, border);
    ui_rrect(x + 1, y + 1, w - 2, h - 2, r > 1 ? r - 1 : 0, fill);
}

// --- Testo -----------------------------------------------------------------

static float px_scale(float px) { return px / g_line_h; }

float ui_text_w(float px, const char *s) {
    if (!s || !*s) return 0;
    C2D_Text t;
    if (!C2D_TextParse(&t, g_text, s)) return 0;
    float w, h, sc = px_scale(px);
    C2D_TextGetDimensions(&t, sc, sc, &w, &h);
    return w;
}

float ui_text(float x, float y, float px, u32 c, int align, float max_w, const char *s) {
    if (!s || !*s) return 0;
    C2D_Text t;
    if (!C2D_TextParse(&t, g_text, s)) return 0;
    C2D_TextOptimize(&t);
    float sc = px_scale(px), sx = sc, w, h;
    C2D_TextGetDimensions(&t, sc, sc, &w, &h);
    if (max_w > 0 && w > max_w) {
        sx = sc * max_w / w;
        w = max_w;
    }
    float dx = align == AL_CENTER ? x - w / 2 : align == AL_RIGHT ? x - w : x;
    C2D_DrawText(&t, C2D_WithColor, dx, y, 0, sx, sc, c);
    return w;
}

float ui_textf(float x, float y, float px, u32 c, int align, float max_w, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return ui_text(x, y, px, c, align, max_w, buf);
}

void ui_header(float w, const char *titolo, const char *destra) {
    ui_rect(0, 0, w, 26, COL_BG2);
    ui_rect(0, 26, w, 1, COL_LINE);
    float dw = destra && *destra ? ui_text_w(12, destra) : 0;
    ui_text(8, 5, 15, COL_GOLD, AL_LEFT, w - dw - 24, titolo);
    if (dw > 0) ui_text(w - 8, 7, 12, COL_MUTED, AL_RIGHT, 0, destra);
}

void ui_footer(float w, const char *comandi) {
    ui_rect(0, SCR_H - 18, w, 18, COL_BG2);
    ui_rect(0, SCR_H - 19, w, 1, COL_LINE);
    ui_text(w / 2, SCR_H - 16, 11, COL_MUTED, AL_CENTER, w - 8, comandi);
}

float ui_chip(float x, float y, float px, u32 fill, u32 text, const char *s) {
    float w = ui_text_w(px, s) + 8;
    ui_rrect(x, y, w, px + 3, 3, fill);
    ui_text(x + 4, y + 1.5f, px, text, AL_LEFT, 0, s);
    return w;
}

// --- Lista -----------------------------------------------------------------

void ui_list_setup(ui_list *l, float x, float y, float w, float h, float row_h) {
    l->x = x;
    l->y = y;
    l->w = w;
    l->h = h;
    l->row_h = row_h;
}

int ui_list_visible(const ui_list *l) {
    int v = (int)(l->h / l->row_h);
    return v < 1 ? 1 : v;
}

static void list_clamp(ui_list *l) {
    if (l->sel >= l->count) l->sel = l->count - 1;
    if (l->sel < 0) l->sel = 0;
    int vis = ui_list_visible(l);
    if (l->sel < l->scroll) l->scroll = l->sel;
    if (l->sel >= l->scroll + vis) l->scroll = l->sel - vis + 1;
    int max = l->count - vis;
    if (l->scroll > max) l->scroll = max;
    if (l->scroll < 0) l->scroll = 0;
}

void ui_list_set_count(ui_list *l, int count) {
    l->count = count;
    list_clamp(l);
}

bool ui_list_input(ui_list *l, u32 down) {
    if (l->count <= 0) return false;
    int prima = l->sel, vis = ui_list_visible(l);
    if (down & KEY_UP) l->sel = l->sel > 0 ? l->sel - 1 : l->count - 1;
    if (down & KEY_DOWN) l->sel = l->sel < l->count - 1 ? l->sel + 1 : 0;
    if (down & KEY_L) l->sel -= vis;
    if (down & KEY_R) l->sel += vis;
    if (l->sel < 0) l->sel = 0;
    if (l->sel >= l->count) l->sel = l->count - 1;
    list_clamp(l);
    return l->sel != prima;
}

int ui_list_touch(ui_list *l, const touchPosition *tp) {
    if (tp->px < l->x || tp->px >= l->x + l->w || tp->py < l->y || tp->py >= l->y + l->h) return -1;
    int i = l->scroll + (int)((tp->py - l->y) / l->row_h);
    return i < l->count ? i : -1;
}

void ui_list_scrollbar(const ui_list *l) {
    int vis = ui_list_visible(l);
    if (l->count <= vis) return;
    float th = l->h * vis / l->count;
    if (th < 10) th = 10;
    float ty = l->y + (l->h - th) * l->scroll / (l->count - vis);
    ui_rect(l->x + l->w - 3, l->y, 3, l->h, COL_BG2);
    ui_rect(l->x + l->w - 3, ty, 3, th, COL_LINE);
}

// --- Input -----------------------------------------------------------------

void ui_read_input(ui_input *in) {
    hidScanInput();
    u32 down = hidKeysDown();
    u32 rep = hidKeysDownRepeat() & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT | KEY_L | KEY_R);
    in->down = down | rep;
    in->held = hidKeysHeld();
    in->touch = (down & KEY_TOUCH) != 0;
    // I tasti direzionali "CPAD" e "DPAD" valgono uguale.
    if (in->down & KEY_CPAD_UP) in->down |= KEY_UP;
    if (in->down & KEY_CPAD_DOWN) in->down |= KEY_DOWN;
    if (in->down & KEY_CPAD_LEFT) in->down |= KEY_LEFT;
    if (in->down & KEY_CPAD_RIGHT) in->down |= KEY_RIGHT;
    hidTouchRead(&in->tp);
}

bool ui_touch_in(const ui_input *in, float x, float y, float w, float h) {
    return in->touch && in->tp.px >= x && in->tp.px < x + w && in->tp.py >= y && in->tp.py < y + h;
}

// --- Tastiera --------------------------------------------------------------

bool ui_kb_text(const char *hint, const char *iniziale, char *out, size_t n, bool password) {
    SwkbdState kb;
    char buf[128] = {0};
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, (int)(n - 1 < sizeof(buf) - 1 ? n - 1 : sizeof(buf) - 1));
    swkbdSetHintText(&kb, hint);
    if (iniziale) swkbdSetInitialText(&kb, iniziale);
    if (password) swkbdSetPasswordMode(&kb, SWKBD_PASSWORD_HIDE_DELAY);
    if (swkbdInputText(&kb, buf, sizeof(buf)) != SWKBD_BUTTON_CONFIRM) return false;
    snprintf(out, n, "%s", buf);
    return true;
}

bool ui_kb_number(const char *hint, int iniziale, int *out) {
    SwkbdState kb;
    char buf[8], init[8];
    swkbdInit(&kb, SWKBD_TYPE_NUMPAD, 2, 5);
    swkbdSetHintText(&kb, hint);
    snprintf(init, sizeof(init), "%d", iniziale);
    swkbdSetInitialText(&kb, init);
    swkbdSetValidation(&kb, SWKBD_NOTBLANK_NOTEMPTY, 0, 0);
    if (swkbdInputText(&kb, buf, sizeof(buf)) != SWKBD_BUTTON_CONFIRM) return false;
    *out = atoi(buf);
    return true;
}

// --- Dialoghi --------------------------------------------------------------

// Testo a capo sulle parole, entro la larghezza w. Restituisce l'altezza usata.
static float testo_a_capo(float x, float y, float w, float px, u32 c, const char *s) {
    char riga[256], parola[128];
    float y0 = y;
    riga[0] = 0;
    const char *p = s;
    while (*p) {
        size_t k = 0;
        while (*p && *p != ' ' && *p != '\n' && k + 1 < sizeof(parola)) parola[k++] = *p++;
        parola[k] = 0;
        char prova[256];
        snprintf(prova, sizeof(prova), "%s%s%s", riga, riga[0] ? " " : "", parola);
        if (riga[0] && ui_text_w(px, prova) > w) {
            ui_text(x, y, px, c, AL_CENTER, w, riga);
            y += px + 3;
            snprintf(riga, sizeof(riga), "%s", parola);
        } else {
            snprintf(riga, sizeof(riga), "%s", prova);
        }
        if (*p == '\n') {
            ui_text(x, y, px, c, AL_CENTER, w, riga);
            y += px + 3;
            riga[0] = 0;
        }
        if (*p) p++;
    }
    if (riga[0]) {
        ui_text(x, y, px, c, AL_CENTER, w, riga);
        y += px + 3;
    }
    return y - y0;
}

static void sfondo_top(const char *titolo) {
    ui_top();
    ui_header(TOP_W, "FANTAVINCENZO", NULL);
    ui_text(TOP_W / 2, 100, 22, COL_GOLD, AL_CENTER, TOP_W - 40, titolo);
}

static bool dialogo(const char *titolo, const char *testo, bool domanda) {
    while (aptMainLoop()) {
        ui_input in;
        ui_read_input(&in);
        bool si = (in.down & KEY_A) || (in.touch && in.tp.py >= 180 && (!domanda || in.tp.px >= BOT_W / 2));
        bool no = (in.down & KEY_B) || (domanda && in.touch && in.tp.py >= 180 && in.tp.px < BOT_W / 2);
        if (si) return true;
        if (no) return false;

        ui_frame_begin();
        sfondo_top(titolo);
        ui_bottom();
        ui_panel(10, 10, BOT_W - 20, 160, 8, COL_PANEL, COL_LINE);
        testo_a_capo(BOT_W / 2, 24, BOT_W - 44, 13, COL_TEXT, testo);
        if (domanda) {
            ui_panel(10, 184, BOT_W / 2 - 15, 44, 8, COL_PANEL2, COL_LINE);
            ui_text(BOT_W / 4 + 2, 197, 15, COL_TEXT, AL_CENTER, 0, G_B " Annulla");
            ui_panel(BOT_W / 2 + 5, 184, BOT_W / 2 - 15, 44, 8, COL_ORANGE, COL_GOLD);
            ui_text(BOT_W * 3 / 4 - 2, 197, 15, COL_BG, AL_CENTER, 0, G_A " Conferma");
        } else {
            ui_panel(BOT_W / 4, 184, BOT_W / 2, 44, 8, COL_PANEL2, COL_LINE);
            ui_text(BOT_W / 2, 197, 15, COL_TEXT, AL_CENTER, 0, G_A " OK");
        }
        ui_frame_end();
    }
    return false;
}

void ui_message(const char *titolo, const char *testo) { dialogo(titolo, testo, false); }

bool ui_confirm(const char *titolo, const char *testo) { return dialogo(titolo, testo, true); }

void ui_busy(const char *testo) {
    ui_frame_begin();
    sfondo_top("");
    ui_text(TOP_W / 2, 110, 15, COL_MUTED, AL_CENTER, TOP_W - 40, testo);
    ui_bottom();
    ui_text(BOT_W / 2, 110, 15, COL_MUTED, AL_CENTER, 0, "Attendi...");
    ui_frame_end();
}

void ui_toast(const char *testo, u32 colore) {
    snprintf(g_toast, sizeof(g_toast), "%s", testo);
    g_toast_col = colore;
    g_toast_until = osGetTime() + 3000;
}

void ui_toast_draw(void) {
    if (!g_toast[0] || osGetTime() > g_toast_until) return;
    float w = ui_text_w(13, g_toast) + 24;
    if (w > TOP_W - 20) w = TOP_W - 20;
    ui_panel((TOP_W - w) / 2, SCR_H - 34, w, 24, 6, COL_PANEL2, g_toast_col);
    ui_text(TOP_W / 2, SCR_H - 29, 13, g_toast_col, AL_CENTER, w - 16, g_toast);
}

// --- Date ------------------------------------------------------------------

// Giorni dal 1970-01-01 (algoritmo di Howard Hinnant).
static long giorni_da_civile(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

// Ultima domenica del mese, come giorno del mese.
static int ultima_domenica(int y, unsigned m) {
    unsigned ultimo = 31; // marzo e ottobre
    long g = giorni_da_civile(y, m, ultimo);
    int dow = (int)((g + 4) % 7); // 0 = domenica (1970-01-01 era giovedi')
    if (dow < 0) dow += 7;
    return (int)ultimo - dow;
}

time_t ui_parse_iso(const char *s) {
    int y, mo, d, h, mi, se = 0;
    if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) < 5) return 0;
    long long utc = (long long)giorni_da_civile(y, mo, d) * 86400 + h * 3600 + mi * 60 + se;
    // Ora legale italiana: dall'ultima domenica di marzo all'ultima di ottobre, alle 01:00 UTC.
    long long inizio = (long long)giorni_da_civile(y, 3, ultima_domenica(y, 3)) * 86400 + 3600;
    long long fine = (long long)giorni_da_civile(y, 10, ultima_domenica(y, 10)) * 86400 + 3600;
    int offset = (utc >= inizio && utc < fine) ? 7200 : 3600;
    return (time_t)(utc + offset);
}

time_t ui_now(void) { return time(NULL); }

void ui_fmt_data(time_t t, char *out, size_t n) {
    static const char *GG[] = {"dom", "lun", "mar", "mer", "gio", "ven", "sab"};
    static const char *MM[] = {"gen", "feb", "mar", "apr", "mag", "giu", "lug", "ago", "set", "ott", "nov", "dic"};
    struct tm tm;
    gmtime_r(&t, &tm);
    snprintf(out, n, "%s %d %s, %02d:%02d", GG[tm.tm_wday], tm.tm_mday, MM[tm.tm_mon], tm.tm_hour, tm.tm_min);
}

void ui_fmt_ora(time_t t, char *out, size_t n) {
    struct tm tm;
    gmtime_r(&t, &tm);
    snprintf(out, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

void ui_fmt_durata(long s, char *out, size_t n) {
    if (s < 0) s = 0;
    long g = s / 86400, h = (s / 3600) % 24, m = (s / 60) % 60;
    if (g > 0) snprintf(out, n, "%ldg %ldh %ldm", g, h, m);
    else if (h > 0) snprintf(out, n, "%ldh %ldm", h, m);
    else snprintf(out, n, "%ldm %lds", m, s % 60);
}
