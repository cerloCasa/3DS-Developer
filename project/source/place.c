// place.c - sezione Fattoria: miniatura della mappa, assegnazione automatica, Fine
// giornata, dettaglio di un luogo a pagine e scelta dei Pokemon per i posti.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "autoassign.h"
#include "build.h"
#include "endday.h"
#include "lab.h"
#include "lang.h"
#include "lists.h"
#include "story.h"

#define CONTENT_Y (BAR_H + 22)  // sotto barra e titolo

// --- Sezione Fattoria --------------------------------------------------------------

static void autoassign_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    static autoassign_move mv[AUTOASSIGN_MAX];
    float gain = 0;
    unsigned n = autoassign_plan(&A.f, &A.fd, &A.gd, A.f.last_seen, mv, AUTOASSIGN_MAX, &gain);
    unsigned done = autoassign_apply(&A.f, &A.fd, mv, n);
    ui_toast(T("farm.auto_done"), done);
    app_changed(true);
}

static void autoassign_ask(void) {
    static autoassign_move mv[AUTOASSIGN_MAX];
    float gain = 0;
    unsigned n = autoassign_plan(&A.f, &A.fd, &A.gd, A.f.last_seen, mv, AUTOASSIGN_MAX, &gain);
    if (!n) {
        ui_toast("%s", T("farm.auto_none"));
        return;
    }
    char text[200];
    snprintf(text, sizeof(text), T("farm.auto_ask"), n, (int)lroundf(gain));
    ui_confirm(text, autoassign_done, NULL);
}

static void endday_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    eod_report r;
    eod_run(&A.f, &A.fd, &A.gd, A.f.last_seen, A.f.eod.steps, &r);
    char money[32];
    ui_money(money, sizeof(money), (int64_t)r.money);
    ui_toast(T("farm.endday_done"), (unsigned)r.collected, (unsigned)r.sold_units, money, r.queued, r.fed);
    app_changed(true);
}

void farm_endday_ask(void) {
    eod_report r;
    if (!eod_preview(&A.f, &A.fd, &A.gd, A.f.last_seen, A.f.eod.steps, &r)) {
        ui_toast("%s", T("err.memory"));
        return;
    }
    if (!r.collected && !r.sold_units && !r.queued && !r.fed) {
        ui_toast("%s", T("farm.endday_none"));
        return;
    }
    char money[32], text[200];
    ui_money(money, sizeof(money), (int64_t)r.money);
    snprintf(text, sizeof(text), T("farm.endday_ask"), (unsigned)r.collected, (unsigned)r.sold_units, money, r.queued,
             r.fed);
    ui_confirm(text, endday_done, NULL);
}

void farm_steps_menu(void);
static void steps_done(int choice, void *ctx) {
    (void)ctx;
    if (choice < 0 || choice > 3) return;
    A.f.eod.steps ^= (uint8_t)(1u << choice);
    app_changed(false);
    farm_steps_menu(); // resta aperto per cambiare gli altri passi
}

void farm_steps_menu(void) {
    static char items[4][64];
    const char *ptr[4];
    static const char *const KEYS[4] = {"eod.collect", "eod.queue", "eod.sell", "eod.feed"};
    static const uint8_t BITS[4] = {EOD_COLLECT, EOD_QUEUE, EOD_SELL, EOD_FEED};
    for (unsigned k = 0; k < 4; k++) {
        snprintf(items[k], sizeof(items[k]), "%s: %s", T(KEYS[k]), T(A.f.eod.steps & BITS[k] ? "ui.on" : "ui.off"));
        ptr[k] = items[k];
    }
    // L'ordine delle voci segue i bit EOD_* (raccolta, vendita, code, cibo).
    static const char *order_ptr[4];
    order_ptr[0] = ptr[0];
    order_ptr[1] = ptr[2];
    order_ptr[2] = ptr[1];
    order_ptr[3] = ptr[3];
    ui_menu(T("farm.steps"), order_ptr, 4, NULL, steps_done, NULL);
}

void farm_input(void) {
    if (IN.down & KEY_B) {
        app_go(SCR_HOME);
        return;
    }
    if (IN.down & KEY_UP) map_move_cursor(0, -1);
    if (IN.down & KEY_DOWN) map_move_cursor(0, 1);
    if (IN.down & KEY_LEFT) map_move_cursor(-1, 0);
    if (IN.down & KEY_RIGHT) map_move_cursor(1, 0);
    if (IN.down & KEY_A) {
        A.page = 0;
        app_go(SCR_PLACE);
        return;
    }
    if (IN.down & KEY_X) {
        uint32_t n = farm_collect_all(&A.f);
        ui_toast(n ? T("home.collected") : T("home.nothing"), (unsigned)n);
        if (n) app_changed(false);
    }
    if (IN.down & KEY_Y) farm_endday_ask();
}

