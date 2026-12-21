// scr_store.c - Magazzino: griglia di icone con filtri e ordinamenti, scheda della
// risorsa sullo schermo superiore, vendita e uso.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "audio.h"
#include "build.h"
#include "endday.h"
#include "lang.h"
#include "lists.h"
#include "market.h"
#include "services.h"
#include "story.h"

#define CONTENT_Y (BAR_H + 22)
#define GRID_Y (CONTENT_Y + 40)
#define CELL 30
#define COLS 10
#define ROWS 5

static unsigned g_tab;
static int g_sort;
static ui_list g_list;      // sel = icona, top = prima riga visibile (in icone)
static stock_entry g_v[FD_MAX_RES_FOR_UI];
static unsigned g_n;

static const uint32_t TAB_CATS[] = {
    0,
    1u << RES_RAW,
    1u << RES_PRODUCT,
    1u << RES_FOOD,
    1u << RES_TOOL,
    (1u << RES_CONSUMABLE) | (1u << RES_ITEM) | (1u << RES_BALL) | (1u << RES_DECOR),
};
#define TABS (sizeof(TAB_CATS) / sizeof(TAB_CATS[0]))
static const stock_sort SORTS[] = {STOCK_SORT_VALUE, STOCK_SORT_QTY, STOCK_SORT_NAME, STOCK_SORT_TREND, STOCK_SORT_USE};
#define NSORTS (sizeof(SORTS) / sizeof(SORTS[0]))

static void build(void) {
    g_n = stock_list(&A.f, &A.fd, A.f.last_seen, TAB_CATS[g_tab], SORTS[g_sort], app_lang(), g_v, FD_MAX_RES_FOR_UI);
    if (g_list.sel >= (int)g_n) g_list.sel = g_n ? (int)g_n - 1 : 0;
    // top in righe: la riga dell'icona scelta resta visibile.
    int row = g_list.sel / COLS;
    if (row < g_list.top) g_list.top = row;
    if (row >= g_list.top + ROWS) g_list.top = row - ROWS + 1;
}

static int selected_res(void) { return g_n ? g_v[g_list.sel].res : -1; }

// --- Azioni ---------------------------------------------------------------------------

static void sell(int res, uint32_t qty) {
    uint64_t total = 0;
    uint32_t sold = 0;
    for (unsigned s = 1; s <= 3 && sold < qty; s++) {
        uint32_t n = farm_stock_count_stars(&A.f.stock, res, s);
        if (n > qty - sold) n = qty - sold;
        uint64_t got = 0;
        if (n && market_sell(&A.f, &A.fd, res, s, n, A.f.last_seen, &got) == MARKET_OK) {
            sold += n;
            total += got;
        }
    }
    if (sold) {
        char money[32];
        ui_money(money, sizeof(money), (int64_t)total);
        audio_play(SFX_SELL);
        ui_toast(T("store.sold"), (unsigned)sold, res_name(res), money);
        app_changed(false);
    }
}

// Cibo al Pokemon piu' stanco che puo' mangiare.
static void feed_tired(int res) {
    int best = -1;
    for (unsigned i = 0; i < A.f.mon_count; i++) {
        const farm_mon *m = &A.f.mons[i];
        if (farm_mon_is_egg(m) || farm_mon_is_away(m) || m->energy >= FARM_ENERGY_MAX) continue;
        if (best < 0 || m->energy < A.f.mons[best].energy) best = (int)i;
    }
    if (best < 0) {
        ui_toast("%s", T("store.nobody_tired"));
        return;
    }
    farm_action r = farm_feed(&A.f, &A.fd, (unsigned)best, res);
    if (r == ACT_OK) {
        ui_toast(T("store.fed"), mon_name(&A.f.mons[best]), res_name(res));
        app_changed(false);
    } else {
        char key[24];
        snprintf(key, sizeof(key), "act.%d", (int)r);
        ui_toast("%s", T(key));
    }
}

// Tutti i Pokemon stanchi, con il cibo che piace a ciascuno (come la Fine giornata).
static void feed_all(void) {
    eod_report r;
    memset(&r, 0, sizeof(r));
    unsigned fed = eod_feed(&A.f, &A.fd, &r);
    if (!fed) {
        ui_toast("%s", T("store.feed_none"));
        return;
    }
    unsigned food = 0;
    for (unsigned k = 0; k < r.food_n; k++) food += r.food[k].qty;
    ui_toast(T("store.fed_all"), fed, food);
    app_changed(false);
}

