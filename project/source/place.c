// place.c - sezione Fattoria: miniatura della mappa, assegnazione automatica, Fine
// giornata, dettaglio di un luogo a pagine e scelta dei Pokemon per i posti.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "audio.h"
#include "autoassign.h"
#include "build.h"
#include "endday.h"
#include "lab.h"
#include "lang.h"
#include "legacy.h"
#include "market.h"
#include "lists.h"
#include "story.h"
#include "nursery.h"
#include "pixart.h"
#include "services.h"
#include "town.h"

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
    audio_play(r.sold_units ? SFX_SELL : SFX_COLLECT);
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
        app_collect_all();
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
        app_collect_all();
    }
    if (ui_button_tap(16 + w, y, w, 26, T("farm.auto"), false, true)) autoassign_ask();
}

// --- Dettaglio di un luogo ----------------------------------------------------------

enum { PAGE_SLOTS = 0, PAGE_DEPOSIT, PAGE_QUEUE, PAGE_TRY, PAGE_MANAGE, PAGE_UPGRADE, PAGE_COUNT };
static int g_sel = -1;      // -1 = riga della scelta, 0..n-1 posti, n = guardia

static bool service_manage(int p);

// Pagine del luogo: i servizi non hanno deposito. A.page e' l'indice in questa lista.
static unsigned page_list(int p, unsigned *out) {
    unsigned n = 0;
    out[n++] = PAGE_SLOTS;
    if (A.fd.places[p].kind != PLACE_SERVICE) out[n++] = PAGE_DEPOSIT;
    if (A.fd.places[p].kind == PLACE_LAB) out[n++] = PAGE_QUEUE, out[n++] = PAGE_TRY;
    if (service_manage(p)) out[n++] = PAGE_MANAGE;
    out[n++] = PAGE_UPGRADE;
    return n;
}
static unsigned page_now(int p) {
    unsigned v[PAGE_COUNT], n = page_list(p, v);
    if (A.page >= n) A.page = 0;
    return v[A.page];
}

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

// Geometria delle caselle dei posti: due colonne (nella Pensione e nella Scuola una riga
// per coppia). Senza la riga della scelta partono piu' in alto; con tante righe si
// abbassano, cosi' entrano tutte nello schermo.
#define SLOT_W 148
static float g_slot_y, g_slot_h;
static void slot_layout(int p) {
    unsigned n = slot_count(p) + (has_guard(p) ? 1 : 0), rows = (n + 1) / 2;
    g_slot_y = has_choice(p) ? CONTENT_Y + 54 : CONTENT_Y + 28;
    g_slot_h = 32;
    if (rows && g_slot_y + rows * (g_slot_h + 4) > SCR_H - 2) g_slot_h = (SCR_H - 2 - g_slot_y) / rows - 4;
}
static void slot_rect(int k, float *x, float *y) {
    *x = 8 + (k % 2) * (SLOT_W + 8);
    *y = g_slot_y + (k / 2) * (g_slot_h + 4);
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
    if (n) {
        audio_play(SFX_COLLECT);
        app_changed(false);
    }
}

// --- Pagine Coda, Prova e Gestione (fase 11) ---------------------------------------------
// Coda e Prova per i laboratori; Gestione per i servizi che si comandano a mano (Scuola,
// Bancarella, Museo, Molo). Righe da toccare o da scegliere con la croce: A le usa,
// sinistra e destra cambiano la scelta di una riga con le frecce.

#define ROW_H 24
static int g_row;           // riga scelta nelle pagine Coda, Prova e Gestione
static ui_list g_rl;        // lista delle risorse (Museo, Molo, scelta per la Bancarella)
static bool g_stall_pick;   // Bancarella: si sceglie cosa mettere in un posto libero

static void page_head(const char *text, u32 col) {
    // Sul legno: il testo normale chiaro, gli avvisi in colore.
    if (col == COL_INK) col = COL_PAPER;
    if (col == COL_LEAF2) col = COL_SUN;
    draw_text(14, CONTENT_Y + 26, 11, col, ALIGN_LEFT, BOT_W - 28, text);
}

// Riga con le frecce: -1/+1 frecce toccate, 2 centro toccato, 0 nulla.
static int arrow_row(float x, float y, float w, bool sel, const char *text) {
    draw_panel(x, y, w, ROW_H - 2, 6, sel ? COL_SUN : COL_PAPER, COL_WOOD2, sel ? 2 : 1);
    draw_text(x + w / 2, y + 4, 12, COL_INK, ALIGN_CENTER, w - 64, text);
    draw_text(x + 10, y + 3, 13, COL_WOOD, ALIGN_CENTER, 0, "<");
    draw_text(x + w - 10, y + 3, 13, COL_WOOD, ALIGN_CENTER, 0, ">");
    if (ui_tap(x, y, 30, ROW_H - 2)) return -1;
    if (ui_tap(x + w - 30, y, 30, ROW_H - 2)) return 1;
    if (ui_tap(x + 30, y, w - 60, ROW_H - 2)) return 2;
    return 0;
}

static bool plain_row(float y, bool sel, u32 fill) {
    draw_panel(8, y, BOT_W - 16, ROW_H - 2, 6, sel ? COL_SUN : fill, COL_WOOD2, sel ? 2 : 1);
    return ui_tap(8, y, BOT_W - 16, ROW_H - 2);
}

static void lab_toast(lab_result r) {
    char key[24];
    snprintf(key, sizeof(key), "labst.%d", (int)r);
    ui_toast("%s", T(key));
}

// Risorse in magazzino, in ordine, che passano il filtro.
typedef bool (*res_filter)(int res);
static unsigned stock_res(int16_t *out, unsigned max, res_filter ok) {
    unsigned n = 0;
    for (unsigned r = 0; r < A.fd.res_count && n < max; r++)
        if (farm_stock_count(&A.f.stock, (int)r) && (!ok || ok((int)r))) out[n++] = (int16_t)r;
    return n;
}

// --- Coda ---

static int16_t g_qadd = -1; // ricetta da aggiungere

static unsigned queue_rows(int p) {
    unsigned len = lab_queue_len(&A.f, p);
    return len + (len < legacy_lab_queue(&A.f) ? 1u : 0u);
}

static void queue_cycle(int p, int dir) {
    int16_t v[96];
    unsigned n = choices(p, v, 96);
    if (!n) {
        g_qadd = -1;
        return;
    }
    int cur = -1;
    for (unsigned k = 0; k < n; k++)
        if (v[k] == g_qadd) cur = (int)k;
    if (cur < 0) cur = 0, dir = 0;
    g_qadd = v[(cur + dir + (int)n) % (int)n];
}

static void queue_add(int p) {
    if (g_qadd < 0 || !farm_choice_ok(&A.f, &A.fd, p, g_qadd)) queue_cycle(p, 0);
    if (g_qadd < 0) return;
    lab_result r = lab_queue_add(&A.f, &A.fd, p, g_qadd);
    if (r != LAB_OK) {
        lab_toast(r);
        return;
    }
    ui_toast(T("queue.added"), res_name(A.fd.recipes[g_qadd].product));
    g_row = (int)lab_queue_len(&A.f, p); // resta sulla riga "Aggiungi" (o l'ultima, a coda piena)
    app_changed(false);
}

static void queue_remove(int p, unsigned k) {
    int r = A.f.places[p].queue[k];
    if (r < 0 || !lab_queue_remove(&A.f, p, k)) return;
    ui_toast(T("queue.removed"), res_name(A.fd.recipes[r].product));
    app_changed(false);
}