void farm_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("home.farm"));
    int hit = map_mini(8, CONTENT_Y + 2, BOT_W - 16, 128);
    if (hit >= 0) {
        A.place = hit;
        A.page = 0;
        app_go(SCR_PLACE);
        return;
    }
    float y = CONTENT_Y + 136;
    float w = (BOT_W - 24) / 2.0f;
    char label[64];
    snprintf(label, sizeof(label), GLYPH_Y " %s", T("farm.endday"));
    if (ui_button_tap(8, y, w, 26, label, false, true)) farm_endday_ask();
    if (ui_button_tap(16 + w, y, w, 26, T("farm.steps"), false, true)) farm_steps_menu();
    y += 32;
    snprintf(label, sizeof(label), GLYPH_X " %s", T("farm.collect_all"));
    if (ui_button_tap(8, y, w, 26, label, false, true)) {
        uint32_t n = farm_collect_all(&A.f);
        ui_toast(n ? T("home.collected") : T("home.nothing"), (unsigned)n);
        if (n) app_changed(false);
    }
    if (ui_button_tap(16 + w, y, w, 26, T("farm.auto"), false, true)) autoassign_ask();
}

// --- Dettaglio di un luogo ----------------------------------------------------------

enum { PAGE_SLOTS = 0, PAGE_DEPOSIT, PAGE_UPGRADE, PAGE_COUNT };
static int g_sel = -1;      // -1 = riga della scelta, 0..n-1 posti, n = guardia

static bool has_choice(int p) { return A.fd.places[p].kind != PLACE_SERVICE; }

static unsigned slot_count(int p) {
    if (A.fd.places[p].kind == PLACE_SERVICE && farm_service_of(&A.fd, p) == SERVICE_NONE) return 0;
    unsigned n = farm_place_slots(&A.f, &A.fd, p);
    return n > 8 ? 8 : n;
}

static bool has_guard(int p) { return farm_guard_ok(&A.f, &A.fd, p); }

// Scelte valide in ordine: risorse per i campi, ricette per i laboratori.
static unsigned choices(int p, int16_t *out, unsigned max) {
    unsigned n = 0;
    unsigned total = A.fd.places[p].kind == PLACE_FIELD ? A.fd.res_count : A.fd.recipe_count;
    for (unsigned c = 0; c < total && n < max; c++)
        if (farm_choice_ok(&A.f, &A.fd, p, (int)c)) out[n++] = (int16_t)c;
    return n;
}

static void cycle_choice(int p, int dir) {
    int16_t v[96];
    unsigned n = choices(p, v, 96);
    if (!n) return;
    int cur = 0;
    for (unsigned k = 0; k < n; k++)
        if (v[k] == A.f.places[p].choice) cur = (int)k;
    int next = (cur + dir + (int)n) % (int)n;
    if (farm_set_choice(&A.f, &A.fd, p, v[next])) app_changed(false);
}

static const char *choice_name(int p) {
    int c = A.f.places[p].choice;
    if (c < 0) return T("place.no_choice");
    if (A.fd.places[p].kind == PLACE_LAB) return res_name(A.fd.recipes[c].product);
    return res_name(c);
}

static int slot_mon(int p, int slot) {
    if (slot == (int)slot_count(p)) return farm_guard_of(&A.f, p);
    return farm_slot_mon(&A.f, p, (unsigned)slot);
}

static void open_pick(int slot) {
    A.pick_slot = slot == (int)slot_count(A.place) ? FARM_GUARD_SLOT : slot;
    app_go(SCR_PICK);
}

static void slot_menu_done(int choice, void *ctx) {
    int slot = (int)(intptr_t)ctx;
    int p = A.place;
    int m = slot_mon(p, slot);
    switch (choice) {
    case 0: open_pick(slot); break;
    case 1:
        if (m >= 0) {
            farm_unassign(&A.f, (unsigned)m);
            app_changed(false);
        }
        break;
    case 2:
        if (slot < (int)slot_count(p)) {
            farm_lock_slot(&A.f, p, (unsigned)slot, !farm_slot_locked(&A.f, p, (unsigned)slot));
            app_changed(false);
        }
        break;
    default: break;
    }
}

static void slot_action(int slot) {
    int p = A.place;
    int m = slot_mon(p, slot);
    if (m < 0 && !(slot < (int)slot_count(p) && farm_slot_locked(&A.f, p, (unsigned)slot))) {
        open_pick(slot);
        return;
    }
    bool locked = slot < (int)slot_count(p) && farm_slot_locked(&A.f, p, (unsigned)slot);
    const char *items[3] = {T(m >= 0 ? "slot.change" : "slot.put"), T("slot.remove"),
                            T(locked ? "slot.unlock" : "slot.lock")};
    bool en[3] = {true, m >= 0, slot < (int)slot_count(p)};
    ui_menu(m >= 0 ? mon_name(&A.f.mons[m]) : T("slot.empty"), items, 3, en, slot_menu_done, (void *)(intptr_t)slot);
}

