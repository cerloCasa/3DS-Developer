// scr_bank.c - Banca: Pokemon dalla banca alla fattoria e ritorno, e sportello di cambio
// con le Monete di gioco.
//
// Ogni scambio passa da farm_bank.c (journal, backup e controlli): qui si apre la banca
// in memoria all'ingresso e si chiude all'uscita. Prima di aprirla si salva la partita,
// cosi' il file su SD e' identico a quella in memoria.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "exchange.h"
#include "farm_bank.h"
#include "lang.h"
#include "library.h"
#include "lists.h"
#include "playcoins.h"
#include "unbound.h"

#define CONTENT_Y (BAR_H + 22)
#define GRID_Y (CONTENT_Y + 46)
#define COLS 6
#define ROWS 5
#define CELL_W 50
#define CELL_H 30
#define LIST_Y (CONTENT_Y + 26)
#define ROW 26
#define VISIBLE 6
#define BACKUP_DIR_FARM FARM_DIR "/backup"

enum { TAB_FROM, TAB_TO, TAB_COINS, TAB_COUNT };

static struct {
    bool active;            // la schermata e' aperta (banca letta)
    fbank_ctx fb;
    fbank_status st;        // esito dell'apertura
    unsigned tab, box;
    int cur;                // posto scelto nel box
    ui_list list;
    uint16_t mons[300];
    unsigned mons_n;
    int coins;              // Monete di gioco lette, -1 = non accessibili
} B;

static const char *const FOREIGN[] = {JOURNAL_PATH, SHOP_JOURNAL_PATH, NULL};

static void open_bank(void) {
    app_save_now();
    fbank_init(&B.fb, &A.f, &A.fd, &A.gd, A.has_rom ? &A.rom : NULL, BANK_PATH, FARM_PATH, FBANK_JOURNAL, BACKUP_DIR_FARM);
    B.fb.foreign_journals = FOREIGN;
    B.st = fbank_open(&B.fb);
    B.active = true;
    wallet w;
    uint16_t c = 0;
    B.coins = playcoins_open(&w) && wallet_read(&w, &c) ? (int)c : -1;
    playcoins_close();
}

void bank_leave(void) {
    if (!B.active) return;
    fbank_close(&B.fb);
    B.active = false;
}

static void status_toast(fbank_status st) {
    char key[16];
    snprintf(key, sizeof(key), "fbank.%d", (int)st);
    ui_toast("%s", T(key));
}

static bool bank_ready(void) { return B.st == FBANK_OK && B.fb.bank_open; }

static const bank_slot *slot_at(unsigned box, unsigned slot) {
    if (!bank_ready() || box >= B.fb.bank.box_count || slot >= BANK_SLOTS) return NULL;
    const bank_slot *s = &B.fb.bank.boxes[box].slots[slot];
    return s->present ? s : NULL;
}

static bool decode(const bank_slot *s, pk_mon *out) {
    memset(out, 0, sizeof(*out));
    if (!s || s->format != PK_FMT_UNBOUND_BOX) return false;
    unbound_decode_box(s->raw, out);
    return out->species != 0;
}

static const char *pk_name(const pk_mon *m) {
    if (m->nickname[0]) return m->nickname;
    const char *s = gd_species_name(&A.gd, m->species);
    return s ? s : "?";
}

// --- Dalla banca ------------------------------------------------------------------------

static void receive_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    int mon = -1;
    fbank_status st = fbank_receive(&B.fb, B.box, (unsigned)B.cur, &mon);
    if (st == FBANK_OK) {
        ui_toast(T("bank.received"), mon >= 0 ? mon_name(&A.f.mons[mon]) : "");
        A.dirty = false; // la partita l'ha gia' scritta lo scambio
    } else {
        status_toast(st);
        if (st == FBANK_ERR_CHANGED) B.st = fbank_open(&B.fb);
    }
}

static void ask_receive(void) {
    pk_mon m;
    const bank_slot *s = slot_at(B.box, (unsigned)B.cur);
    if (!s) return;
    if (!decode(s, &m) || m.is_egg) {
        status_toast(FBANK_ERR_FORMAT);
        return;
    }
    char text[200];
    snprintf(text, sizeof(text), T("bank.receive_ask"), pk_name(&m));
    ui_confirm(text, receive_done, NULL);
}

// --- Verso la banca ----------------------------------------------------------------------

static int g_balls[UI_MENU_MAX]; // risorsa della Ball per ogni voce (-1 = Poke Ball gratuita)
static unsigned g_send_id;

