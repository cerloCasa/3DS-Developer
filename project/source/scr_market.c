// scr_market.c - Mercato: prezzi di oggi con l'andamento rispetto al prezzo base, la
// domanda rimasta e il grafico degli ultimi 7 giorni sullo schermo superiore. I
// prezzi passati non si salvano: si ricalcolano dal seme della data.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "lang.h"
#include "market.h"

#define CONTENT_Y (BAR_H + 22)
#define LIST_Y (CONTENT_Y + 26)
#define ROW 24
#define VISIBLE 7

static unsigned g_tab;      // 0 = vendi, 1 = compra
static ui_list g_list;
static int16_t g_v[FD_MAX_RES_FOR_UI];
static unsigned g_n;

static void build(void) {
    g_n = 0;
    for (unsigned r = 0; r < A.fd.res_count && g_n < FD_MAX_RES_FOR_UI; r++) {
        if (g_tab == 0 ? !market_sells(&A.fd, (int)r) : !market_buys(&A.fd, (int)r)) continue;
        // Nella vendita prima quello che c'e' in magazzino.
        g_v[g_n++] = (int16_t)r;
    }
    if (g_tab == 0) {
        unsigned w = 0;
        int16_t tmp[FD_MAX_RES_FOR_UI];
        for (unsigned k = 0; k < g_n; k++)
            if (farm_stock_count(&A.f.stock, g_v[k])) tmp[w++] = g_v[k];
        for (unsigned k = 0; k < g_n; k++)
            if (!farm_stock_count(&A.f.stock, g_v[k])) tmp[w++] = g_v[k];
        memcpy(g_v, tmp, g_n * sizeof(int16_t));
    }
    ui_list_fix(&g_list, (int)g_n, VISIBLE);
}

static int demand_left(int res) {
    int d = (int)A.fd.res[res].demand - (int)market_sold_today(&A.f, res, A.f.last_seen);
    return d > 0 ? d : 0;
}

// Freccia dell'andamento: su verde, giu' rossa, trattino se uguale.
static void trend_arrow(float x, float y, float factor) {
    if (factor > 1.03f) C2D_DrawTriangle(x, y + 10, COL_LEAF, x + 10, y + 10, COL_LEAF, x + 5, y + 2, COL_LEAF, 0);
    else if (factor < 0.97f) C2D_DrawTriangle(x, y + 2, COL_BERRY, x + 10, y + 2, COL_BERRY, x + 5, y + 10, COL_BERRY, 0);
    else draw_rect(x, y + 5, 10, 2, COL_INK2);
}

static int g_buy_res;
static void buy_done(int choice, void *ctx) {
    (void)ctx;
    static const uint32_t QTY[3] = {1, 10, 50};
    if (choice < 0 || choice > 2) return;
    uint64_t cost = 0;
    market_status st = market_buy(&A.f, &A.fd, g_buy_res, QTY[choice], &cost);
    if (st == MARKET_OK) {
        char money[32];
        ui_money(money, sizeof(money), (int64_t)cost);
        ui_toast(T("market.bought"), (unsigned)QTY[choice], res_name(g_buy_res), money);
        app_changed(false);
    } else {
        char key[24];
        snprintf(key, sizeof(key), "mstat.%d", (int)st);
        ui_toast("%s", T(key));
    }
}

static void open_buy(int res) {
    g_buy_res = res;
    static char items[3][64];
    static const uint32_t QTY[3] = {1, 10, 50};
    const char *ptr[3];
    bool en[3];
    uint32_t price = market_buy_price(&A.fd, res);
    for (unsigned k = 0; k < 3; k++) {
        char money[32];
        ui_money(money, sizeof(money), (int64_t)price * QTY[k]);
        snprintf(items[k], sizeof(items[k]), T("market.buy_n"), (unsigned)QTY[k], money);
        ptr[k] = items[k];
        en[k] = A.f.money >= (int64_t)price * QTY[k];
    }
    ui_menu(res_name(res), ptr, 3, en, buy_done, NULL);
}

static void open_row(int i) {
    int res = g_v[i];
    if (g_tab == 0) store_actions(res);
    else open_buy(res);
}

void market_input(void) {
    build();
    if (IN.down & KEY_B) {
        app_go(SCR_HOME);
        return;
    }
    if (IN.down & (KEY_L | KEY_R)) {
        g_tab ^= 1;
        g_list.sel = g_list.top = 0;
        build();
    }
    ui_list_keys(&g_list, (int)g_n, VISIBLE);
    if ((IN.down & KEY_A) && g_n) open_row(g_list.sel);
    int t = ui_list_touch(&g_list, 0, LIST_Y, BOT_W - 8, ROW, VISIBLE, (int)g_n);
    if (t >= 0) {
        if (t == g_list.sel) open_row(t);
        else g_list.sel = t;
    }
}