// Geometria delle caselle dei posti: due colonne.
#define SLOT_Y (CONTENT_Y + 54)
#define SLOT_W 148
#define SLOT_H 32
static void slot_rect(int k, float *x, float *y) {
    *x = 8 + (k % 2) * (SLOT_W + 8);
    *y = SLOT_Y + (k / 2) * (SLOT_H + 4);
}

static void buy_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    build_status st = build_buy(&A.f, &A.fd, A.place);
    char key[24];
    snprintf(key, sizeof(key), "build.%d", (int)st);
    if (st == BUILD_OK) {
        ui_toast(T("place.bought"), place_name(A.place));
        app_changed(true);
    } else {
        ui_toast("%s", T(key));
    }
}

static void upgrade_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    build_status st = build_upgrade(&A.f, &A.fd, A.place);
    char key[24];
    snprintf(key, sizeof(key), "build.%d", (int)st);
    if (st == BUILD_OK) {
        ui_toast(T("place.upgraded"), place_name(A.place), A.f.places[A.place].level);
        app_changed(true);
    } else {
        ui_toast("%s", T(key));
    }
}

static void ask_buy(void) {
    char money[32], text[200];
    ui_money(money, sizeof(money), story_place_price(&A.f, &A.fd, A.place));
    snprintf(text, sizeof(text), T("place.buy_ask"), place_name(A.place), money);
    ui_confirm(text, buy_done, NULL);
}

static void ask_upgrade(void) {
    char money[32], text[200];
    const farm_place *fp = &A.f.places[A.place];
    ui_money(money, sizeof(money), build_upgrade_price(&A.fd, A.place, fp->level));
    snprintf(text, sizeof(text), T("place.upgrade_ask"), place_name(A.place), fp->level + 1, money);
    ui_confirm(text, upgrade_done, NULL);
}

static void collect_here(void) {
    uint32_t n = farm_collect(&A.f, A.place);
    ui_toast(n ? T("home.collected") : T("home.nothing"), (unsigned)n);
    if (n) app_changed(false);
}

void place_input(void) {
    int p = A.place;
    const farm_place *fp = &A.f.places[p];
    if (IN.down & KEY_B) {
        g_sel = -1;
        app_go(SCR_HOME);
        return;
    }
    if (!fp->owned) {
        if (IN.down & KEY_A) ask_buy();
        return;
    }
    if (IN.down & KEY_R) A.page = (A.page + 1) % PAGE_COUNT;
    if (IN.down & KEY_L) A.page = (A.page + PAGE_COUNT - 1) % PAGE_COUNT;
    if (IN.down & KEY_X) collect_here();
    if ((IN.down & KEY_Y) && minigame_for_place(p, true)) return;
    if (A.page == PAGE_SLOTS) {
        int n = (int)slot_count(p) + (has_guard(p) ? 1 : 0);
        int first = has_choice(p) ? -1 : 0;
        if (g_sel < first) g_sel = first;
        if (g_sel >= n) g_sel = n - 1;
        if (IN.down & KEY_DOWN) g_sel = g_sel < 0 ? 0 : g_sel + 2 < n ? g_sel + 2 : g_sel;
        if (IN.down & KEY_UP) g_sel = g_sel >= 2 ? g_sel - 2 : first;
        if (g_sel < 0) {
            if (IN.down & KEY_LEFT) cycle_choice(p, -1);
            if (IN.down & KEY_RIGHT) cycle_choice(p, 1);
        } else {
            if ((IN.down & KEY_LEFT) && g_sel > 0) g_sel--;
            if ((IN.down & KEY_RIGHT) && g_sel + 1 < n) g_sel++;
            if (IN.down & KEY_A) slot_action(g_sel);
        }
    } else if (A.page == PAGE_DEPOSIT) {
        if (IN.down & KEY_A) collect_here();
    } else if (A.page == PAGE_UPGRADE) {
        if ((IN.down & KEY_A) && build_can_upgrade(&A.f, &A.fd, p) == BUILD_OK) ask_upgrade();
    }
}

