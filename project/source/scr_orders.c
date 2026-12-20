// scr_orders.c - Ordini: ordini aperti (normali, fiera, cuori, cliente speciale) e
// contratto della settimana. A consegna subito; accettare un contratto chiede conferma.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "audio.h"
#include "lang.h"
#include "orders.h"

#define CONTENT_Y (BAR_H + 22)
#define LIST_Y (CONTENT_Y + 4)
#define ROW 42
#define VISIBLE 4

static ui_list g_list;
static int g_rows[FARM_ORDER_SLOTS + 1];   // posto dell'ordine, -1 = contratto
static unsigned g_n;

static bool contract_shown(void) { return A.f.contract.week != 0; }

static void build(void) {
    g_n = 0;
    for (unsigned k = 0; k < FARM_ORDER_SLOTS; k++)
        if (A.f.orders[k].kind && A.f.orders[k].expires > A.f.last_seen) g_rows[g_n++] = (int)k;
    if (contract_shown()) g_rows[g_n++] = -1;
    ui_list_fix(&g_list, (int)g_n, VISIBLE);
}

static const char *client_name(int c) {
    if (c < 0 || (unsigned)c >= A.fd.client_count) return T("orders.fair_client");
    return A.fd.clients[c].name[app_lang()];
}

static bool item_ok(const farm_order *o, unsigned i) {
    return orders_stock(&A.f, o->res[i], o->stars[i] ? o->stars[i] : 1) >= o->qty[i];
}

static bool order_ok(const farm_order *o) {
    for (unsigned i = 0; i < o->n; i++)
        if (!item_ok(o, i)) return false;
    return true;
}

static void deliver(unsigned slot) {
    orders_result r;
    orders_status st = orders_deliver(&A.f, &A.fd, slot, A.f.last_seen, &r);
    if (st == ORD_OK) {
        char money[32];
        ui_money(money, sizeof(money), r.money);
        audio_play(SFX_ORDER);
        ui_toast(T("orders.delivered"), money, (unsigned)r.rep);
        if (r.heart) ui_toast(T("orders.heart"), r.heart);
        if (r.levels_up) ui_toast(T("orders.rep_up"), (unsigned)A.f.reputation);
        app_changed(true);
    } else {
        char key[24];
        snprintf(key, sizeof(key), "ord.%d", (int)st);
        ui_toast("%s", T(key));
    }
}

static void accept_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    contract_status st = orders_contract_accept(&A.f, A.f.last_seen);
    char key[24];
    snprintf(key, sizeof(key), "con.%d", (int)st);
    ui_toast("%s", st == CONTRACT_OK ? T("orders.contract_accepted") : T(key));
    if (st == CONTRACT_OK) app_changed(true);
}

static void contract_action(void) {
    const farm_contract *k = &A.f.contract;
    if (!k->active) {
        char money[32], text[220];
        ui_money(money, sizeof(money), k->pay);
        snprintf(text, sizeof(text), T("orders.contract_ask"), (unsigned)k->qty, res_name(k->res), money,
                 FARM_CONTRACT_WEEKS);
        ui_confirm(text, accept_done, NULL);
        return;
    }
    uint32_t paid = 0;
    contract_status st = orders_contract_deliver(&A.f, &A.fd, A.f.last_seen, &paid);
    if (st == CONTRACT_OK) {
        char money[32];
        ui_money(money, sizeof(money), paid);
        audio_play(SFX_ORDER);
        ui_toast(T("orders.contract_paid"), money);
        app_changed(true);
    } else {
        char key[24];
        snprintf(key, sizeof(key), "con.%d", (int)st);
        ui_toast("%s", T(key));
    }
}

static void open_row(int i) {
    if (g_rows[i] < 0) contract_action();
    else deliver((unsigned)g_rows[i]);
}

void orders_input(void) {
    build();
    if (IN.down & KEY_B) {
        app_go(SCR_HOME);
        return;
    }
    ui_list_keys(&g_list, (int)g_n, VISIBLE);
    if ((IN.down & KEY_A) && g_n) open_row(g_list.sel);
    int t = ui_list_touch(&g_list, 0, LIST_Y, BOT_W - 8, ROW, VISIBLE, (int)g_n);
    if (t >= 0) {
        if (t == g_list.sel) open_row(t);
        else g_list.sel = t;
    }
}