// Consumabile: si sceglie il luogo fra quelli dove vale.
static int g_use_places[UI_MENU_MAX];
static void use_done(int choice, void *ctx) {
    int res = (int)(intptr_t)ctx;
    if (choice < 0) return;
    build_status st = build_use(&A.f, &A.fd, g_use_places[choice], res);
    if (st == BUILD_OK) {
        ui_toast(T("store.used"), res_name(res), place_name(g_use_places[choice]));
        app_changed(false);
    } else {
        char key[24];
        snprintf(key, sizeof(key), "build.%d", (int)st);
        ui_toast("%s", T(key));
    }
}

static void use_on_place(int res) {
    const char *items[UI_MENU_MAX];
    unsigned n = 0;
    for (unsigned p = 0; p < A.f.place_count && n < UI_MENU_MAX; p++) {
        if (!A.f.places[p].owned || !build_use_ok(&A.fd, (int)p, res)) continue;
        g_use_places[n] = (int)p;
        items[n++] = place_name((int)p);
    }
    if (!n) {
        ui_toast("%s", T("store.no_place"));
        return;
    }
    ui_menu(T("store.use_where"), items, n, NULL, use_done, (void *)(intptr_t)res);
}

// --- Servizi: Bancarella, Museo e Molo (fase 11) ------------------------------------------

void srv_toast(int st) {
    char key[24];
    snprintf(key, sizeof(key), "servst.%d", (int)st);
    ui_toast("%s", T(key));
}

// Bancarella: prima si sceglie la scorta, poi (se i posti sono pieni) quale sostituire.
static const uint32_t KEEPS[] = {0, 10, 50, 100};
#define NKEEPS (sizeof(KEEPS) / sizeof(KEEPS[0]))
static uint32_t g_keep;
static void stall_put(int res, unsigned k) {
    serv_status st = services_stall_set(&A.f, &A.fd, k, res, g_keep);
    if (st != SERV_OK) {
        srv_toast(st);
        return;
    }
    ui_toast(T("srv.stall_done"), res_name(res), (unsigned)g_keep);
    app_changed(false);
}
static void stall_which_done(int choice, void *ctx) {
    if (choice >= 0) stall_put((int)(intptr_t)ctx, (unsigned)choice);
}
static void stall_keep_done(int choice, void *ctx) {
    int res = (int)(intptr_t)ctx;
    if (choice < 0 || choice >= (int)NKEEPS) return;
    g_keep = KEEPS[choice];
    unsigned n = services_stall_slots(&A.f, &A.fd);
    if (n > FARM_STALLS) n = FARM_STALLS;
    for (unsigned k = 0; k < n; k++) // gia' in vendita o posto libero
        if (A.f.sv.stalls[k].res == res || A.f.sv.stalls[k].res < 0) {
            stall_put(res, k);
            return;
        }
    static char items[FARM_STALLS][48];
    const char *ptr[FARM_STALLS];
    for (unsigned k = 0; k < n; k++) {
        snprintf(items[k], sizeof(items[k]), "%u. %s", k + 1, res_name(A.f.sv.stalls[k].res));
        ptr[k] = items[k];
    }
    ui_menu(T("srv.stall_which"), ptr, n, NULL, stall_which_done, ctx);
}
void srv_stall_ask(int res) {
    static char items[NKEEPS][32];
    const char *ptr[NKEEPS];
    for (unsigned k = 0; k < NKEEPS; k++) {
        snprintf(items[k], sizeof(items[k]), T("srv.keep"), (unsigned)KEEPS[k]);
        ptr[k] = items[k];
    }
    ui_menu(T("srv.keep_title"), ptr, NKEEPS, NULL, stall_keep_done, (void *)(intptr_t)res);
}

void srv_museum_give(int res, uint32_t qty) {
    unsigned rep = 0;
    serv_status st = services_museum_donate(&A.f, &A.fd, res, qty, &rep);
    if (st != SERV_OK) {
        srv_toast(st);
        return;
    }
    ui_toast(T("srv.donated"), (unsigned)qty, res_name(res), rep);
    app_changed(false);
}