static void bottom_slots(int p) {
    float y = CONTENT_Y + 26;
    if (has_choice(p)) {
        bool sel = g_sel < 0;
        draw_panel(8, y, BOT_W - 16, 24, 6, sel ? COL_SUN : COL_PAPER, COL_WOOD2, 1);
        char buf[96];
        snprintf(buf, sizeof(buf), "%s: %s", T(A.fd.places[p].kind == PLACE_LAB ? "place.recipe" : "place.produces"),
                 choice_name(p));
        draw_text(BOT_W / 2, y + 4, 12, COL_INK, ALIGN_CENTER, BOT_W - 80, buf);
        draw_text(18, y + 3, 13, COL_WOOD, ALIGN_CENTER, 0, "<");
        draw_text(BOT_W - 18, y + 3, 13, COL_WOOD, ALIGN_CENTER, 0, ">");
        if (ui_tap(8, y, 36, 24)) g_sel = -1, cycle_choice(p, -1);
        else if (ui_tap(BOT_W - 44, y, 36, 24)) g_sel = -1, cycle_choice(p, 1);
        else if (ui_tap(44, y, BOT_W - 88, 24)) g_sel = -1;
    }
    unsigned n = slot_count(p);
    bool guard = has_guard(p);
    if (!n && !guard) {
        ui_paper(8, SLOT_Y, BOT_W - 16, 60);
        ui_text_wrap(18, SLOT_Y + 8, BOT_W - 36, 11, COL_INK2, T("place.no_slots"));
        return;
    }
    for (int k = 0; k < (int)n + (guard ? 1 : 0); k++) {
        float x, sy;
        slot_rect(k, &x, &sy);
        if (sy + SLOT_H > SCR_H) break;
        bool is_guard = k == (int)n;
        int m = slot_mon(p, k);
        bool locked = !is_guard && farm_slot_locked(&A.f, p, (unsigned)k);
        bool sel = k == g_sel;
        draw_panel(x, sy, SLOT_W, SLOT_H, 6, sel ? COL_SUN : is_guard ? COL_PAPER2 : COL_PAPER, COL_WOOD2, sel ? 2 : 1);
        if (m >= 0) {
            const farm_mon *mon = &A.f.mons[m];
            char buf[64];
            snprintf(buf, sizeof(buf), "%s  %s%u", mon_name(mon), T("mon.lv"), mon->level);
            draw_text(x + 6, sy + 2, 11, COL_INK, ALIGN_LEFT, SLOT_W - 50, buf);
            ui_bar(x + 6, sy + 20, 70, 6, mon->energy / FARM_ENERGY_MAX, mon->energy < 30 ? COL_BERRY : COL_LEAF);
            if (!is_guard && !farm_mon_is_egg(mon)) {
                float rate = sim_mon_rate(&A.f, &A.fd, &A.gd, (unsigned)m, A.f.last_seen);
                snprintf(buf, sizeof(buf), "%.1f/%s", rate, T("ui.hour"));
                draw_text(x + SLOT_W - 6, sy + 16, 10, COL_INK2, ALIGN_RIGHT, 0, buf);
            }
        } else {
            draw_text(x + SLOT_W / 2, sy + 9, 11, COL_INK2, ALIGN_CENTER, SLOT_W - 10,
                      T(is_guard ? "slot.guard_empty" : locked ? "slot.locked" : "slot.empty_tap"));
        }
        if (is_guard) draw_text(x + SLOT_W - 6, sy + 2, 9, COL_WOOD, ALIGN_RIGHT, 0, T("slot.guard"));
        if (locked) draw_lock(x + SLOT_W - 18, sy + 2);
        if (ui_tap(x, sy, SLOT_W, SLOT_H)) {
            g_sel = k;
            slot_action(k);
        }
    }
}

static void bottom_deposit(int p) {
    const farm_place *fp = &A.f.places[p];
    const farm_stock *dep = &fp->deposit;
    unsigned cap = farm_capacity(&A.f, &A.fd, p), tot = farm_stock_total(dep);
    float y = CONTENT_Y + 28;
    ui_paper(8, y, BOT_W - 16, SCR_H - y - 40);
    char buf[96];
    snprintf(buf, sizeof(buf), T("place.deposit_cap"), tot, cap);
    draw_text(18, y + 6, 12, COL_INK, ALIGN_LEFT, 0, buf);
    ui_bar(18, y + 24, BOT_W - 52, 8, cap ? (float)tot / (float)cap : 0, tot >= cap ? COL_BERRY : COL_LEAF);
    // Tempo per riempirlo: resa dei lavoratori nel campo.
    if (A.fd.places[p].kind == PLACE_FIELD && tot < cap) {
        float rate = 0;
        for (unsigned i = 0; i < A.f.mon_count; i++)
            if (A.f.mons[i].place == p && A.f.mons[i].slot != FARM_GUARD_SLOT && !farm_mon_is_egg(&A.f.mons[i]))
                rate += sim_mon_rate(&A.f, &A.fd, &A.gd, i, A.f.last_seen);
        if (rate > 0.01f) {
            float h = (float)(cap - tot) / rate;
            snprintf(buf, sizeof(buf), T("place.full_in"), (int)h, (int)((h - (int)h) * 60));
        } else {
            snprintf(buf, sizeof(buf), "%s", T("place.no_workers"));
        }
        draw_text(18, y + 36, 11, COL_INK2, ALIGN_LEFT, BOT_W - 52, buf);
    } else if (tot >= cap) {
        draw_text(18, y + 36, 11, COL_BERRY, ALIGN_LEFT, BOT_W - 52, T("place.full_stop"));
    }
    float ly = y + 54;
    for (unsigned k = 0; k < dep->n && ly + 18 < SCR_H - 44; k++) {
        const farm_stack *s = &dep->v[k];
        if (!s->qty) continue;
        ui_res_icon(18, ly, 16, &A.fd, s->res);
        draw_text(40, ly + 1, 11, COL_INK, ALIGN_LEFT, 150, res_name(s->res));
        ui_stars(196, ly + 2, s->stars);
        snprintf(buf, sizeof(buf), "\u00d7%u", (unsigned)s->qty);
        draw_text(BOT_W - 22, ly + 1, 11, COL_INK, ALIGN_RIGHT, 0, buf);
        ly += 18;
    }
    snprintf(buf, sizeof(buf), "%s %s", GLYPH_A, T("place.collect"));
    if (minigame_for_place(p, false)) {
        // Con un minigioco: due pulsanti affiancati.
        if (ui_button_tap(12, SCR_H - 34, 144, 28, buf, true, tot > 0)) collect_here();
        snprintf(buf, sizeof(buf), "%s %s", GLYPH_Y, T("mg.button"));
        if (ui_button_tap(164, SCR_H - 34, 144, 28, buf, false, true)) minigame_for_place(p, true);
    } else if (ui_button_tap(BOT_W / 2 - 80, SCR_H - 34, 160, 28, buf, true, tot > 0)) {
        collect_here();
    }
}