static void time_left(char *out, size_t size, int64_t until) {
    int64_t m = until - A.f.last_seen;
    if (m < 0) m = 0;
    if (m >= 1440) snprintf(out, size, T("time.days"), (unsigned)(m / 1440), (unsigned)(m % 1440 / 60));
    else snprintf(out, size, T("time.hours"), (unsigned)(m / 60), (unsigned)(m % 60));
}

void orders_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("home.orders"));
    if (!g_n) {
        ui_paper(16, 80, BOT_W - 32, 60);
        ui_text_wrap(28, 90, BOT_W - 56, 12, COL_INK2, T("orders.none"));
        return;
    }
    char buf[96];
    for (int r = 0; r < VISIBLE && g_list.top + r < (int)g_n; r++) {
        int i = g_list.top + r;
        float y = LIST_Y + r * ROW;
        bool sel = i == g_list.sel;
        if (g_rows[i] < 0) {
            const farm_contract *k = &A.f.contract;
            draw_panel(4, y, BOT_W - 16, ROW - 4, 6, sel ? COL_SUN : COL_PAPER2, COL_WOOD2, 1);
            snprintf(buf, sizeof(buf), "%s · %s", T("orders.contract"), client_name(k->client));
            draw_text(10, y + 3, 11, COL_INK, ALIGN_LEFT, 200, buf);
            ui_res_icon(10, y + 18, 16, &A.fd, k->res);
            snprintf(buf, sizeof(buf), "%u/%u · %s %u/%u", (unsigned)orders_stock(&A.f, k->res, k->stars ? k->stars : 1),
                     (unsigned)k->qty, T("orders.weeks"), k->delivered, FARM_CONTRACT_WEEKS);
            draw_text(30, y + 19, 10, COL_INK2, ALIGN_LEFT, 170, buf);
            draw_text(BOT_W - 18, y + 3, 10, COL_WOOD, ALIGN_RIGHT, 0, T(k->active ? "orders.active" : "orders.proposal"));
            ui_draw_money(BOT_W - 18, y + 19, 11, COL_INK, ALIGN_RIGHT, k->pay);
            continue;
        }
        const farm_order *o = &A.f.orders[g_rows[i]];
        bool ok = order_ok(o);
        draw_panel(4, y, BOT_W - 16, ROW - 4, 6, sel ? COL_SUN : COL_PAPER, ok ? COL_LEAF2 : COL_WOOD2, ok ? 2 : 1);
        char key[16];
        snprintf(key, sizeof(key), "okind.%d", (int)o->kind);
        snprintf(buf, sizeof(buf), "%s · %s", client_name(o->client), T(key));
        draw_text(10, y + 3, 11, COL_INK, ALIGN_LEFT, 170, buf);
        float x = 10;
        for (unsigned it = 0; it < o->n; it++) {
            ui_res_icon(x, y + 18, 16, &A.fd, o->res[it]);
            snprintf(buf, sizeof(buf), "%u/%u", (unsigned)orders_stock(&A.f, o->res[it], o->stars[it] ? o->stars[it] : 1),
                     (unsigned)o->qty[it]);
            x += 20 + draw_text(x + 19, y + 19, 10, item_ok(o, it) ? COL_LEAF2 : COL_BERRY, ALIGN_LEFT, 0, buf);
            if (o->stars[it] > 1) x += 2, ui_stars(x, y + 21, o->stars[it]), x += 28;
            x += 6;
        }
        ui_draw_money(BOT_W - 18, y + 3, 11, COL_INK, ALIGN_RIGHT, o->money);
        time_left(buf, sizeof(buf), o->expires);
        draw_text(BOT_W - 18, y + 20, 9, COL_INK2, ALIGN_RIGHT, 0, buf);
    }
    ui_scrollbar(BOT_W - 8, LIST_Y, VISIBLE * ROW, (unsigned)g_list.top, VISIBLE, g_n);
    draw_text(BOT_W / 2, SCR_H - 16, 9, COL_WOOD3, ALIGN_CENTER, BOT_W - 12, T("orders.help"));
}