static void queue_use(int p, int row, int dir) {
    unsigned len = lab_queue_len(&A.f, p);
    if (row < (int)len) {
        if (!dir) queue_remove(p, (unsigned)row);
    } else if (dir) {
        queue_cycle(p, dir);
    } else {
        queue_add(p);
    }
}

static void bottom_queue(int p) {
    const farm_place *fp = &A.f.places[p];
    unsigned len = lab_queue_len(&A.f, p), max = legacy_lab_queue(&A.f), rows = queue_rows(p);
    if (g_row >= (int)rows) g_row = (int)rows - 1;
    if (g_row < 0) g_row = 0;
    if (g_qadd < 0 || !farm_choice_ok(&A.f, &A.fd, p, g_qadd)) queue_cycle(p, 0);
    char buf[128];
    snprintf(buf, sizeof(buf), T("queue.now"), fp->choice >= 0 ? res_name(A.fd.recipes[fp->choice].product)
                                                                : T("place.no_choice"), len, max);
    page_head(buf, COL_INK);
    float y = CONTENT_Y + 42;
    for (unsigned k = 0; k < len; k++, y += ROW_H) {
        const fd_recipe *rc = &A.fd.recipes[fp->queue[k]];
        bool tap = plain_row(y, g_row == (int)k, COL_PAPER);
        ui_res_icon(16, y + 3, 16, &A.fd, rc->product);
        snprintf(buf, sizeof(buf), "%u. %s \u00d7%u", k + 1, res_name(rc->product), (unsigned)rc->qty);
        draw_text(38, y + 4, 12, COL_INK, ALIGN_LEFT, 200, buf);
        draw_text(BOT_W - 16, y + 5, 10, COL_BERRY, ALIGN_RIGHT, 0, T("queue.tap_remove"));
        if (tap) g_row = (int)k, queue_use(p, (int)k, 0);
    }
    if (len < max) {
        snprintf(buf, sizeof(buf), T("queue.add"), g_qadd >= 0 ? res_name(A.fd.recipes[g_qadd].product) : "-");
        int t = arrow_row(8, y, BOT_W - 16, g_row == (int)len, buf);
        if (t) g_row = (int)len, queue_use(p, (int)len, t == 2 ? 0 : t);
        y += ROW_H;
    } else {
        draw_text(BOT_W / 2, y + 4, 11, COL_BERRY, ALIGN_CENTER, 0, T("labst.7"));
        y += ROW_H;
    }
    ui_text_wrap(14, y + 2, BOT_W - 28, 10, COL_PAPER2, T("queue.help"));
}

// --- Prova ---

static int16_t g_try_res[FD_RECIPE_IN] = {-1, -1, -1, -1};
static uint8_t g_try_qty[FD_RECIPE_IN] = {1, 1, 1, 1};
static int g_try_row;       // ingrediente di cui si sceglie la quantita'

static void try_cycle(int k, int dir) {
    int16_t v[256];
    unsigned n = stock_res(v, 256, NULL);
    // Giro: nessuno, poi le risorse in magazzino.
    int cur = -1;
    for (unsigned i = 0; i < n; i++)
        if (v[i] == g_try_res[k]) cur = (int)i;
    int next = cur + dir;
    if (next < -1) next = (int)n - 1;
    if (next >= (int)n) next = -1;
    g_try_res[k] = next < 0 ? -1 : v[next];
    g_try_qty[k] = 1;
}

static const uint8_t TRY_QTYS[] = {1, 2, 3, 4, 5, 6, 8, 10};
#define NTRY_QTYS (sizeof(TRY_QTYS) / sizeof(TRY_QTYS[0]))
static void try_qty_done(int choice, void *ctx) {
    (void)ctx;
    if (choice >= 0 && choice < (int)NTRY_QTYS) g_try_qty[g_try_row] = TRY_QTYS[choice];
}
static void try_qty_ask(int k) {
    if (g_try_res[k] < 0) return;
    g_try_row = k;
    static char items[NTRY_QTYS][16];
    const char *ptr[NTRY_QTYS];
    bool en[NTRY_QTYS];
    uint32_t have = farm_stock_count(&A.f.stock, g_try_res[k]);
    for (unsigned i = 0; i < NTRY_QTYS; i++) {
        snprintf(items[i], sizeof(items[i]), "\u00d7%u", (unsigned)TRY_QTYS[i]);
        ptr[i] = items[i];
        en[i] = TRY_QTYS[i] <= have;
    }
    ui_menu(T("try.qty"), ptr, NTRY_QTYS, en, try_qty_done, NULL);
}

static unsigned try_amounts(fd_amount *in) {
    unsigned n = 0;
    for (unsigned k = 0; k < FD_RECIPE_IN; k++) {
        if (g_try_res[k] < 0) continue;
        unsigned j = 0;
        while (j < n && in[j].res != g_try_res[k]) j++;
        if (j == n) in[n].res = g_try_res[k], in[n].qty = 0, n++;
        in[j].qty = (uint8_t)(in[j].qty + g_try_qty[k]);
    }
    return n;
}

static void try_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    fd_amount in[FD_RECIPE_IN];
    unsigned n = try_amounts(in);
    int secret = -1, ing = -1;
    lab_result r = lab_try(&A.f, &A.fd, A.place, in, n, &secret, &ing);
    int rc = secret >= 0 ? lab_secret_recipe(&A.fd, (unsigned)secret) : -1;
    switch (r) {
    case LAB_FOUND:
        ui_toast(T("try.found"), rc >= 0 ? res_name(A.fd.recipes[rc].product) : "?");
        audio_play(SFX_COLLECT);
        break;
    case LAB_HINT:
        ui_toast(T("try.hint"), rc >= 0 && ing >= 0 ? res_name(A.fd.recipes[rc].in[ing].res) : "?");
        break;
    case LAB_NOTHING: ui_toast("%s", T("try.nothing")); break;
    default: lab_toast(r); return;
    }
    // Gli ingredienti finiti spariscono dalle righe.
    for (unsigned k = 0; k < FD_RECIPE_IN; k++)
        if (g_try_res[k] >= 0 && farm_stock_count(&A.f.stock, g_try_res[k]) < g_try_qty[k]) g_try_res[k] = -1;
    app_changed(false);
}

static void try_ask(void) {
    fd_amount in[FD_RECIPE_IN];
    if (!try_amounts(in)) {
        ui_toast("%s", T("try.pick"));
        return;
    }
    ui_confirm(T("try.ask"), try_done, NULL);
}

// Ricette segrete di questo laboratorio ancora da scoprire.
static unsigned try_left(int p) {
    unsigned n = 0;
    for (unsigned s = 0; s < A.fd.secret_count; s++) {
        int r = lab_secret_recipe(&A.fd, s);
        if (r >= 0 && A.fd.recipes[r].place == p && !lab_secret_known(&A.f, s)) n++;
    }
    return n;
}

static void try_use(int row, int dir) {
    if (row >= FD_RECIPE_IN) {
        if (!dir) try_ask();
    } else if (dir) {
        try_cycle(row, dir);
    } else {
        try_qty_ask(row);
    }
}