static void bottom_upgrade(int p) {
    const farm_place *fp = &A.f.places[p];
    float y = CONTENT_Y + 28;
    ui_paper(8, y, BOT_W - 16, SCR_H - y - 40);
    char buf[128];
    snprintf(buf, sizeof(buf), T("place.level"), fp->level);
    draw_text(18, y + 6, 13, COL_INK, ALIGN_LEFT, 0, buf);
    build_status st = build_can_upgrade(&A.f, &A.fd, p);
    if (st == BUILD_MAX_LEVEL) {
        draw_text(18, y + 30, 12, COL_INK2, ALIGN_LEFT, BOT_W - 40, T("place.max_level"));
        return;
    }
    draw_text(18, y + 28, 11, COL_INK2, ALIGN_LEFT, 0, T("place.next_cost"));
    ui_draw_money(BOT_W - 22, y + 28, 12, A.f.money >= build_upgrade_price(&A.fd, p, fp->level) ? COL_INK : COL_BERRY,
                  ALIGN_RIGHT, build_upgrade_price(&A.fd, p, fp->level));
    const fd_upgrade *u = build_upgrade_needs(&A.fd, p, fp->level);
    float ly = y + 48;
    for (unsigned k = 0; u && k < u->n; k++) {
        uint32_t have = farm_stock_count(&A.f.stock, u->res[k]);
        ui_res_icon(18, ly, 16, &A.fd, u->res[k]);
        draw_text(40, ly + 1, 11, COL_INK, ALIGN_LEFT, 150, res_name(u->res[k]));
        snprintf(buf, sizeof(buf), "%u / %u", (unsigned)have, (unsigned)u->qty[k]);
        draw_text(BOT_W - 22, ly + 1, 11, have >= u->qty[k] ? COL_LEAF2 : COL_BERRY, ALIGN_RIGHT, 0, buf);
        ly += 18;
    }
    draw_text(18, ly + 4, 10, COL_INK2, ALIGN_LEFT, BOT_W - 40, T("place.unlocks"));
    snprintf(buf, sizeof(buf), "%s %s", GLYPH_A, T("place.upgrade"));
    if (ui_button_tap(BOT_W / 2 - 80, SCR_H - 34, 160, 28, buf, true, st == BUILD_OK)) ask_upgrade();
}

static void bottom_buy(int p) {
    float y = CONTENT_Y + 8;
    ui_paper(8, y, BOT_W - 16, SCR_H - y - 40);
    draw_text(18, y + 8, 13, COL_INK, ALIGN_LEFT, 0, place_name(p));
    char key[24];
    snprintf(key, sizeof(key), "kind.%d", (int)A.fd.places[p].kind);
    draw_text(18, y + 28, 11, COL_INK2, ALIGN_LEFT, 0, T(key));
    draw_text(18, y + 52, 11, COL_INK2, ALIGN_LEFT, 0, T("place.price"));
    uint32_t price = story_place_price(&A.f, &A.fd, p);
    ui_draw_money(BOT_W - 22, y + 50, 14, A.f.money >= price ? COL_INK : COL_BERRY, ALIGN_RIGHT, price);
    if (A.f.story.discount == p) draw_text(18, y + 72, 11, COL_LEAF2, ALIGN_LEFT, 0, T("place.discount"));
    char buf[64];
    snprintf(buf, sizeof(buf), "%s %s", GLYPH_A, T("place.buy"));
    if (ui_button_tap(BOT_W / 2 - 80, SCR_H - 34, 160, 28, buf, true, A.f.money >= price)) ask_buy();
}

