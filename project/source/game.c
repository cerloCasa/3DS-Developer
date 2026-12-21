// game.c - stato condiviso dell'app: nomi, salvataggi, badge e barra in alto (vedi app.h).
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "lang.h"
#include "mail.h"
#include "pixart.h"
#include "orders.h"

app A;

fd_lang app_lang(void) { return lang_current(); }

const char *place_name(int place) {
    if (place < 0 || (unsigned)place >= A.fd.place_count) return "?";
    return A.fd.places[place].name[app_lang()];
}

const char *res_name(int res) {
    if (res < 0 || (unsigned)res >= A.fd.res_count) return "?";
    return A.fd.res[res].name[app_lang()];
}

const char *mon_name(const farm_mon *m) {
    if (farm_mon_is_egg(m)) return T("mon.egg");
    if (m->nickname[0]) return m->nickname;
    const char *s = gd_species_name(&A.gd, m->species);
    return s ? s : "?";
}

void app_go(screen_id s) {
    if (A.scr == SCR_BANK && s != SCR_BANK) bank_leave(); // la banca resta in memoria solo li'
    if (A.scr == SCR_MINIGAME && s != SCR_MINIGAME) minigame_leave();
    A.scr = s;
    ui_input_eat();
}

void app_changed(bool now) {
    A.dirty = true;
    place_info_dirty();
    u64 t = osGetTime() + (now ? 0 : 1500);
    if (!A.save_at || t < A.save_at) A.save_at = t;
}

void app_save_now(void) {
    if (!A.farm_ok || A.read_only || !A.dirty) return;
    if (farm_save(&A.f, &A.fd, FARM_PATH)) {
        A.dirty = false;
        A.save_at = 0;
    } else {
        ui_toast("%s", T("err.save"));
        A.save_at = osGetTime() + 30000; // riprova piu' tardi
    }
}

// --- Badge e fumetti ----------------------------------------------------------------

// --- Stato dei luoghi ---------------------------------------------------------------

static place_info g_pi[FD_MAX_PLACES];
static int64_t g_pi_at[FD_MAX_PLACES];      // minuto del calcolo
static uint32_t g_pi_gen[FD_MAX_PLACES];    // 0 = mai calcolato
static uint32_t g_gen = 1;
static unsigned g_rr;

static bool pi_valid(int p) { return p >= 0 && p < FD_MAX_PLACES && (unsigned)p < A.f.place_count; }
static bool pi_stale(int p) { return g_pi_gen[p] != g_gen || g_pi_at[p] != A.f.last_seen; }

static void pi_compute(int p) {
    place_info_get(&A.f, &A.fd, &A.gd, p, A.f.last_seen, &g_pi[p]);
    g_pi_at[p] = A.f.last_seen;
    g_pi_gen[p] = g_gen;
}

const place_info *place_info_of(int p) {
    static place_info none;
    if (!pi_valid(p)) return &none;
    // Mai calcolato, o e' il luogo aperto: subito. Gli altri li aggiorna place_info_tick.
    if (!g_pi_gen[p] || (p == A.place && pi_stale(p))) pi_compute(p);
    return &g_pi[p];
}

void place_info_tick(void) {
    unsigned n = A.f.place_count < FD_MAX_PLACES ? A.f.place_count : FD_MAX_PLACES;
    for (unsigned k = 0; k < n; k++) {
        unsigned p = (g_rr + k) % n;
        if (pi_stale((int)p)) {
            pi_compute((int)p);
            g_rr = p + 1;
            return; // uno per fotogramma
        }
    }
}

void place_info_dirty(void) { g_gen++; }

const char *place_state_name(place_state s) {
    char key[16];
    snprintf(key, sizeof(key), "pst.%d", (int)s);
    return T(key);
}

u32 place_state_color(place_state s) {
    switch (s) {
    case PST_WORKING: return COL_LEAF;
    case PST_FULL:
    case PST_NO_INPUT:
    case PST_NO_BED: return COL_SUN;
    case PST_BROKEN: return COL_BERRY;
    case PST_SERVICE: return COL_WATER;
    default: return COL_DISABLED;
    }
}