// Molo: le unita' con piu' stelle (pagano di piu'), fino al carico dei giorni scelti.
static unsigned ship_stars(int res) {
    for (unsigned s = 3; s >= 1; s--)
        if (farm_stock_count_stars(&A.f.stock, res, s)) return s;
    return 1;
}
static uint32_t ship_qty(int res, unsigned days) {
    uint32_t have = farm_stock_count_stars(&A.f.stock, res, ship_stars(res)), cap = services_ship_cap(days);
    return have < cap ? have : cap;
}
static void ship_done(int choice, void *ctx) {
    int res = (int)(intptr_t)ctx;
    if (choice < 0 || choice > 2) return;
    unsigned days = (unsigned)choice + 1;
    uint32_t qty = ship_qty(res, days);
    serv_status st = services_ship(&A.f, &A.fd, res, ship_stars(res), qty, days, A.f.last_seen);
    if (st != SERV_OK) {
        srv_toast(st);
        return;
    }
    ui_toast(T("srv.shipped"), (unsigned)qty, res_name(res), days);
    app_changed(false);
}
void srv_ship_ask(int res) {
    static char items[3][64], title[96];
    const char *ptr[3];
    bool en[3];
    for (unsigned d = 1; d <= 3; d++) {
        uint32_t qty = ship_qty(res, d);
        char money[32];
        ui_money(money, sizeof(money), services_ship_pay(&A.fd, res, ship_stars(res), qty));
        snprintf(items[d - 1], sizeof(items[d - 1]), T("srv.ship_days"), d, (unsigned)qty, money);
        ptr[d - 1] = items[d - 1];
        en[d - 1] = qty > 0;
    }
    snprintf(title, sizeof(title), T("srv.ship_title"), services_ships_left(&A.f, &A.fd, A.f.last_seen));
    ui_menu(title, ptr, 3, en, ship_done, (void *)(intptr_t)res);
}

enum { SV_STALL, SV_MUSEUM1, SV_MUSEUMALL, SV_SHIP, SV_COUNT };
static void services_done(int choice, void *ctx) {
    int res = (int)(intptr_t)ctx;
    switch (choice) {
    case SV_STALL: srv_stall_ask(res); break;
    case SV_MUSEUM1: srv_museum_give(res, 1); break;
    case SV_MUSEUMALL: srv_museum_give(res, farm_stock_count(&A.f.stock, res)); break;
    case SV_SHIP: srv_ship_ask(res); break;
    default: break;
    }
}
static bool services_for(int res, bool *en) {
    uint32_t have = farm_stock_count(&A.f.stock, res);
    bool sells = market_sells(&A.fd, res);
    en[SV_STALL] = sells && services_stall_slots(&A.f, &A.fd) > 0;
    en[SV_MUSEUM1] = have && services_level(&A.f, &A.fd, "museo") && services_museum_accepts(&A.fd, res);
    en[SV_MUSEUMALL] = en[SV_MUSEUM1] && have > 1;
    en[SV_SHIP] = have && sells && services_ships_left(&A.f, &A.fd, A.f.last_seen) > 0;
    return en[SV_STALL] || en[SV_MUSEUM1] || en[SV_SHIP];
}
static void services_menu(int res) {
    static char all[48];
    bool en[SV_COUNT];
    services_for(res, en);
    snprintf(all, sizeof(all), T("srv.museum_all"), (unsigned)farm_stock_count(&A.f.stock, res));
    const char *items[SV_COUNT] = {T("srv.stall_put"), T("srv.museum1"), all, T("srv.ship")};
    ui_menu(res_name(res), items, SV_COUNT, en, services_done, (void *)(intptr_t)res);
}

enum { ACT_SELL1, ACT_SELL10, ACT_SELLALL, ACT_FEED, ACT_FEEDALL, ACT_USE, ACT_SERV, ACT_COUNT };
static void action_done(int choice, void *ctx) {
    int res = (int)(intptr_t)ctx;
    uint32_t have = farm_stock_count(&A.f.stock, res);
    switch (choice) {
    case ACT_SELL1: sell(res, 1); break;
    case ACT_SELL10: sell(res, have < 10 ? have : 10); break;
    case ACT_SELLALL: sell(res, have); break;
    case ACT_FEED: feed_tired(res); break;
    case ACT_FEEDALL: feed_all(); break;
    case ACT_USE: use_on_place(res); break;
    case ACT_SERV: services_menu(res); break;
    default: break;
    }
}

static void open_actions(void) { store_actions(selected_res()); }