static void bottom_try(int p) {
    if (g_row > FD_RECIPE_IN) g_row = FD_RECIPE_IN;
    if (g_row < 0) g_row = 0;
    char buf[160];
    unsigned left = try_left(p);
    if (left) snprintf(buf, sizeof(buf), T("try.head"), left);
    else snprintf(buf, sizeof(buf), "%s", T("try.none_left"));
    page_head(buf, left ? COL_INK : COL_LEAF2);
    float y = CONTENT_Y + 42;
    for (int k = 0; k < FD_RECIPE_IN; k++, y += ROW_H) {
        int res = g_try_res[k];
        if (res >= 0 && !farm_stock_count(&A.f.stock, res)) g_try_res[k] = -1, res = -1;
        snprintf(buf, sizeof(buf), "%d. %s", k + 1, res >= 0 ? res_name(res) : T("try.empty"));
        int t = arrow_row(8, y, 226, g_row == k, buf);
        if (t) g_row = k, try_use(k, t == 2 ? 0 : t);
        // Quantita': tocca per sceglierla.
        uint32_t have = res >= 0 ? farm_stock_count(&A.f.stock, res) : 0;
        draw_panel(238, y, BOT_W - 246, ROW_H - 2, 6, COL_PAPER2, COL_WOOD2, 1);
        if (res >= 0) {
            snprintf(buf, sizeof(buf), "\u00d7%u / %u", (unsigned)g_try_qty[k], (unsigned)have);
            draw_text(238 + (BOT_W - 246) / 2, y + 5, 10, have >= g_try_qty[k] ? COL_INK : COL_BERRY, ALIGN_CENTER,
                      0, buf);
            if (ui_tap(238, y, BOT_W - 246, ROW_H - 2)) g_row = k, try_qty_ask(k);
        }
    }
    snprintf(buf, sizeof(buf), "%s %s", GLYPH_A, T("try.button"));
    if (ui_button_tap(BOT_W / 2 - 70, y, 140, 24, buf, g_row == FD_RECIPE_IN, left > 0)) g_row = FD_RECIPE_IN,
                                                                                         try_ask();
    y += 28;
    // Indizi gia' trovati: gli ingredienti svelati delle ricette ancora segrete.
    for (unsigned s = 0; s < A.fd.secret_count && y + 12 < SCR_H; s++) {
        int r = lab_secret_recipe(&A.fd, s);
        if (r < 0 || A.fd.recipes[r].place != p || lab_secret_known(&A.f, s) || !A.f.secret_hints[s]) continue;
        const fd_recipe *rc = &A.fd.recipes[r];
        size_t len = (size_t)snprintf(buf, sizeof(buf), "%s ", T("try.clue"));
        for (unsigned j = 0; j < rc->n_in && len < sizeof(buf); j++)
            len += (size_t)snprintf(buf + len, sizeof(buf) - len, "%s%s", j ? " + " : "",
                                    A.f.secret_hints[s] >> j & 1 ? res_name(rc->in[j].res) : "?");
        draw_text(14, y, 10, COL_PAPER, ALIGN_LEFT, BOT_W - 28, buf);
        y += 13;
    }
}

// --- Gestione dei servizi ---

static bool service_manage(int p) {
    const char *key = A.fd.places[p].key;
    return !strcmp(key, "scuola") || !strcmp(key, "bancarella") || !strcmp(key, "museo") || !strcmp(key, "molo");
}

// Scuola: un mestiere per coppia, fra i campi e i laboratori comprati.
static void school_cycle(unsigned pair, int dir) {
    int cur = A.f.sv.school_place[pair], n = (int)A.fd.place_count;
    for (int i = 0; i <= n; i++) {
        cur += dir;
        if (cur >= n) cur = -1;
        if (cur < -1) cur = n - 1;
        if (cur < 0 || (A.f.places[cur].owned && A.fd.places[cur].kind != PLACE_SERVICE)) break;
    }
    serv_status st = services_school_set(&A.f, &A.fd, pair, cur);
    if (st != SERV_OK) srv_toast(st);
    else app_changed(false);
}

static unsigned school_pairs(int p) {
    unsigned n = A.f.places[p].level;
    return n > FD_MAX_LEVEL ? FD_MAX_LEVEL : n;
}

static void bottom_school(int p) {
    unsigned n = school_pairs(p);
    if (g_row >= (int)n) g_row = (int)n - 1;
    if (g_row < 0) g_row = 0;
    page_head(T("school.head"), COL_INK);
    float y = CONTENT_Y + 42;
    char buf[96], a[24];
    for (unsigned k = 0; k < n && y + ROW_H < SCR_H; k++, y += ROW_H) {
        int pl = A.f.sv.school_place[k];
        snprintf(a, sizeof(a), T("slot.pair"), k + 1);
        snprintf(buf, sizeof(buf), "%s: %s", a, pl >= 0 ? place_name(pl) : T("school.none"));
        int t = arrow_row(8, y, BOT_W - 16, g_row == (int)k, buf);
        if (t) g_row = (int)k;
        if (t == -1 || t == 1) school_cycle(k, t);
        if (t == 2) school_cycle(k, 1);
    }
}

// Bancarella: i posti, e la scelta di cosa vendere in quelli liberi.
static unsigned stall_rows(void) {
    unsigned n = services_stall_slots(&A.f, &A.fd);
    return n > FARM_STALLS ? FARM_STALLS : n;
}
static void stall_menu_done(int choice, void *ctx) {
    unsigned k = (unsigned)(intptr_t)ctx;
    int res = A.f.sv.stalls[k].res;
    if (res < 0) return;
    if (choice == 0) {
        srv_stall_ask(res);
    } else if (choice == 1) {
        serv_status st = services_stall_set(&A.f, &A.fd, k, -1, 0);
        if (st != SERV_OK) {
            srv_toast(st);
            return;
        }
        ui_toast(T("stall.removed"), res_name(res));
        app_changed(false);
    }
}
static void stall_use(unsigned k) {
    int res = A.f.sv.stalls[k].res;
    if (res < 0) {
        g_stall_pick = true;
        g_rl.sel = g_rl.top = 0;
        return;
    }
    const char *items[2] = {T("stall.keep"), T("stall.remove")};
    ui_menu(res_name(res), items, 2, NULL, stall_menu_done, (void *)(intptr_t)k);
}

static void bottom_stall(void) {
    unsigned n = stall_rows();
    if (g_row >= (int)n) g_row = (int)n - 1;
    if (g_row < 0) g_row = 0;
    char buf[96];
    snprintf(buf, sizeof(buf), T("stall.head"), n);
    page_head(buf, COL_INK);
    float y = CONTENT_Y + 42;
    for (unsigned k = 0; k < n && y + ROW_H < SCR_H; k++, y += ROW_H) {
        const farm_stall *s = &A.f.sv.stalls[k];
        bool tap = plain_row(y, g_row == (int)k, s->res >= 0 ? COL_PAPER : COL_PAPER2);
        if (s->res >= 0) {
            ui_res_icon(16, y + 3, 16, &A.fd, s->res);
            draw_text(38, y + 4, 12, COL_INK, ALIGN_LEFT, 140, res_name(s->res));
            uint32_t have = farm_stock_count(&A.f.stock, s->res);
            snprintf(buf, sizeof(buf), T("stall.row"), (unsigned)s->keep, (unsigned)have);
            draw_text(BOT_W - 16, y + 5, 10, have > s->keep ? COL_LEAF2 : COL_BERRY, ALIGN_RIGHT, 0, buf);
        } else {
            draw_text(BOT_W / 2, y + 5, 11, COL_INK2, ALIGN_CENTER, 0, T("stall.free"));
        }
        if (tap) g_row = (int)k, stall_use(k);
    }
}