float ui_state_chip(float x, float y, float px, place_state s) {
    const char *name = place_state_name(s);
    float h = px + 6, tw = draw_text_width(px, name), w = tw + h + 6;
    draw_rrect(x, y, w, h, h / 2, COL_PAPER2);
    draw_panel(x + 3, y + 3, h - 6, h - 6, (h - 6) / 2, place_state_color(s), COL_INK2, 1);
    draw_text(x + h, y + 2, px, COL_INK, ALIGN_LEFT, 0, name);
    return w;
}

void fmt_eta(char *out, size_t size, int32_t m) {
    if (m < 0) snprintf(out, size, "-");
    else if (m < 1) snprintf(out, size, "%s", T("eta.now"));
    else if (m < 60) snprintf(out, size, "%d min", (int)m);
    else if (m < 180 && m % 60) snprintf(out, size, "~%d h %02d", (int)(m / 60), (int)(m % 60));
    else if (m < 180) snprintf(out, size, "~%d h", (int)(m / 60));
    else if (m <= 24 * 60) snprintf(out, size, "~%d h", (int)((m + 30) / 60));
    else snprintf(out, size, "%s", T("eta.day"));
}

void fmt_dec(char *out, size_t size, float v) {
    snprintf(out, size, "%.1f", v);
    if (app_lang() == LANG_IT)
        for (char *c = out; *c; c++)
            if (*c == '.') *c = ',';
}

bool place_needs_attention(int p) {
    if (!pi_valid(p) || !A.f.places[p].owned) return false;
    return place_info_stopped(place_info_of(p));
}

unsigned badge_farm(void) {
    unsigned n = 0;
    for (unsigned p = 0; p < A.f.place_count; p++) n += place_needs_attention((int)p);
    return n;
}

static bool order_ready(const farm_order *o) {
    if (!o->kind || o->expires <= A.f.last_seen) return false;
    for (unsigned i = 0; i < o->n; i++)
        if (orders_stock(&A.f, o->res[i], o->stars[i] ? o->stars[i] : 1) < o->qty[i]) return false;
    return true;
}

unsigned badge_orders(void) {
    unsigned n = 0;
    for (unsigned k = 0; k < FARM_ORDER_SLOTS; k++) n += order_ready(&A.f.orders[k]);
    return n;
}

unsigned badge_mail(void) { return mail_unread(&A.f); }

// --- Barra e intestazioni ---------------------------------------------------------

void draw_status_bar(void) {
    draw_gradient_v(0, 0, BOT_W, BAR_H, COL_WOOD2, COL_WOOD);
    char buf[64];
    ui_draw_money(6, 4, 12, COL_PAPER, ALIGN_LEFT, A.f.money);
    const sim_date *d = &A.date;
    char key[24];
    snprintf(key, sizeof(key), "season.%d", (int)sim_season(d));
    const char *season = T(key);
    int w = (int)sim_weather_for(d->year, d->month, d->day);
    snprintf(key, sizeof(key), "weather.%d", w);
    snprintf(buf, sizeof(buf), "%s · %s", season, T(key));
    float tw = draw_text_width(11, buf);
    if (tw > 130) tw = 130;
    draw_text(BOT_W / 2 + 18, 4, 11, COL_PAPER, ALIGN_CENTER, 130, buf);
    pixart_weather(w, BOT_W / 2 + 18 - tw / 2 - 15, 5);
    snprintf(buf, sizeof(buf), "%02d:%02d", d->hour, d->minute);
    draw_text(BOT_W - 6, 4, 12, COL_PAPER, ALIGN_RIGHT, 0, buf);
}

void draw_section_title(const char *title) {
    draw_rect(0, BAR_H, BOT_W, 20, COL_WOOD);
    draw_text(8, BAR_H + 3, 12, COL_PAPER, ALIGN_LEFT, 220, title);
    char buf[48];
    snprintf(buf, sizeof(buf), GLYPH_B " %s", T("ui.back"));
    draw_text(BOT_W - 6, BAR_H + 4, 10, COL_WOOD3, ALIGN_RIGHT, 0, buf);
}
