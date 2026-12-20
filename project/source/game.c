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

bool place_needs_attention(int p) {
    const farm_place *fp = &A.f.places[p];
    if (!fp->owned) return false;
    const fd_place *d = &A.fd.places[p];
    if (d->kind == PLACE_SERVICE) return false;
    if (d->kind == PLACE_LAB && fp->broken) return true;
    return farm_stock_total(&fp->deposit) >= farm_capacity(&A.f, &A.fd, p); // deposito pieno: si ferma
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