void store_actions(int res) {
    if (res < 0) return;
    const fd_res *r = &A.fd.res[res];
    uint32_t have = farm_stock_count(&A.f.stock, res);
    bool sells = market_sells(&A.fd, res);
    char s1[64], s10[64], sall[64];
    char money[32];
    ui_money(money, sizeof(money), (int64_t)market_quote(&A.f, &A.fd, res, 1, 1, A.f.last_seen));
    snprintf(s1, sizeof(s1), T("store.sell_n"), 1u, money);
    uint32_t ten = have < 10 ? have : 10;
    ui_money(money, sizeof(money), (int64_t)market_quote(&A.f, &A.fd, res, 1, ten, A.f.last_seen));
    snprintf(s10, sizeof(s10), T("store.sell_n"), (unsigned)ten, money);
    ui_money(money, sizeof(money), (int64_t)market_quote(&A.f, &A.fd, res, 1, have, A.f.last_seen));
    snprintf(sall, sizeof(sall), T("store.sell_all"), (unsigned)have, money);
    bool sv[SV_COUNT];
    const char *items[ACT_COUNT] = {s1, s10, sall, T("store.feed"), T("store.feed_all"), T("store.use"), T("srv.menu")};
    bool en[ACT_COUNT] = {sells && have >= 1, sells && have >= 2, sells && have > 10, r->cat == RES_FOOD,
                          r->cat == RES_FOOD, r->cat == RES_CONSUMABLE, services_for(res, sv)};
    ui_menu(res_name(res), items, ACT_COUNT, en, action_done, (void *)(intptr_t)res);
}

// --- Input e disegno ----------------------------------------------------------------

void store_input(void) {
    build();
    if (IN.down & KEY_B) {
        app_go(SCR_HOME);
        return;
    }
    if (IN.down & KEY_R) g_tab = (g_tab + 1) % TABS, g_list.sel = g_list.top = 0;
    if (IN.down & KEY_L) g_tab = (g_tab + TABS - 1) % TABS, g_list.sel = g_list.top = 0;
    if (IN.down & KEY_Y) g_sort = (g_sort + 1) % (int)NSORTS;
    if (g_n) {
        int s = g_list.sel;
        if (IN.down & KEY_RIGHT) s = s + 1 < (int)g_n ? s + 1 : s;
        if (IN.down & KEY_LEFT) s = s > 0 ? s - 1 : s;
        if (IN.down & KEY_DOWN) s = s + COLS < (int)g_n ? s + COLS : s;
        if (IN.down & KEY_UP) s = s >= COLS ? s - COLS : s;
        g_list.sel = s;
        if (IN.down & KEY_A) open_actions();
    }
    build();
}

void store_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("home.store"));
    static const char *const TAB_KEYS[TABS] = {"store.all", "store.raw", "store.products", "store.food", "store.tools",
                                               "store.other"};
    const char *tabs[TABS];
    for (unsigned k = 0; k < TABS; k++) tabs[k] = T(TAB_KEYS[k]);
    int t = ui_tabs(4, CONTENT_Y, BOT_W - 8, tabs, TABS, g_tab);
    if (t >= 0) g_tab = (unsigned)t, g_list.sel = g_list.top = 0, build();
    char key[24], buf[96];
    snprintf(key, sizeof(key), "ssort.%d", g_sort);
    snprintf(buf, sizeof(buf), GLYPH_Y " %s: %s", T("ui.sort"), T(key));
    draw_text(8, CONTENT_Y + 24, 10, COL_PAPER, ALIGN_LEFT, 0, buf);
    if (!g_n) {
        draw_text(BOT_W / 2, 130, 12, COL_PAPER, ALIGN_CENTER, BOT_W - 20, T("store.empty"));
        return;
    }
    float x0 = (BOT_W - COLS * CELL) / 2.0f;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            int i = (g_list.top + r) * COLS + c;
            if (i >= (int)g_n) break;
            float x = x0 + c * CELL, y = GRID_Y + r * CELL;
            bool sel = i == g_list.sel;
            if (sel) draw_rrect(x - 1, y - 1, CELL, CELL, 5, COL_SUN);
            ui_res_icon(x + 2, y + 2, 24, &A.fd, g_v[i].res);
            snprintf(buf, sizeof(buf), "%u", (unsigned)(g_v[i].qty > 999 ? 999 : g_v[i].qty));
            draw_text(x + CELL - 3, y + 17, 9, COL_PAPER, ALIGN_RIGHT, 0, buf);
            if (g_v[i].missing) draw_rrect(x + 2, y + 2, 6, 6, 3, COL_BERRY);
            else if (g_v[i].idle) draw_rrect(x + 2, y + 2, 6, 6, 3, COL_INK2);
            if (ui_tap(x, y, CELL, CELL)) {
                if (sel) open_actions();
                else g_list.sel = i;
            }
        }
    unsigned rows = (g_n + COLS - 1) / COLS;
    ui_scrollbar(BOT_W - 6, GRID_Y, ROWS * CELL, (unsigned)g_list.top, ROWS, rows);
    draw_text(BOT_W / 2, SCR_H - 16, 9, COL_WOOD3, ALIGN_CENTER, BOT_W - 12, T("store.help"));
}