void market_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("home.market"));
    const char *tabs[2] = {T("market.sell"), T("market.buy")};
    int t = ui_tabs(4, CONTENT_Y, BOT_W - 8, tabs, 2, g_tab);
    if (t >= 0 && (unsigned)t != g_tab) g_tab = (unsigned)t, g_list.sel = g_list.top = 0, build();
    int offer = market_offer(&A.fd, &A.date);
    char buf[64];
    for (int r = 0; r < VISIBLE && g_list.top + r < (int)g_n; r++) {
        int i = g_list.top + r, res = g_v[i];
        float y = LIST_Y + r * ROW;
        bool sel = i == g_list.sel;
        draw_panel(4, y, BOT_W - 16, ROW - 2, 5, sel ? COL_SUN : res == offer ? COL_PAPER2 : COL_PAPER, COL_WOOD2, 1);
        ui_res_icon(8, y + 2, 18, &A.fd, res);
        draw_text(30, y + 4, 11, COL_INK, ALIGN_LEFT, 110, res_name(res));
        if (g_tab == 0) {
            uint32_t price = market_price(&A.fd, res, 1, &A.date);
            ui_draw_money(190, y + 4, 11, COL_INK, ALIGN_RIGHT, price);
            trend_arrow(194, y + 4, (float)price / (float)(A.fd.res[res].price ? A.fd.res[res].price : 1));
            snprintf(buf, sizeof(buf), "%s %d", T("market.demand"), demand_left(res));
            draw_text(210, y + 5, 9, COL_INK2, ALIGN_LEFT, 56, buf);
            snprintf(buf, sizeof(buf), "\u00d7%u", (unsigned)farm_stock_count(&A.f.stock, res));
            draw_text(BOT_W - 16, y + 4, 11, COL_INK, ALIGN_RIGHT, 0, buf);
        } else {
            ui_draw_money(BOT_W - 60, y + 4, 11, COL_INK, ALIGN_RIGHT, market_buy_price(&A.fd, res));
            snprintf(buf, sizeof(buf), "\u00d7%u", (unsigned)farm_stock_count(&A.f.stock, res));
            draw_text(BOT_W - 16, y + 4, 11, COL_INK2, ALIGN_RIGHT, 0, buf);
        }
        if (res == offer && g_tab == 0) draw_text(140, y + 5, 9, COL_BERRY, ALIGN_LEFT, 0, T("market.offer"));
    }
    ui_scrollbar(BOT_W - 8, LIST_Y, VISIBLE * ROW, (unsigned)g_list.top, VISIBLE, g_n);
    draw_text(BOT_W / 2, SCR_H - 16, 9, COL_WOOD3, ALIGN_CENTER, BOT_W - 12, T("market.help"));
}

// Grafico del prezzo degli ultimi 7 giorni.
void market_top(void) {
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    if (!g_n) return;
    int res = g_v[g_list.sel];
    char buf[96];
    ui_res_icon(20, 16, 32, &A.fd, res);
    draw_text(62, 16, 16, COL_INK, ALIGN_LEFT, 300, res_name(res));
    if (g_tab == 1) {
        draw_text(62, 38, 11, COL_INK2, ALIGN_LEFT, 0, T("market.buy_info"));
        ui_draw_money(TOP_W - 24, 40, 14, COL_INK, ALIGN_RIGHT, market_buy_price(&A.fd, res));
        return;
    }
    snprintf(buf, sizeof(buf), T("market.sold_today"), market_sold_today(&A.f, res, A.f.last_seen), demand_left(res));
    draw_text(62, 38, 11, COL_INK2, ALIGN_LEFT, 320, buf);
    uint32_t prices[7], maxp = 1, base = A.fd.res[res].price;
    for (int k = 0; k < 7; k++) {
        sim_date d;
        sim_date_from_minutes(A.f.last_seen - (int64_t)(6 - k) * 1440, &d);
        prices[k] = market_price(&A.fd, res, 1, &d);
        if (prices[k] > maxp) maxp = prices[k];
    }
    if (base > maxp) maxp = base;
    float gx = 40, gy = 70, gw = TOP_W - 80, gh = 120;
    draw_rect(gx, gy + gh, gw, 1, COL_INK2);
    // Linea del prezzo base.
    float by = gy + gh - gh * base / (maxp * 1.1f);
    for (float x = gx; x < gx + gw; x += 8) draw_rect(x, by, 4, 1, COL_INK2);
    draw_text(gx - 4, by - 6, 9, COL_INK2, ALIGN_RIGHT, 0, T("store.base"));
    float bw = gw / 7;
    for (int k = 0; k < 7; k++) {
        float h = gh * prices[k] / (maxp * 1.1f);
        float x = gx + k * bw + 6;
        draw_rrect(x, gy + gh - h, bw - 12, h, 4, k == 6 ? COL_SUN : prices[k] >= base ? COL_LEAF : COL_BERRY);
        snprintf(buf, sizeof(buf), "%u", (unsigned)prices[k]);
        draw_text(x + (bw - 12) / 2, gy + gh - h - 14, 9, COL_INK, ALIGN_CENTER, 0, buf);
        sim_date d;
        sim_date_from_minutes(A.f.last_seen - (int64_t)(6 - k) * 1440, &d);
        char key[16];
        snprintf(key, sizeof(key), "wday.%d", d.wday);
        draw_text(x + (bw - 12) / 2, gy + gh + 4, 9, k == 6 ? COL_INK : COL_INK2, ALIGN_CENTER, 0, k == 6 ? T("market.today") : T(key));
    }
    if (market_offer(&A.fd, &A.date) == res) draw_text(TOP_W / 2, SCR_H - 30, 11, COL_BERRY, ALIGN_CENTER, 0, T("market.offer_long"));
}