// Lista di risorse del magazzino (Museo, Molo, scelta per la Bancarella).
enum { RL_STALL, RL_MUSEUM, RL_SHIP };
#define RL_ROW 20
static bool rl_stall(int res) { return market_sells(&A.fd, res); }
static bool rl_museum(int res) { return services_museum_accepts(&A.fd, res); }
static int rl_kind(int p) {
    const char *key = A.fd.places[p].key;
    return !strcmp(key, "museo") ? RL_MUSEUM : !strcmp(key, "molo") ? RL_SHIP : RL_STALL;
}
static unsigned rl_build(int kind, int16_t *v, unsigned max) {
    return stock_res(v, max, kind == RL_MUSEUM ? rl_museum : rl_stall);
}
static int rl_visible(void) { return (int)((SCR_H - (CONTENT_Y + 42) - 4) / RL_ROW); }

static void museum_done(int choice, void *ctx) {
    int res = (int)(intptr_t)ctx;
    if (choice == 0) srv_museum_give(res, 1);
    else if (choice == 1) srv_museum_give(res, farm_stock_count(&A.f.stock, res));
}
static void rl_use(int kind, int res) {
    if (kind == RL_STALL) {
        g_stall_pick = false;
        srv_stall_ask(res);
    } else if (kind == RL_SHIP) {
        srv_ship_ask(res);
    } else {
        static char all[48];
        snprintf(all, sizeof(all), T("srv.museum_all"), (unsigned)farm_stock_count(&A.f.stock, res));
        const char *items[2] = {T("srv.museum1"), all};
        bool en[2] = {true, farm_stock_count(&A.f.stock, res) > 1};
        ui_menu(res_name(res), items, 2, en, museum_done, (void *)(intptr_t)res);
    }
}

static void bottom_rl(int kind) {
    char buf[96];
    if (kind == RL_MUSEUM) {
        snprintf(buf, sizeof(buf), T("museum.head"), A.f.sv.museum_n);
        page_head(buf, COL_INK);
    } else if (kind == RL_SHIP) {
        unsigned left = services_ships_left(&A.f, &A.fd, A.f.last_seen);
        snprintf(buf, sizeof(buf), T("ship.head"), left, services_ships_week(&A.f, &A.fd));
        page_head(buf, left ? COL_INK : COL_BERRY);
    } else {
        page_head(T("stall.pick"), COL_INK);
    }
    int16_t v[256];
    int n = (int)rl_build(kind, v, 256), vis = rl_visible();
    ui_list_fix(&g_rl, n, vis);
    float y = CONTENT_Y + 42;
    if (!n) {
        ui_paper(8, y, BOT_W - 16, 40);
        ui_text_wrap(18, y + 8, BOT_W - 36, 11, COL_INK2, T("rl.empty"));
        return;
    }
    ui_paper(8, y - 2, BOT_W - 16, vis * RL_ROW + 4);
    for (int i = g_rl.top; i < n && i < g_rl.top + vis; i++) {
        float ry = y + (i - g_rl.top) * RL_ROW;
        int res = v[i];
        if (i == g_rl.sel) draw_panel(10, ry, BOT_W - 20, RL_ROW, 4, COL_SUN, COL_SUN, 0);
        ui_res_icon(16, ry + 2, 16, &A.fd, res);
        draw_text(38, ry + 3, 11, COL_INK, ALIGN_LEFT, 150, res_name(res));
        if (kind == RL_MUSEUM && !services_museum_has(&A.f, res))
            draw_text(BOT_W - 70, ry + 4, 9, COL_LEAF2, ALIGN_RIGHT, 0, T("museum.new"));
        snprintf(buf, sizeof(buf), "\u00d7%u", (unsigned)farm_stock_count(&A.f.stock, res));
        draw_text(BOT_W - 18, ry + 3, 11, COL_INK, ALIGN_RIGHT, 0, buf);
    }
    if (g_rl.top > 0) draw_text(BOT_W - 12, y - 4, 9, COL_WOOD, ALIGN_RIGHT, 0, "\u25b2");
    if (g_rl.top + vis < n) draw_text(BOT_W - 12, y + vis * RL_ROW - 8, 9, COL_WOOD, ALIGN_RIGHT, 0, "\u25bc");
    int t = ui_list_touch(&g_rl, 10, y, BOT_W - 20, RL_ROW, vis, n);
    if (t >= 0) g_rl.sel = t, rl_use(kind, v[t]);
}

static void bottom_manage(int p) {
    const char *key = A.fd.places[p].key;
    if (!strcmp(key, "scuola")) bottom_school(p);
    else if (!strcmp(key, "bancarella") && !g_stall_pick) bottom_stall();
    else bottom_rl(rl_kind(p));
}

// Croce e A nelle pagine nuove.
static void rows_keys(int count) {
    if (count <= 0) return;
    if (IN.down & KEY_DOWN) g_row = g_row + 1 < count ? g_row + 1 : 0;
    if (IN.down & KEY_UP) g_row = g_row > 0 ? g_row - 1 : count - 1;
}
static int row_dir(void) {
    return (IN.down & KEY_LEFT) ? -1 : (IN.down & KEY_RIGHT) ? 1 : (IN.down & KEY_A) ? 0 : 2;
}

static void manage_input(int p) {
    const char *key = A.fd.places[p].key;
    if (!strcmp(key, "scuola")) {
        rows_keys((int)school_pairs(p));
        int d = row_dir();
        if (d == -1 || d == 1) school_cycle((unsigned)g_row, d);
        else if (d == 0) school_cycle((unsigned)g_row, 1);
    } else if (!strcmp(key, "bancarella") && !g_stall_pick) {
        rows_keys((int)stall_rows());
        if ((IN.down & KEY_A) && g_row < (int)stall_rows()) stall_use((unsigned)g_row);
    } else {
        int kind = rl_kind(p);
        int16_t v[256];
        int n = (int)rl_build(kind, v, 256);
        ui_list_keys(&g_rl, n, rl_visible());
        if ((IN.down & KEY_A) && g_rl.sel < n) rl_use(kind, v[g_rl.sel]);
    }
}