static void send_to(int ball_res) {
    int mon = farm_mon_find(&A.f, g_send_id);
    if (mon < 0) return;
    unsigned box, slot;
    if (!bank_find_free(&B.fb.bank, B.box, &box, &slot)) {
        ui_toast("%s", T("bank.full"));
        return;
    }
    char name[40];
    snprintf(name, sizeof(name), "%s", mon_name(&A.f.mons[mon]));
    fbank_status st = fbank_send(&B.fb, (unsigned)mon, box, slot, ball_res);
    if (st == FBANK_OK) {
        ui_toast(T("bank.sent"), name, box + 1);
        A.dirty = false;
    } else {
        status_toast(st);
        if (st == FBANK_ERR_CHANGED) B.st = fbank_open(&B.fb);
    }
}

static void ball_done(int choice, void *ctx) {
    (void)ctx;
    if (choice < 0) return;
    send_to(g_balls[choice]);
}

static void send_confirm_done(int yes, void *ctx) {
    (void)ctx;
    if (yes == 1) send_to(-1);
}

static void ask_send(unsigned mon) {
    const farm_mon *m = &A.f.mons[mon];
    g_send_id = m->id;
    if (m->origin != MON_INTERNAL) {
        // Dalla banca: torna nella sua Ball.
        char text[200];
        snprintf(text, sizeof(text), T("bank.send_ask"), mon_name(m));
        ui_confirm(text, send_confirm_done, NULL);
        return;
    }
    // Interno: si sceglie la Ball fra quelle in magazzino.
    static char labels[UI_MENU_MAX][48];
    const char *items[UI_MENU_MAX];
    unsigned n = 0;
    g_balls[n] = -1;
    snprintf(labels[n], sizeof(labels[n]), "%s", T("bank.free_ball"));
    items[n] = labels[n];
    n++;
    for (unsigned r = 0; r < A.fd.res_count && n < UI_MENU_MAX; r++) {
        if (fbank_ball_of(&A.fd, (int)r) < 0 || !farm_stock_count(&A.f.stock, (int)r)) continue;
        g_balls[n] = (int)r;
        snprintf(labels[n], sizeof(labels[n]), "%s (%u)", res_name((int)r), (unsigned)farm_stock_count(&A.f.stock, (int)r));
        items[n] = labels[n];
        n++;
    }
    char title[96];
    snprintf(title, sizeof(title), T("bank.which_ball"), mon_name(m));
    ui_menu(title, items, n, NULL, ball_done, NULL);
}

static void build_mons(void) {
    monlist_filter flt;
    monlist_filter_none(&flt);
    flt.no_eggs = true;
    unsigned n = monlist_build(&A.f, &A.fd, &A.gd, &flt, MON_SORT_LEVEL, -1, false, A.f.last_seen, B.mons, 300);
    B.mons_n = 0;
    for (unsigned k = 0; k < n; k++) {
        const farm_mon *m = &A.f.mons[B.mons[k]];
        if (m->origin == MON_LOAN || farm_mon_is_away(m)) continue;
        B.mons[B.mons_n++] = B.mons[k];
    }
    ui_list_fix(&B.list, (int)B.mons_n, VISIBLE);
}

// --- Monete -------------------------------------------------------------------------------

static void coins_do(int choice, void *ctx) {
    (void)ctx;
    static const int AMOUNTS[4] = {1, 10, -1, -10}; // > 0 compra, < 0 vende
    if (choice < 0 || choice > 3) return;
    app_save_now();
    wallet w;
    if (!playcoins_open(&w)) {
        playcoins_close();
        ui_toast("%s", T("fx.5"));
        return;
    }
    fx_ctx c;
    fx_init(&c, &A.f, &A.fd, FARM_PATH, &w, FX_JOURNAL, BACKUP_DIR_FARM);
    int amount = AMOUNTS[choice];
    fx_status st = amount > 0 ? fx_buy_coins(&c, (unsigned)amount) : fx_sell_coins(&c, (unsigned)-amount);
    uint16_t coins = 0;
    B.coins = wallet_read(&w, &coins) ? (int)coins : -1;
    playcoins_close();
    if (st == FX_OK) {
        ui_toast(T(amount > 0 ? "bank.coins_bought" : "bank.coins_sold"), (unsigned)(amount > 0 ? amount : -amount));
        A.dirty = false;
    } else {
        char key[12];
        snprintf(key, sizeof(key), "fx.%d", (int)st);
        ui_toast("%s", T(key));
    }
}

static void coins_menu(void) {
    static char items[4][64];
    const char *ptr[4];
    bool en[4];
    const fd_cfg *cfg = &A.fd.cfg;
    for (unsigned k = 0; k < 4; k++) {
        unsigned n = k % 2 ? 10 : 1;
        char money[32];
        ui_money(money, sizeof(money), (int64_t)n * (k < 2 ? cfg->coin_price : cfg->coin_value));
        snprintf(items[k], sizeof(items[k]), T(k < 2 ? "bank.buy_coins" : "bank.sell_coins"), n, money);
        ptr[k] = items[k];
        en[k] = B.coins >= 0 && (k < 2 ? A.f.money >= (int64_t)n * cfg->coin_price && B.coins + (int)n <= cfg->coin_max
                                       : B.coins >= (int)n);
    }
    ui_menu(T("bank.coins_title"), ptr, 4, en, coins_do, NULL);
}