// Il cliente con il suo ordine, la ricompensa e la scadenza.
void orders_top(void) {
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    char buf[160];
    snprintf(buf, sizeof(buf), T("orders.reputation"), (unsigned)A.f.reputation);
    draw_text(TOP_W - 20, 16, 11, COL_INK2, ALIGN_RIGHT, 0, buf);
    if (!g_n) {
        draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 0, T("home.orders"));
        return;
    }
    int row = g_rows[g_list.sel];
    if (row < 0) {
        const farm_contract *k = &A.f.contract;
        draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 250, client_name(k->client));
        snprintf(buf, sizeof(buf), T("orders.contract_long"), (unsigned)k->qty, res_name(k->res), FARM_CONTRACT_WEEKS);
        ui_text_wrap(20, 44, TOP_W - 40, 12, COL_INK, buf);
        draw_text(20, 100, 11, COL_INK2, ALIGN_LEFT, 0, T("orders.per_week"));
        ui_draw_money(200, 100, 12, COL_INK, ALIGN_LEFT, k->pay);
        draw_text(20, 120, 11, COL_INK2, ALIGN_LEFT, 0, T("orders.prize"));
        ui_draw_money(200, 120, 12, COL_INK, ALIGN_LEFT, k->prize);
        snprintf(buf, sizeof(buf), "%s %u/%u", T("orders.weeks"), k->delivered, FARM_CONTRACT_WEEKS);
        draw_text(20, 140, 11, COL_INK2, ALIGN_LEFT, 0, buf);
        return;
    }
    const farm_order *o = &A.f.orders[row];
    draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 250, client_name(o->client));
    if (o->client >= 0 && (unsigned)o->client < A.fd.client_count) {
        unsigned hearts = orders_hearts(&A.f, o->client);
        float hx = 20;
        for (unsigned h = 0; h < FARM_HEARTS; h++, hx += 14) draw_panel(hx, 40, 11, 11, 5.5f, h < hearts ? COL_BERRY : COL_TRACK, COL_WOOD, 1);
    }
    float y = 62;
    for (unsigned it = 0; it < o->n; it++) {
        ui_res_icon(20, y, 24, &A.fd, o->res[it]);
        draw_text(52, y + 4, 12, COL_INK, ALIGN_LEFT, 180, res_name(o->res[it]));
        if (o->stars[it] > 1) ui_stars(236, y + 6, o->stars[it]);
        snprintf(buf, sizeof(buf), "%u / %u", (unsigned)orders_stock(&A.f, o->res[it], o->stars[it] ? o->stars[it] : 1),
                 (unsigned)o->qty[it]);
        draw_text(TOP_W - 24, y + 4, 12, item_ok(o, it) ? COL_LEAF2 : COL_BERRY, ALIGN_RIGHT, 0, buf);
        y += 30;
    }
    y += 6;
    draw_text(20, y, 11, COL_INK2, ALIGN_LEFT, 0, T("orders.reward"));
    float w = ui_draw_money(200, y, 13, COL_INK, ALIGN_LEFT, o->money);
    if (o->rep) {
        snprintf(buf, sizeof(buf), "+ %u %s", (unsigned)o->rep, T("orders.rep_points"));
        draw_text(210 + w, y + 1, 11, COL_INK2, ALIGN_LEFT, 0, buf);
    }
    y += 20;
    if (o->kind == ORDER_LEGEND && o->species) {
        const char *sp = gd_species_name(&A.gd, o->species);
        snprintf(buf, sizeof(buf), T("orders.legend_prize"), sp ? sp : "?");
        draw_text(20, y, 12, COL_BERRY, ALIGN_LEFT, 360, buf);
        y += 20;
    }
    char t[48];
    time_left(t, sizeof(t), o->expires);
    snprintf(buf, sizeof(buf), "%s %s", T("orders.expires"), t);
    draw_text(20, y, 11, COL_INK2, ALIGN_LEFT, 0, buf);
    if (order_ok(o)) draw_text(TOP_W / 2, SCR_H - 30, 12, COL_LEAF2, ALIGN_CENTER, 0, T("orders.ready"));
}