void place_input(void) {
    int p = A.place;
    const farm_place *fp = &A.f.places[p];
    if ((IN.down & KEY_B) && g_stall_pick) {
        g_stall_pick = false;
        return;
    }
    if (IN.down & KEY_B) {
        g_sel = -1;
        app_go(SCR_HOME);
        return;
    }
    if (!fp->owned) {
        if (IN.down & KEY_A) ask_buy();
        return;
    }
    unsigned pv[PAGE_COUNT], np = page_list(p, pv);
    if (IN.down & KEY_R) A.page = (A.page + 1) % np;
    if (IN.down & KEY_L) A.page = (A.page + np - 1) % np;
    unsigned page = page_now(p);
    if (IN.down & KEY_X) collect_here();
    if ((IN.down & KEY_Y) && minigame_for_place(p, true)) return;
    if (page == PAGE_SLOTS) {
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
    } else if (page == PAGE_DEPOSIT) {
        if (IN.down & KEY_A) collect_here();
    } else if (page == PAGE_QUEUE) {
        rows_keys((int)queue_rows(p));
        int d = row_dir();
        if (d != 2) queue_use(p, g_row, d);
    } else if (page == PAGE_TRY) {
        rows_keys(FD_RECIPE_IN + 1);
        int d = row_dir();
        if (d != 2) try_use(g_row, d);
    } else if (page == PAGE_MANAGE) {
        manage_input(p);
    } else if (page == PAGE_UPGRADE) {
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
    slot_layout(p);
    const float SLOT_H = g_slot_h;
    if (!n && !guard) {
        ui_paper(8, g_slot_y, BOT_W - 16, 60);
        ui_text_wrap(18, g_slot_y + 8, BOT_W - 36, 11, COL_INK2, T("place.no_slots"));
        return;
    }
    bool lab = A.fd.places[p].kind == PLACE_LAB;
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
            float by = SLOT_H >= 30 ? sy + 20 : sy + SLOT_H - 9;
            if (!farm_mon_is_egg(mon)) {
                ui_bar(x + 6, by, 56, 6, mon->energy / FARM_ENERGY_MAX, mon->energy < 50 ? COL_BERRY : COL_LEAF);
                snprintf(buf, sizeof(buf), "%d%%", (int)mon->energy);
                draw_text(x + 66, by - 3, 9, mon->energy < 50 ? COL_BERRY : COL_INK2, ALIGN_LEFT, 0, buf);
            }
            if (!is_guard && !farm_mon_is_egg(mon) && A.fd.places[p].kind != PLACE_SERVICE) {
                char v[16];
                fmt_dec(v, sizeof(v), sim_mon_rate(&A.f, &A.fd, &A.gd, (unsigned)m, A.f.last_seen));
                snprintf(buf, sizeof(buf), lab ? "%s\u00d7" : "%s/%s", v, T("ui.hour"));
                draw_text(x + SLOT_W - 6, by - 4, 10, COL_LEAF2, ALIGN_RIGHT, 0, buf);
            }
        } else {
            draw_text(x + SLOT_W / 2, sy + SLOT_H / 2 - 7, 11, COL_INK2, ALIGN_CENTER, SLOT_W - 10,
                      T(is_guard ? "slot.guard_empty" : locked ? "slot.locked" : "slot.empty_tap"));
        }
        // Etichetta "guardia" solo sopra un Pokemon (la casella vuota lo dice gia').
        if (is_guard && m >= 0) draw_text(x + SLOT_W - 6, sy + 2, 9, COL_WOOD, ALIGN_RIGHT, 0, T("slot.guard"));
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
    // Fra quanto si riempie (campi), con energia, meteo e orario; o perche' e' fermo.
    const place_info *pi = place_info_of(p);
    if (tot >= cap) {
        draw_text(18, y + 36, 11, COL_BERRY, ALIGN_LEFT, BOT_W - 52, T("place.full_stop"));
    } else if (A.fd.places[p].kind == PLACE_FIELD && pi->state == PST_WORKING) {
        char v[24];
        fmt_eta(v, sizeof(v), pi->full_min < 0 ? PLACE_INFO_HORIZON : pi->full_min);
        snprintf(buf, sizeof(buf), "%s: %s", T("info.full"), v);
        draw_text(18, y + 36, 11, COL_INK2, ALIGN_LEFT, BOT_W - 52, buf);
    } else if (pi->state != PST_WORKING) {
        draw_text(18, y + 36, 11, place_info_stopped(pi) ? COL_BERRY : COL_INK2, ALIGN_LEFT, BOT_W - 52,
                  place_state_name(pi->state));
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
    static const char *const PAGE_KEYS[PAGE_COUNT] = {"page.slots", "page.deposit", "page.queue",
                                                      "page.try",   "page.manage",  "page.upgrade"};
    unsigned pv[PAGE_COUNT], np = page_list(p, pv);
    const char *tabs[PAGE_COUNT];
    for (unsigned k = 0; k < np; k++) tabs[k] = T(PAGE_KEYS[pv[k]]);
    page_now(p);
    int t = ui_tabs(4, CONTENT_Y, BOT_W - 8, tabs, np, A.page);
    if (t >= 0) A.page = (unsigned)t;
    // Cambiando luogo o pagina si riparte dalla prima riga.
    static int last_p = -1;
    static unsigned last_page = PAGE_COUNT;
    if (p != last_p || pv[A.page] != last_page) {
        last_p = p, last_page = pv[A.page];
        g_row = 0, g_rl.sel = g_rl.top = 0, g_stall_pick = false;
    }
    switch (pv[A.page]) {
    case PAGE_SLOTS: bottom_slots(p); break;
    case PAGE_DEPOSIT: bottom_deposit(p); break;
    case PAGE_QUEUE: bottom_queue(p); break;
    case PAGE_TRY: bottom_try(p); break;
    case PAGE_MANAGE: bottom_manage(p); break;
    default: bottom_upgrade(p); break;
    }
}

// --- Schermo superiore: tutto lo stato del luogo (fase 11) ------------------------------
// In alto nome, livello, gettone dello stato e il motivo se e' fermo; poi per campi e
// laboratori velocita', tempi e deposito, per i servizi cosa fanno e come vanno; in fondo
// i lavoratori con energia e resa.

#define TOP_X 20
#define TOP_R (TOP_W - 20)

// Riga "etichetta ........ valore" in una colonna larga w.
static float info_row(float x, float y, float w, const char *label, const char *value, u32 vcol) {
    draw_text(x, y, 11, COL_INK2, ALIGN_LEFT, w * 0.58f, label);
    draw_text(x + w, y, 11, vcol, ALIGN_RIGHT, w * 0.5f, value);
    return y + 15;
}

// Motivo dello stato, sotto il gettone (piu' righe se serve). Restituisce la nuova y.
static float top_reason(int p, const place_info *pi, float x, float y) {
    char buf[192], key[16];
    switch (pi->state) {
    case PST_NO_INPUT: {
        snprintf(buf, sizeof(buf), T("why.6"), res_name(pi->res_missing), (unsigned)pi->missing_have,
                 (unsigned)pi->missing_need);
        y += ui_text_wrap(x, y, TOP_R - x, 11, COL_BERRY, buf);
        if (pi->missing_from >= 0) {
            snprintf(buf, sizeof(buf), T("why.6_from"), (unsigned)pi->missing_there, place_name(pi->missing_from));
            y += ui_text_wrap(x, y, TOP_R - x, 11, COL_INK2, buf);
        }
        return y;
    }
    case PST_NO_CHOICE:
    case PST_NO_WORKERS:
    case PST_FULL:
    case PST_BROKEN:
    case PST_NO_BED:
    case PST_CLOSED:
        snprintf(key, sizeof(key), "why.%d", (int)pi->state);
        return y + ui_text_wrap(x, y, TOP_R - x, 11, place_info_stopped(pi) ? COL_BERRY : COL_INK2, T(key));
    case PST_SERVICE: {
        snprintf(buf, sizeof(buf), "serv.%s", A.fd.places[p].key);
        return y + ui_text_wrap(x, y, TOP_R - x, 11, COL_INK2, T(buf));
    }
    default:
        if (pi->tired) {
            snprintf(buf, sizeof(buf), T("info.tired"), pi->tired);
            return y + ui_text_wrap(x, y, TOP_R - x, 11, COL_BERRY, buf);
        }
        return y;
    }
}

// Deposito: barra con "235/540" e le risorse (icona, stelle, quantita').
static void top_deposit(int p, const place_info *pi, float x, float y, float w, float bottom) {
    const farm_stock *dep = &A.f.places[p].deposit;
    char buf[48];
    draw_text(x, y, 11, COL_INK2, ALIGN_LEFT, 0, T("info.deposit"));
    snprintf(buf, sizeof(buf), "%u / %u", (unsigned)pi->stored, (unsigned)pi->cap);
    draw_text(x + w, y, 11, pi->stored >= pi->cap ? COL_BERRY : COL_INK, ALIGN_RIGHT, 0, buf);
    y += 15;
    ui_bar(x, y, w, 6, pi->cap ? (float)pi->stored / (float)pi->cap : 0, pi->stored >= pi->cap ? COL_BERRY : COL_LEAF);
    y += 10;
    // Tante righe quante ne entrano; se non bastano, l'ultima dice quante unita' restano.
    unsigned rows = bottom > y ? (unsigned)((bottom - y) / 16) : 0, stacks = 0, shown = 0, hidden = 0;
    for (unsigned k = 0; k < dep->n; k++) stacks += dep->v[k].qty > 0;
    unsigned room = stacks > rows ? (rows ? rows - 1 : 0) : stacks;
    for (unsigned k = 0; k < dep->n; k++) {
        const farm_stack *st = &dep->v[k];
        if (!st->qty) continue;
        if (shown >= room) {
            hidden += st->qty;
            continue;
        }
        ui_res_icon(x, y, 14, &A.fd, st->res);
        draw_text(x + 18, y, 10, COL_INK, ALIGN_LEFT, w - 88, res_name(st->res));
        ui_stars(x + w - 66, y + 2, st->stars);
        snprintf(buf, sizeof(buf), "\u00d7%u", (unsigned)st->qty);
        draw_text(x + w, y, 10, COL_INK, ALIGN_RIGHT, 0, buf);
        y += 16;
        shown++;
    }
    if (hidden && rows) {
        snprintf(buf, sizeof(buf), "+ %u", hidden);
        draw_text(x + w, y, 10, COL_INK2, ALIGN_RIGHT, 0, buf);
    } else if (!shown) {
        draw_text(x, y, 10, COL_INK2, ALIGN_LEFT, 0, T("info.empty_deposit"));
    }
}

// Campo: risorsa, velocita', prossima unita', deposito pieno.
static float top_field(int p, const place_info *pi, float x, float y, float w) {
    char buf[64], v[24];
    int c = A.f.places[p].choice;
    if (c >= 0) {
        ui_res_icon(x, y - 1, 16, &A.fd, c);
        snprintf(buf, sizeof(buf), "%s: %s", T("place.produces"), res_name(c));
        draw_text(x + 20, y, 12, COL_INK, ALIGN_LEFT, w - 20, buf);
        y += 19;
    }
    fmt_dec(v, sizeof(v), pi->rate);
    snprintf(buf, sizeof(buf), T("info.rate_field"), v);
    y = info_row(x, y, w, T("info.rate"), pi->workers ? buf : "-", COL_INK);
    fmt_eta(v, sizeof(v), pi->next_min);
    y = info_row(x, y, w, T("info.next_unit"), v, COL_INK);
    fmt_eta(v, sizeof(v), pi->state == PST_WORKING && pi->full_min < 0 ? PLACE_INFO_HORIZON : pi->full_min);
    if (pi->state == PST_FULL) snprintf(v, sizeof(v), "%s", place_state_name(PST_FULL));
    y = info_row(x, y, w, T("info.full"), v, pi->state == PST_FULL ? COL_BERRY : COL_INK);
    return y;
}

// Laboratorio: ricetta, ingredienti, partita in corso, velocita' e coda.
static float top_lab(int p, const place_info *pi, float x, float y, float w) {
    const farm_place *fp = &A.f.places[p];
    if (fp->choice < 0) return y;
    const fd_recipe *r = &A.fd.recipes[fp->choice];
    char buf[96], v[24], h[24];
    ui_res_icon(x, y - 1, 16, &A.fd, r->product);
    fmt_eta(h, sizeof(h), (int32_t)(r->hours * 60.0f + 0.5f));
    snprintf(buf, sizeof(buf), T("info.batch"), r->qty, res_name(r->product), h[0] == '~' ? h + 1 : h);
    draw_text(x + 20, y, 12, COL_INK, ALIGN_LEFT, w - 20, buf);
    y += 19;
    // Ingredienti: icona e "in magazzino / servono", in rosso se mancano.
    float ix = x;
    for (unsigned i = 0; i < r->n_in; i++) {
        uint32_t have = farm_stock_count(&A.f.stock, r->in[i].res);
        snprintf(buf, sizeof(buf), "%u/%u", (unsigned)have, r->in[i].qty);
        float tw = draw_text_width(11, buf);
        if (ix + 18 + tw > x + w) break;
        ui_res_icon(ix, y - 1, 14, &A.fd, r->in[i].res);
        draw_text(ix + 17, y, 11, have >= r->in[i].qty ? COL_INK : COL_BERRY, ALIGN_LEFT, 0, buf);
        ix += 17 + tw + 10;
    }
    y += 17;
    // Partita in corso: barra con la percentuale e, a destra, fra quanto e' pronta.
    fmt_eta(v, sizeof(v), pi->next_min);
    float vw = draw_text_width(11, v);
    ui_bar(x, y + 4, w - vw - 44, 6, pi->batch, pi->state == PST_WORKING ? COL_SUN : COL_DISABLED);
    snprintf(buf, sizeof(buf), "%d%%", (int)(pi->batch * 100.0f + 0.5f));
    draw_text(x + w - vw - 8, y, 10, COL_INK2, ALIGN_RIGHT, 0, buf);
    draw_text(x + w, y, 11, COL_INK, ALIGN_RIGHT, 0, v);
    y += 15;
    if (pi->workers && pi->rate > 0.01f) {
        fmt_eta(h, sizeof(h), (int32_t)(r->hours / pi->rate * 60.0f + 0.5f));
        snprintf(buf, sizeof(buf), T("info.batch_every"), h);
    } else {
        snprintf(buf, sizeof(buf), "-");
    }
    y = info_row(x, y, w, T("info.rate"), buf, COL_INK);
    unsigned q = lab_queue_len(&A.f, p);
    if (q) {
        snprintf(buf, sizeof(buf), "%s (%u)", T("info.queue"), q);
        fmt_eta(v, sizeof(v), pi->state == PST_WORKING && pi->queue_min < 0 ? PLACE_INFO_HORIZON : pi->queue_min);
        y = info_row(x, y, w, buf, v, COL_INK);
    }
    return y;
}

// Lavoratori (e guardia): sprite, nome, energia in % e resa.
static void top_workers(int p, float y) {
    float x = TOP_X;
    unsigned shown = 0;
    char buf[32], v[16];
    bool lab = A.fd.places[p].kind == PLACE_LAB;
    for (unsigned i = 0; i < A.f.mon_count && shown < 6; i++) {
        const farm_mon *m = &A.f.mons[i];
        if (m->place != p) continue;
        const gd_species *sp = gd_species_get(&A.gd, m->species);
        uint8_t types[2] = {sp ? sp->types[0] : 0, sp ? sp->types[1] : 0};
        bool egg = farm_mon_is_egg(m), guard = m->slot == FARM_GUARD_SLOT;
        draw_mon(x + 14, y, 32, 32, (disc_inset){0.1f, 0.1f, 0.1f}, egg ? 0 : m->species, types,
                 (m->flags & FARM_MON_SHINY) != 0, MON_ICON, mon_name(m));
        draw_text(x + 30, y + 32, 9, COL_INK, ALIGN_CENTER, 58, mon_name(m));
        if (!egg) {
            ui_bar(x + 2, y + 47, 26, 5, m->energy / FARM_ENERGY_MAX, m->energy < 50 ? COL_BERRY : COL_LEAF);
            snprintf(buf, sizeof(buf), "%d%%", (int)m->energy);
            draw_text(x + 31, y + 44, 9, m->energy < 50 ? COL_BERRY : COL_INK2, ALIGN_LEFT, 28, buf);
        }
        if (guard) {
            draw_text(x + 30, y + 54, 9, COL_WOOD, ALIGN_CENTER, 0, T("slot.guard"));
        } else if (!egg && A.fd.places[p].kind != PLACE_SERVICE) {
            fmt_dec(v, sizeof(v), sim_mon_rate(&A.f, &A.fd, &A.gd, i, A.f.last_seen));
            snprintf(buf, sizeof(buf), lab ? "%s\u00d7" : "%s/h", v);
            draw_text(x + 30, y + 54, 9, COL_LEAF2, ALIGN_CENTER, 0, buf);
        }
        x += 62;
        shown++;
    }
    if (!shown)
        draw_text(TOP_X, y + 20, 11, COL_INK2, ALIGN_LEFT, 0,
                  T(A.fd.places[p].kind == PLACE_SERVICE ? "place.nobody" : "place.no_workers"));
}

// Senza spazio per gli sprite: una riga sola con nome ed energia.
static void top_workers_line(int p, float y) {
    char buf[200];
    size_t len = snprintf(buf, sizeof(buf), "%s: ", T("info.workers"));
    unsigned n = 0;
    for (unsigned i = 0; i < A.f.mon_count && len < sizeof(buf) - 24; i++) {
        const farm_mon *m = &A.f.mons[i];
        if (m->place != p) continue;
        len += snprintf(buf + len, sizeof(buf) - len, n ? " · %s %d%%" : "%s %d%%", mon_name(m), (int)m->energy);
        n++;
    }
    if (!n) snprintf(buf, sizeof(buf), "%s", T("place.no_workers"));
    ui_text_wrap(TOP_X, y, TOP_R - TOP_X, 10, COL_INK2, buf);
}

// Servizi: righe di stato proprie di ognuno.
static float sv_line(float y, u32 col, const char *text) {
    return y + ui_text_wrap(TOP_X, y, TOP_R - TOP_X, 11, col, text);
}

static float top_service(int p, float y) {
    const char *key = A.fd.places[p].key;
    const farm_place *fp = &A.f.places[p];
    int64_t now = A.f.last_seen;
    char buf[160], a[32], b[32];
    if (!strcmp(key, "dormitorio")) {
        unsigned used = farm_beds_used(&A.f), beds = farm_beds(&A.f, &A.fd);
        snprintf(buf, sizeof(buf), T("sv.beds"), used, beds);
        y = sv_line(y, COL_INK, buf);
        if (used >= beds) y = sv_line(y, COL_BERRY, T("sv.beds_full"));
    } else if (!strcmp(key, "pensione")) {
        bool beds_full = farm_beds_used(&A.f) >= farm_beds(&A.f, &A.fd);
        for (unsigned k = 0; k < fp->level && k < FARM_DAYCARE_MAX; k++) {
            int ma = farm_slot_mon(&A.f, p, 2 * k), mb = farm_slot_mon(&A.f, p, 2 * k + 1);
            const farm_daycare *d = &A.f.daycare[k];
            const char *what;
            u32 col = COL_INK2;
            if (ma < 0 && mb < 0) {
                char head[24];
                snprintf(head, sizeof(head), T("slot.pair"), k + 1);
                snprintf(buf, sizeof(buf), "%s: %s", head, T("sv.pair_empty"));
                y = sv_line(y, COL_INK2, buf);
                continue;
            }
            if (ma < 0 || mb < 0) what = T("sv.pair_half");
            else {
                breed_check bc = nursery_compatible(&A.f, &A.fd, &A.gd, (unsigned)ma, (unsigned)mb);
                if (bc != BREED_OK) what = nursery_check_str(bc), col = COL_BERRY;
                else if (beds_full || (d->active && d->next_egg <= now)) what = T("sv.pair_wait"), col = COL_BERRY;
                else {
                    fmt_eta(a, sizeof(a), d->active ? (int32_t)(d->next_egg - now) : -1);
                    snprintf(b, sizeof(b), T("sv.pair_egg"), a);
                    what = b, col = COL_INK;
                }
            }
            char head[24];
            snprintf(head, sizeof(head), T("slot.pair"), k + 1);
            snprintf(buf, sizeof(buf), "%s: %s + %s · %s", head, ma >= 0 ? mon_name(&A.f.mons[ma]) : "-",
                     mb >= 0 ? mon_name(&A.f.mons[mb]) : "-", what);
            y = sv_line(y, col, buf);
        }
    } else if (!strcmp(key, "silo")) {
        snprintf(buf, sizeof(buf), T("sv.silo"), SERVICES_SILO_PERCENT * fp->level);
        y = sv_line(y, COL_INK, buf);
    } else if (!strcmp(key, "bancarella")) {
        y = sv_line(y, COL_INK,
                    T(A.date.hour >= SERVICES_STALL_OPEN && A.date.hour < SERVICES_STALL_CLOSE ? "sv.stall_open"
                                                                                               : "sv.stall_closed"));
        unsigned n = services_stall_slots(&A.f, &A.fd);
        for (unsigned k = 0; k < n && k < FARM_STALLS; k++) {
            const farm_stall *st = &A.f.sv.stalls[k];
            if (st->res >= 0) snprintf(buf, sizeof(buf), T("sv.stall_slot"), res_name(st->res), (unsigned)st->keep);
            else snprintf(buf, sizeof(buf), "%s", T("sv.stall_free"));
            if (st->res >= 0) ui_res_icon(TOP_X, y - 1, 14, &A.fd, st->res);
            else draw_rrect(TOP_X + 2, y + 1, 10, 10, 3, COL_PAPER2);
            draw_text(TOP_X + 18, y, 11, st->res >= 0 ? COL_INK : COL_INK2, ALIGN_LEFT, TOP_R - TOP_X - 18, buf);
            y += 15;
        }
    } else if (!strcmp(key, "torre")) {
        unsigned days = services_forecast_days(&A.f, &A.fd);
        snprintf(buf, sizeof(buf), T("sv.forecast"), days);
        y = sv_line(y, COL_INK, buf);
        float x = TOP_X;
        for (unsigned k = 1; k <= days; k++) {
            sim_date d;
            sim_date_from_minutes(now + (int64_t)k * SIM_MINUTES_PER_DAY, &d);
            int w = (int)sim_weather_for(d.year, d.month, d.day);
            char wk[16], wn[16];
            snprintf(wk, sizeof(wk), "wday.%d", d.wday);
            snprintf(wn, sizeof(wn), "weather.%d", w);
            pixart_weather(w, x, y + 1);
            snprintf(buf, sizeof(buf), "%s %d: %s", T(wk), d.day, T(wn));
            x += 16 + draw_text(x + 16, y, 11, COL_INK, ALIGN_LEFT, 0, buf) + 14;
        }
        y += 16;
    } else if (!strcmp(key, "terme")) {
        int coal = fd_res_find(&A.fd, "carbone");
        if (A.f.sv.spa_day == (int32_t)(now / SIM_MINUTES_PER_DAY)) y = sv_line(y, COL_INK, T("sv.spa_paid"));
        else {
            snprintf(buf, sizeof(buf), T("sv.spa_unpaid"), coal >= 0 ? (unsigned)farm_stock_count(&A.f.stock, coal) : 0u);
            y = sv_line(y, COL_INK2, buf);
        }
    } else if (!strcmp(key, "museo")) {
        snprintf(buf, sizeof(buf), T("sv.museum"), A.f.sv.museum_n,
                 (unsigned)(A.f.sv.museum_value * 100u / SERVICES_MUSEUM_VALUE));
        y = sv_line(y, COL_INK, buf);
    } else if (!strcmp(key, "palestra")) {
        for (unsigned k = 0; k < fp->level && k < FD_MAX_LEVEL; k++) {
            int m = farm_slot_mon(&A.f, p, k);
            if (m < 0) continue;
            int64_t left = A.f.sv.gym_fed[k] - now;
            if (left > 0) {
                fmt_eta(a, sizeof(a), (int32_t)left);
                snprintf(b, sizeof(b), T("sv.gym_fed"), a);
            }
            snprintf(buf, sizeof(buf), "%s: %s", mon_name(&A.f.mons[m]), left > 0 ? b : T("sv.gym_hungry"));
            y = sv_line(y, left > 0 ? COL_INK : COL_BERRY, buf);
        }
    } else if (!strcmp(key, "scuola")) {
        for (unsigned k = 0; k < fp->level && k < FD_MAX_LEVEL; k++) {
            int pl = A.f.sv.school_place[k];
            int ma = farm_slot_mon(&A.f, p, 2 * k), mb = farm_slot_mon(&A.f, p, 2 * k + 1);
            if (pl >= 0) snprintf(a, sizeof(a), "%s", place_name(pl));
            snprintf(b, sizeof(b), T("slot.pair"), k + 1);
            snprintf(buf, sizeof(buf), "%s: %s > %s · ", b, ma >= 0 ? mon_name(&A.f.mons[ma]) : "-",
                     mb >= 0 ? mon_name(&A.f.mons[mb]) : "-");
            size_t len = strlen(buf);
            if (pl >= 0) snprintf(buf + len, sizeof(buf) - len, T("sv.school"), a);
            else snprintf(buf + len, sizeof(buf) - len, "%s", T("sv.school_none"));
            y = sv_line(y, pl >= 0 ? COL_INK : COL_INK2, buf);
        }
    } else if (!strcmp(key, "biglietteria")) {
        unsigned lvl = fp->level;
        snprintf(buf, sizeof(buf), T("sv.tickets"), town_ticket_price(lvl), town_attraction(&A.f, &A.fd),
                 town_attraction_cap(lvl));
        y = sv_line(y, COL_INK, buf);
        ui_money(a, sizeof(a), A.f.town.ticket_last);
        ui_money(b, sizeof(b), (int64_t)A.f.town.ticket_total);
        char la[40], lb[40];
        snprintf(la, sizeof(la), "%s \u20bd", a);
        snprintf(lb, sizeof(lb), "%s \u20bd", b);
        snprintf(buf, sizeof(buf), T("sv.tickets_last"), la, lb);
        y = sv_line(y, COL_INK2, buf);
        y = sv_line(y, COL_INK2,
                    T(A.date.hour >= TOWN_OPEN_HOUR && A.date.hour < TOWN_CLOSE_HOUR ? "sv.tickets_open"
                                                                                     : "sv.tickets_closed"));
    } else if (!strcmp(key, "molo")) {
        snprintf(buf, sizeof(buf), T("sv.ships"), services_ships_left(&A.f, &A.fd, now),
                 services_ships_week(&A.f, &A.fd));
        y = sv_line(y, COL_INK, buf);
        bool any = false;
        for (unsigned k = 0; k < FARM_SHIPS; k++) {
            const farm_ship *sh = &A.f.sv.ships[k];
            if (sh->res < 0 || !sh->qty) continue;
            any = true;
            int64_t left = sh->end - now;
            fmt_eta(a, sizeof(a), left > 24 * 60 ? (int32_t)left : (int32_t)(left < 0 ? 0 : left));
            if (left > 24 * 60) snprintf(a, sizeof(a), "%d g %d h", (int)(left / 1440), (int)(left % 1440 / 60));
            ui_money(b, sizeof(b), sh->money);
            char money[40];
            snprintf(money, sizeof(money), "%s \u20bd", b);
            snprintf(buf, sizeof(buf), T("sv.ship"), sh->qty, res_name(sh->res), a, money);
            ui_res_icon(TOP_X, y - 1, 14, &A.fd, sh->res);
            draw_text(TOP_X + 18, y, 11, COL_INK, ALIGN_LEFT, TOP_R - TOP_X - 18, buf);
            y += 15;
        }
        if (!any) y = sv_line(y, COL_INK2, T("sv.no_ships"));
    }
    return y;
}

void place_top(void) {
    int p = A.place;
    const farm_place *fp = &A.f.places[p];
    const fd_place *d = &A.fd.places[p];
    const place_info *pi = place_info_of(p);
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    char buf[128], key[24];
    // Intestazione: disegno, nome e, sotto, tipo e livello; a destra il gettone dello stato.
    if (fp->owned) pixart_place(p, TOP_X - 2, 13, 32);
    float nx = fp->owned ? TOP_X + 36 : TOP_X;
    float cw = fp->owned ? draw_text_width(11, place_state_name(pi->state)) + 23 : 0;
    draw_text(nx, 12, 16, COL_INK, ALIGN_LEFT, TOP_R - nx - cw - 8, place_name(p));
    snprintf(key, sizeof(key), "kind.%d", (int)d->kind);
    snprintf(buf, sizeof(buf), fp->owned ? "%s · %s %u" : "%s", T(key), T("mon.lv"), fp->level);
    draw_text(nx, 32, 10, COL_INK2, ALIGN_LEFT, 0, buf);
    if (!fp->owned) {
        ui_text_wrap(TOP_X, 54, TOP_R - TOP_X, 12, COL_INK2, T("place.for_sale_long"));
        return;
    }
    ui_state_chip(TOP_R - cw, 14, 11, pi->state);
    // Motivo dello stato, a tutta larghezza.
    float y = top_reason(p, pi, TOP_X, 49);
    if (y < 49) y = 49;
    draw_rect(TOP_X, y + 2, TOP_R - TOP_X, 1, COL_PAPER2);
    y += 8;

    float wy = 150; // riga dei lavoratori (alta 64)
    if (d->kind == PLACE_SERVICE) {
        y = top_service(p, y);
        if (slot_count(p) || has_guard(p)) {
            if (y + 4 > wy) wy = y + 4;
            if (wy + 64 <= SCR_H - 12) top_workers(p, wy);
            else top_workers_line(p, wy);
        } else {
            sv_line(y + 4, COL_INK2, T("sv.no_slots"));
        }
    } else {
        float colw = 178;
        float ly = d->kind == PLACE_LAB ? top_lab(p, pi, TOP_X, y, colw) : top_field(p, pi, TOP_X, y, colw);
        if (ly + 4 > wy) wy = ly + 4;
        top_deposit(p, pi, TOP_X + colw + 18, y, TOP_R - (TOP_X + colw + 18), wy - 4);
        draw_rect(TOP_X, wy - 3, TOP_R - TOP_X, 1, COL_PAPER2);
        if (wy + 64 <= SCR_H - 12) top_workers(p, wy);
        else top_workers_line(p, wy);
    }
    // Comandi, se c'e' posto sotto i lavoratori.
    if (wy + 64 <= SCR_H - 24) draw_text(TOP_W / 2, SCR_H - 22, 9, COL_INK2, ALIGN_CENTER, TOP_W - 40, T("place.help"));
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