// --- Input e disegno -----------------------------------------------------------------------

void bank_input(void) {
    if (!B.active) open_bank();
    if (IN.down & KEY_B) {
        bank_leave();
        app_go(SCR_HOME);
        return;
    }
    if (IN.down & KEY_Y) B.tab = (B.tab + 1) % TAB_COUNT;
    if (B.tab == TAB_FROM) {
        if (!bank_ready()) return;
        unsigned boxes = B.fb.bank.box_count;
        if ((IN.down & KEY_R) && boxes) B.box = (B.box + 1) % boxes;
        if ((IN.down & KEY_L) && boxes) B.box = (B.box + boxes - 1) % boxes;
        if (IN.down & KEY_RIGHT) B.cur = (B.cur + 1) % BANK_SLOTS;
        if (IN.down & KEY_LEFT) B.cur = (B.cur + BANK_SLOTS - 1) % BANK_SLOTS;
        if (IN.down & KEY_DOWN) B.cur = (B.cur + COLS) % BANK_SLOTS;
        if (IN.down & KEY_UP) B.cur = (B.cur + BANK_SLOTS - COLS) % BANK_SLOTS;
        if (IN.down & KEY_A) ask_receive();
    } else if (B.tab == TAB_TO) {
        build_mons();
        ui_list_keys(&B.list, (int)B.mons_n, VISIBLE);
        if ((IN.down & KEY_A) && B.mons_n && bank_ready()) ask_send(B.mons[B.list.sel]);
        int t = ui_list_touch(&B.list, 0, LIST_Y, BOT_W - 8, ROW, VISIBLE, (int)B.mons_n);
        if (t >= 0) {
            if (t == B.list.sel && bank_ready()) ask_send(B.mons[t]);
            else B.list.sel = t;
        }
    } else {
        if (IN.down & KEY_A) coins_menu();
    }
}

static void draw_from(void) {
    if (!bank_ready()) {
        ui_paper(16, LIST_Y + 10, BOT_W - 32, 80);
        char key[16];
        snprintf(key, sizeof(key), "fbank.%d", (int)B.st);
        ui_text_wrap(28, LIST_Y + 20, BOT_W - 56, 11, COL_INK2, T(key));
        return;
    }
    const bank_box *bx = &B.fb.bank.boxes[B.box];
    char buf[64];
    snprintf(buf, sizeof(buf), "<  %s %u/%u  >", bx->name[0] ? bx->name : T("bank.box"), B.box + 1, B.fb.bank.box_count);
    draw_text(BOT_W / 2, CONTENT_Y + 26, 12, COL_PAPER, ALIGN_CENTER, BOT_W - 20, buf);
    if (ui_tap(0, CONTENT_Y + 24, 60, 18)) B.box = (B.box + B.fb.bank.box_count - 1) % B.fb.bank.box_count;
    if (ui_tap(BOT_W - 60, CONTENT_Y + 24, 60, 18)) B.box = (B.box + 1) % B.fb.bank.box_count;
    float x0 = (BOT_W - COLS * CELL_W) / 2.0f;
    for (int k = 0; k < BANK_SLOTS; k++) {
        float x = x0 + (k % COLS) * CELL_W, y = GRID_Y + (k / COLS) * CELL_H;
        bool sel = k == B.cur;
        draw_panel(x + 1, y + 1, CELL_W - 2, CELL_H - 2, 5, sel ? COL_SUN : COL_PAPER2, COL_WOOD2, 1);
        pk_mon m;
        if (decode(slot_at(B.box, (unsigned)k), &m)) {
            const gd_species *sp = gd_species_get(&A.gd, m.species);
            uint8_t types[2] = {sp ? sp->types[0] : 0, sp ? sp->types[1] : 0};
            draw_mon(x + (CELL_W - 28) / 2, y + 1, 28, 28, (disc_inset){0, 0, 0}, m.is_egg ? 0 : m.species, types, false,
                     MON_ICON, pk_name(&m));
        }
        if (ui_tap(x, y, CELL_W, CELL_H)) {
            if (sel) ask_receive();
            else B.cur = k;
        }
    }
}