// Scheda della risorsa scelta.
void store_top(void) {
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    int res = selected_res();
    if (res < 0) {
        draw_text(TOP_W / 2, 100, 13, COL_INK2, ALIGN_CENTER, 0, T("store.empty"));
        return;
    }
    const stock_entry *e = &g_v[g_list.sel];
    const fd_res *r = &A.fd.res[res];
    char buf[160], key[24];
    ui_res_icon(20, 18, 40, &A.fd, res);
    draw_text(72, 18, 16, COL_INK, ALIGN_LEFT, 300, res_name(res));
    snprintf(key, sizeof(key), "cat.%d", (int)r->cat);
    draw_text(72, 40, 11, COL_INK2, ALIGN_LEFT, 0, T(key));
    // Quantita' per stelle.
    float x = 200;
    for (unsigned s = 1; s <= 3; s++) {
        uint32_t n = farm_stock_count_stars(&A.f.stock, res, s);
        ui_stars(x, 41, s);
        snprintf(buf, sizeof(buf), "%u", (unsigned)n);
        draw_text(x + 30, 40, 11, COL_INK, ALIGN_LEFT, 0, buf);
        x += 60;
    }
    float y = 70;
    if (market_sells(&A.fd, res)) {
        draw_text(20, y, 11, COL_INK2, ALIGN_LEFT, 0, T("store.price_today"));
        ui_draw_money(200, y, 12, COL_INK, ALIGN_LEFT, market_price(&A.fd, res, 1, &A.date));
        snprintf(buf, sizeof(buf), "(%s %u)", T("store.base"), (unsigned)r->price);
        draw_text(290, y + 1, 10, COL_INK2, ALIGN_LEFT, 0, buf);
        y += 18;
        draw_text(20, y, 11, COL_INK2, ALIGN_LEFT, 0, T("store.value"));
        ui_draw_money(200, y, 12, COL_INK, ALIGN_LEFT, (int64_t)e->value);
        y += 18;
    } else {
        draw_text(20, y, 11, COL_INK2, ALIGN_LEFT, 0, T("store.not_sold"));
        y += 18;
    }
    if (e->need) {
        snprintf(buf, sizeof(buf), T("store.needed"), (unsigned)e->need, (unsigned)e->missing);
        draw_text(20, y, 11, e->missing ? COL_BERRY : COL_LEAF2, ALIGN_LEFT, 360, buf);
        y += 18;
    } else if (e->idle) {
        draw_text(20, y, 11, COL_INK2, ALIGN_LEFT, 360, T("store.idle"));
        y += 18;
    }
    if (r->cat == RES_FOOD) {
        snprintf(key, sizeof(key), "flavor.%d", (int)r->flavor);
        snprintf(buf, sizeof(buf), T("store.food_info"), r->energy, T(key));
        draw_text(20, y, 11, COL_INK, ALIGN_LEFT, 360, buf);
        y += 18;
    }
    // Ricette: da dove viene e a cosa serve.
    int16_t rc[8];
    unsigned n = almanac_made_by(&A.fd, res, rc, 8);
    if (n) {
        snprintf(buf, sizeof(buf), "%s %s", T("store.made_in"), place_name(A.fd.recipes[rc[0]].place));
        draw_text(20, y, 11, COL_INK, ALIGN_LEFT, 360, buf);
        y += 18;
    } else if (r->place >= 0) {
        snprintf(buf, sizeof(buf), "%s %s", T("store.grown_in"), place_name(r->place));
        draw_text(20, y, 11, COL_INK, ALIGN_LEFT, 360, buf);
        y += 18;
    }
    n = almanac_used_by(&A.fd, res, rc, 8);
    if (n) {
        draw_text(20, y, 11, COL_WOOD, ALIGN_LEFT, 0, T("store.used_for"));
        float ix = 120;
        for (unsigned k = 0; k < n && k < 8; k++) {
            int prod = A.fd.recipes[rc[k]].product;
            float w = draw_text_width(10, res_name(prod)) + 26;
            if (ix + w > TOP_W - 20) {
                ix = 120;
                y += 20;
                if (y > SCR_H - 30) break;
            }
            ui_res_icon(ix, y - 1, 16, &A.fd, prod);
            draw_text(ix + 19, y, 10, COL_INK, ALIGN_LEFT, 0, res_name(prod));
            ix += w + 6;
        }
    }
}