void place_bottom(void) {
    int p = A.place;
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(place_name(p));
    if (!A.f.places[p].owned) {
        bottom_buy(p);
        return;
    }
    const char *tabs[PAGE_COUNT] = {T("page.slots"), T("page.deposit"), T("page.upgrade")};
    int t = ui_tabs(4, CONTENT_Y, BOT_W - 8, tabs, PAGE_COUNT, A.page);
    if (t >= 0) A.page = (unsigned)t;
    switch (A.page) {
    case PAGE_SLOTS: bottom_slots(p); break;
    case PAGE_DEPOSIT: bottom_deposit(p); break;
    default: bottom_upgrade(p); break;
    }
}

// Schermo superiore: il luogo ingrandito con i Pokemon al lavoro.
void place_top(void) {
    int p = A.place;
    const farm_place *fp = &A.f.places[p];
    const fd_place *d = &A.fd.places[p];
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    char buf[128];
    draw_text(20, 16, 16, COL_INK, ALIGN_LEFT, 240, place_name(p));
    char key[24];
    snprintf(key, sizeof(key), "kind.%d", (int)d->kind);
    snprintf(buf, sizeof(buf), fp->owned ? "%s · %s %u" : "%s", T(key), T("mon.lv"), fp->level);
    draw_text(TOP_W - 20, 18, 12, COL_INK2, ALIGN_RIGHT, 0, buf);
    if (!fp->owned) {
        ui_text_wrap(20, 50, TOP_W - 40, 12, COL_INK2, T("place.for_sale_long"));
        return;
    }
    float y = 42;
    if (d->kind == PLACE_LAB && fp->choice >= 0) {
        const fd_recipe *r = &A.fd.recipes[fp->choice];
        snprintf(buf, sizeof(buf), "%s: %u× %s", T("place.recipe"), r->qty, res_name(r->product));
        draw_text(20, y, 12, COL_INK, ALIGN_LEFT, 360, buf);
        y += 18;
        float x = 20;
        for (unsigned i = 0; i < r->n_in; i++) {
            ui_res_icon(x, y, 16, &A.fd, r->in[i].res);
            snprintf(buf, sizeof(buf), "%u/%u", (unsigned)farm_stock_count(&A.f.stock, r->in[i].res), r->in[i].qty);
            x += 20 + draw_text(x + 20, y + 1, 11,
                                farm_stock_count(&A.f.stock, r->in[i].res) >= r->in[i].qty ? COL_INK : COL_BERRY,
                                ALIGN_LEFT, 0, buf);
            x += 12;
        }
        y += 22;
        ui_bar(20, y, 220, 8, r->hours > 0 ? fp->progress / r->hours : 0, COL_SUN);
        snprintf(buf, sizeof(buf), T("place.queue"), lab_queue_len(&A.f, p));
        draw_text(250, y - 3, 11, COL_INK2, ALIGN_LEFT, 0, buf);
        y += 16;
        if (fp->broken) {
            draw_text(20, y, 12, COL_BERRY, ALIGN_LEFT, 360, T("place.broken"));
            y += 18;
        }
    } else if (d->kind == PLACE_FIELD && fp->choice >= 0) {
        snprintf(buf, sizeof(buf), "%s: %s", T("place.produces"), res_name(fp->choice));
        draw_text(20, y, 12, COL_INK, ALIGN_LEFT, 360, buf);
        y += 20;
    }
    // Lavoratori.
    float x = 20;
    unsigned shown = 0;
    for (unsigned i = 0; i < A.f.mon_count && shown < 6; i++) {
        const farm_mon *m = &A.f.mons[i];
        if (m->place != p) continue;
        const gd_species *sp = gd_species_get(&A.gd, m->species);
        uint8_t types[2] = {sp ? sp->types[0] : 0, sp ? sp->types[1] : 0};
        draw_mon(x, y + 4, 56, 56, (disc_inset){0.1f, 0.1f, 0.1f}, farm_mon_is_egg(m) ? 0 : m->species, types,
                 (m->flags & FARM_MON_SHINY) != 0, MON_ICON, mon_name(m));
        draw_text(x + 28, y + 62, 10, COL_INK, ALIGN_CENTER, 58, mon_name(m));
        ui_bar(x + 6, y + 76, 44, 5, m->energy / FARM_ENERGY_MAX, m->energy < 30 ? COL_BERRY : COL_LEAF);
        if (m->slot == FARM_GUARD_SLOT) draw_text(x + 28, y + 84, 9, COL_WOOD, ALIGN_CENTER, 0, T("slot.guard"));
        x += 60;
        shown++;
    }
    if (!shown) draw_text(20, y + 10, 12, COL_INK2, ALIGN_LEFT, 360, T("place.no_workers"));
    // Aiuto dei comandi.
    draw_text(TOP_W / 2, SCR_H - 26, 10, COL_INK2, ALIGN_CENTER, TOP_W - 40, T("place.help"));
}

// --- Scelta di un Pokemon -----------------------------------------------------------