static void draw_to(void) {
    if (!bank_ready()) {
        draw_from();
        return;
    }
    if (!B.mons_n) {
        draw_text(BOT_W / 2, 120, 12, COL_PAPER, ALIGN_CENTER, BOT_W - 20, T("bank.no_mons"));
        return;
    }
    char buf[64];
    for (int r = 0; r < VISIBLE && B.list.top + r < (int)B.mons_n; r++) {
        int i = B.list.top + r;
        const farm_mon *m = &A.f.mons[B.mons[i]];
        float y = LIST_Y + r * ROW;
        draw_panel(4, y, BOT_W - 16, ROW - 2, 5, i == B.list.sel ? COL_SUN : COL_PAPER, COL_WOOD2, 1);
        snprintf(buf, sizeof(buf), "%s  %s%u", mon_name(m), T("mon.lv"), m->level);
        draw_text(10, y + 5, 11, COL_INK, ALIGN_LEFT, 170, buf);
        draw_text(BOT_W - 18, y + 6, 9, COL_WOOD, ALIGN_RIGHT, 0, T(m->origin == MON_BANK ? "origin.1" : "origin.0"));
    }
    ui_scrollbar(BOT_W - 8, LIST_Y, VISIBLE * ROW, (unsigned)B.list.top, VISIBLE, B.mons_n);
}

static void draw_coins(void) {
    ui_paper(8, LIST_Y, BOT_W - 16, 150);
    char buf[96];
    if (B.coins >= 0) snprintf(buf, sizeof(buf), T("bank.coins_have"), B.coins, (unsigned)A.fd.cfg.coin_max);
    else snprintf(buf, sizeof(buf), "%s", T("fx.5"));
    draw_text(20, LIST_Y + 10, 13, COL_INK, ALIGN_LEFT, 270, buf);
    char p1[32], p2[32];
    ui_money(p1, sizeof(p1), A.fd.cfg.coin_price);
    ui_money(p2, sizeof(p2), A.fd.cfg.coin_value);
    snprintf(buf, sizeof(buf), T("bank.coins_rate"), p1, p2);
    ui_text_wrap(20, LIST_Y + 34, BOT_W - 40, 11, COL_INK2, buf);
    if (ui_button_tap(BOT_W / 2 - 70, LIST_Y + 110, 140, 28, T("bank.coins_change"), true, B.coins >= 0)) coins_menu();
}

void bank_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("home.bank"));
    const char *tabs[TAB_COUNT] = {T("bank.from"), T("bank.to"), T("bank.coins")};
    int t = ui_tabs(4, CONTENT_Y, BOT_W - 8, tabs, TAB_COUNT, B.tab);
    if (t >= 0) B.tab = (unsigned)t;
    switch (B.tab) {
    case TAB_FROM: draw_from(); break;
    case TAB_TO: draw_to(); break;
    default: draw_coins(); break;
    }
    draw_text(BOT_W / 2, SCR_H - 14, 9, COL_WOOD3, ALIGN_CENTER, BOT_W - 12, T("bank.help"));
}

void bank_top(void) {
    if (B.tab == TAB_TO && B.mons_n) {
        mon_card_top(B.mons[B.list.sel], A.f.mons[B.mons[B.list.sel]].place);
        return;
    }
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    char buf[128];
    if (B.tab == TAB_COINS) {
        draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 0, T("bank.coins_title"));
        ui_text_wrap(20, 44, TOP_W - 40, 12, COL_INK2, T("bank.coins_info"));
        return;
    }
    pk_mon m;
    if (B.tab == TAB_FROM && decode(slot_at(B.box, (unsigned)B.cur), &m)) {
        const gd_species *sp = gd_species_get(&A.gd, m.species);
        uint8_t types[2] = {sp ? sp->types[0] : 0, sp ? sp->types[1] : 0};
        draw_mon(20, 24, 112, 112, (disc_inset){0.12f, 0.08f, 0.04f}, m.is_egg ? 0 : m.species, types, false, MON_FRONT,
                 pk_name(&m));
        draw_text(146, 24, 16, COL_INK, ALIGN_LEFT, 230, pk_name(&m));
        const char *spn = gd_species_name(&A.gd, m.species);
        snprintf(buf, sizeof(buf), "%s · %s", spn ? spn : "?", pk_nature_name(pk_nature(&m)));
        draw_text(146, 48, 11, COL_INK2, ALIGN_LEFT, 230, buf);
        draw_type_icon(146, 68, types[0], ICON_TYPE18);
        if (types[1] != types[0]) draw_type_icon(168, 68, types[1], ICON_TYPE18);
        snprintf(buf, sizeof(buf), "%s %s", T("bank.ot"), m.ot_name);
        draw_text(146, 94, 11, COL_INK2, ALIGN_LEFT, 230, buf);
        ui_text_wrap(20, 150, TOP_W - 40, 11, COL_INK2, T(m.is_egg ? "bank.egg_stays" : "bank.receive_info"));
        return;
    }
    draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 0, T("home.bank"));
    ui_text_wrap(20, 44, TOP_W - 40, 12, COL_INK2, T(A.f.trainer.known ? "bank.intro" : "bank.no_trainer"));
}