static ui_list g_pick;
static uint16_t g_pick_v[300];
static unsigned g_pick_n;
static int g_pick_sort;
static const monlist_sort SORTS[] = {MON_SORT_RATE, MON_SORT_LEVEL, MON_SORT_JOB, MON_SORT_ENERGY, MON_SORT_MOOD};
#define PICK_ROW 26
#define PICK_Y (CONTENT_Y + 24)
#define PICK_VISIBLE 6

static void pick_build(void) {
    monlist_filter flt;
    monlist_filter_none(&flt);
    if (A.pick_slot == FARM_GUARD_SLOT) flt.no_eggs = true;
    g_pick_n = monlist_build(&A.f, &A.fd, &A.gd, &flt, SORTS[g_pick_sort], A.place, true, A.f.last_seen, g_pick_v, 300);
    // Fuori quelli in viaggio: non possono lavorare.
    unsigned w = 0;
    for (unsigned k = 0; k < g_pick_n; k++)
        if (!farm_mon_is_away(&A.f.mons[g_pick_v[k]])) g_pick_v[w++] = g_pick_v[k];
    g_pick_n = w;
    ui_list_fix(&g_pick, (int)g_pick_n, PICK_VISIBLE);
}

static void pick_assign(unsigned mon) {
    int p = A.place;
    unsigned slot = (unsigned)A.pick_slot;
    int occupant = slot == FARM_GUARD_SLOT ? farm_guard_of(&A.f, p) : farm_slot_mon(&A.f, p, slot);
    if (occupant >= 0 && (unsigned)occupant != mon) farm_unassign(&A.f, (unsigned)occupant);
    farm_assign_result r = farm_assign(&A.f, &A.fd, mon, p, slot);
    if (r == ASSIGN_OK) {
        ui_toast(T("pick.done"), mon_name(&A.f.mons[mon]), place_name(p));
        app_changed(false);
        app_go(SCR_PLACE);
    } else {
        char key[24];
        snprintf(key, sizeof(key), "assign.%d", (int)r);
        ui_toast("%s", T(key));
    }
}

void pick_input(void) {
    static screen_id last;
    if (last != SCR_PICK) g_pick.sel = g_pick.top = 0;
    last = A.scr;
    pick_build();
    if (IN.down & KEY_B) {
        last = SCR_HOME;
        app_go(SCR_PLACE);
        return;
    }
    if (IN.down & KEY_Y) {
        g_pick_sort = (g_pick_sort + 1) % (int)(sizeof(SORTS) / sizeof(SORTS[0]));
        pick_build();
    }
    ui_list_keys(&g_pick, (int)g_pick_n, PICK_VISIBLE);
    if ((IN.down & KEY_A) && g_pick_n) {
        last = SCR_HOME;
        pick_assign(g_pick_v[g_pick.sel]);
        return;
    }
    int t = ui_list_touch(&g_pick, 0, PICK_Y, BOT_W - 8, PICK_ROW, PICK_VISIBLE, (int)g_pick_n);
    if (t >= 0) {
        if (t == g_pick.sel) {
            last = SCR_HOME;
            pick_assign(g_pick_v[t]);
        } else {
            g_pick.sel = t;
        }
    }
}

void pick_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    char title[96];
    snprintf(title, sizeof(title), T("pick.title"), place_name(A.place));
    draw_section_title(title);
    char key[24], buf[96];
    snprintf(key, sizeof(key), "sort.%d", g_pick_sort);
    snprintf(buf, sizeof(buf), GLYPH_Y " %s: %s", T("ui.sort"), T(key));
    draw_text(8, CONTENT_Y + 4, 11, COL_PAPER, ALIGN_LEFT, 0, buf);
    if (!g_pick_n) {
        draw_text(BOT_W / 2, 120, 12, COL_PAPER, ALIGN_CENTER, BOT_W - 20, T("pick.none"));
        return;
    }
    for (int r = 0; r < PICK_VISIBLE && g_pick.top + r < (int)g_pick_n; r++) {
        int i = g_pick.top + r;
        const farm_mon *m = &A.f.mons[g_pick_v[i]];
        float y = PICK_Y + r * PICK_ROW;
        bool sel = i == g_pick.sel;
        draw_panel(4, y, BOT_W - 16, PICK_ROW - 2, 5, sel ? COL_SUN : COL_PAPER, COL_WOOD2, 1);
        snprintf(buf, sizeof(buf), "%s%s  %s%u", (m->flags & FARM_MON_FAVORITE) ? "* " : "", mon_name(m), T("mon.lv"),
                 m->level);
        draw_text(10, y + 5, 11, COL_INK, ALIGN_LEFT, 130, buf);
        ui_bar(146, y + 9, 46, 6, m->energy / FARM_ENERGY_MAX, m->energy < 30 ? COL_BERRY : COL_LEAF);
        if (m->place >= 0) draw_text(198, y + 6, 9, COL_INK2, ALIGN_LEFT, 56, place_name(m->place));
        if (!farm_mon_is_egg(m)) {
            float rate = monlist_rate_in(&A.f, &A.fd, &A.gd, g_pick_v[i], A.place, A.f.last_seen);
            snprintf(buf, sizeof(buf), "%.1f/%s", rate, T("ui.hour"));
            draw_text(BOT_W - 16, y + 5, 11, COL_LEAF2, ALIGN_RIGHT, 0, buf);
        }
    }
    ui_scrollbar(BOT_W - 8, PICK_Y, PICK_VISIBLE * PICK_ROW, (unsigned)g_pick.top, PICK_VISIBLE, g_pick_n);
}

void pick_top(void) {
    if (g_pick_n) mon_card_top(g_pick_v[g_pick.sel], A.place);
    else {
        ui_wood_bg();
        ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    }
}

// --- Scheda di un Pokemon -----------------------------------------------------------

void mon_card_top(int mon, int place) {
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    if (mon < 0 || (unsigned)mon >= A.f.mon_count) return;
    const farm_mon *m = &A.f.mons[mon];
    const gd_species *sp = gd_species_get(&A.gd, m->species);
    uint8_t types[2] = {sp ? sp->types[0] : 0, sp ? sp->types[1] : 0};
    bool egg = farm_mon_is_egg(m);
    draw_mon(18, 20, 96, 96, (disc_inset){0.12f, 0.08f, 0.04f}, egg ? 0 : m->species, types,
             (m->flags & FARM_MON_SHINY) != 0, MON_FRONT, mon_name(m));
    char buf[128];
    draw_text(126, 18, 16, COL_INK, ALIGN_LEFT, 250, mon_name(m));
    if (egg) {
        draw_text(126, 42, 12, COL_INK2, ALIGN_LEFT, 250, T("mon.egg_info"));
        return;
    }
    const char *spn = gd_species_name(&A.gd, m->species);
    snprintf(buf, sizeof(buf), "%s · %s%u · %s", spn ? spn : "?", T("mon.lv"), m->level, pk_nature_name(farm_mon_nature(m)));
    draw_text(126, 40, 11, COL_INK2, ALIGN_LEFT, 250, buf);
    draw_type_icon(126, 58, types[0], ICON_TYPE18);
    if (types[1] != types[0]) draw_type_icon(148, 58, types[1], ICON_TYPE18);
    snprintf(buf, sizeof(buf), "%s %d%%", T("mon.energy"), (int)m->energy);
    draw_text(176, 58, 11, COL_INK, ALIGN_LEFT, 0, buf);
    ui_bar(262, 62, 110, 8, m->energy / FARM_ENERGY_MAX, m->energy < 30 ? COL_BERRY : COL_LEAF);
    snprintf(buf, sizeof(buf), "%s %u · %s %u%%", T("mon.friendship"), m->friendship, T("mon.boredom"),
             farm_mon_boredom(m, A.f.last_seen));
    draw_text(126, 80, 11, COL_INK2, ALIGN_LEFT, 250, buf);
    if (place >= 0) {
        unsigned job = farm_job_level(farm_job_points(&A.f, m->pid, m->otid, place));
        float rate = monlist_rate_in(&A.f, &A.fd, &A.gd, (unsigned)mon, place, A.f.last_seen);
        snprintf(buf, sizeof(buf), T("mon.in_place"), place_name(place), job, rate);
        draw_text(126, 98, 11, COL_INK, ALIGN_LEFT, 250, buf);
    }
    // Tratti.
    uint32_t tr = farm_traits(m->pid);
    float y = 128;
    draw_text(20, y, 11, COL_WOOD, ALIGN_LEFT, 0, T("mon.traits"));
    float x = 90;
    for (unsigned b = 0; b < 32; b++) {
        if (!(tr >> b & 1)) continue;
        char tkey[16];
        snprintf(tkey, sizeof(tkey), "trait.%u", b);
        const char *name = T(tkey);
        if (!strcmp(name, tkey)) name = farm_trait_name(b);
        if (!name) continue;
        float w = draw_text_width(10, name) + 10;
        if (x + w > TOP_W - 20) {
            x = 90;
            y += 18;
        }
        ui_tag(x, y - 1, w, 16, COL_PAPER2);
        draw_text(x + 5, y, 10, COL_INK, ALIGN_LEFT, 0, name);
        x += w + 4;
    }
    if (!tr) draw_text(90, y, 10, COL_INK2, ALIGN_LEFT, 0, "-");
    y += 22;
    if (m->tool >= 0) {
        snprintf(buf, sizeof(buf), "%s: %s", T("mon.tool"), res_name(m->tool));
        draw_text(20, y, 11, COL_INK, ALIGN_LEFT, 360, buf);
        y += 18;
    }
    if (m->place >= 0 && m->place != place) {
        snprintf(buf, sizeof(buf), T("mon.works_in"), place_name(m->place));
        draw_text(20, y, 11, COL_INK2, ALIGN_LEFT, 360, buf);
    }
}
