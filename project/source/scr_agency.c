// scr_agency.c - Agenzia: offerte del giorno, squadra (preferiti e congedo) e prestito.
//
// Le offerte dipendono dai BST delle specie, che si leggono dalla ROM di Unbound: senza
// la ROM l'Agenzia resta chiusa e lo dice. La squadra e il prestito funzionano sempre.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "lang.h"
#include "lists.h"
#include "roster.h"

#define CONTENT_Y (BAR_H + 22)
#define LIST_Y (CONTENT_Y + 26)
#define ROW 28
#define VISIBLE 6

enum { TAB_OFFERS, TAB_TEAM, TAB_LOAN, TAB_COUNT };
static unsigned g_tab;
static ui_list g_list;
static uint16_t g_team[300];
static unsigned g_team_n;

static void refresh(void) {
    if (!A.pool_ok) return;
    int64_t day = A.f.agency_day, loan = A.f.loan.day;
    roster_refresh(&A.f, &A.fd, &A.pool);
    roster_loan_refresh(&A.f, &A.fd, &A.pool);
    if (day != A.f.agency_day || loan != A.f.loan.day) app_changed(false);
}

static void build_team(void) {
    monlist_filter flt;
    monlist_filter_none(&flt);
    g_team_n = monlist_build(&A.f, &A.fd, &A.gd, &flt, MON_SORT_LEVEL, -1, true, A.f.last_seen, g_team, 300);
}

static unsigned row_count(void) {
    switch (g_tab) {
    case TAB_OFFERS: return A.pool_ok ? A.f.offer_count : 0;
    case TAB_TEAM: return g_team_n;
    default: return 0;
    }
}

static const char *species_name(unsigned sp) {
    const char *s = gd_species_name(&A.gd, sp);
    return s ? s : "?";
}

// --- Offerte ---------------------------------------------------------------------------

static void hire_done(int yes, void *ctx) {
    unsigned k = (unsigned)(intptr_t)ctx;
    if (yes != 1) return;
    int mon = -1;
    roster_hire_result r = roster_hire(&A.f, &A.fd, &A.gd, k, &mon);
    if (r == HIRE_OK) {
        ui_toast(T("agency.hired"), mon >= 0 ? mon_name(&A.f.mons[mon]) : "");
        app_changed(true);
    } else {
        char key[16];
        snprintf(key, sizeof(key), "hire.%d", (int)r);
        ui_toast("%s", T(key));
    }
}

static void ask_hire(unsigned k) {
    const farm_offer *o = &A.f.offers[k];
    if (o->taken) {
        ui_toast("%s", T("hire.2"));
        return;
    }
    char money[32], text[200];
    ui_money(money, sizeof(money), o->price);
    snprintf(text, sizeof(text), T("agency.hire_ask"), species_name(o->species), o->level, money);
    ui_confirm(text, hire_done, (void *)(intptr_t)k);
}

// --- Squadra ---------------------------------------------------------------------------

static void dismiss_done(int yes, void *ctx) {
    unsigned id = (unsigned)(intptr_t)ctx;
    if (yes != 1) return;
    int mon = farm_mon_find(&A.f, id);
    if (mon < 0) return;
    char name[40];
    snprintf(name, sizeof(name), "%s", mon_name(&A.f.mons[mon]));
    roster_dismiss_gain gain;
    roster_dismiss_result r = roster_dismiss(&A.f, &A.fd, &A.pool, (unsigned)mon, &gain);
    if (r == DISMISS_OK) {
        char money[32];
        ui_money(money, sizeof(money), gain.money);
        ui_toast(T("agency.dismissed"), name, money);
        app_changed(true);
    } else {
        char key[20];
        snprintf(key, sizeof(key), "dismiss.%d", (int)r);
        ui_toast("%s", T(key));
    }
}

static void team_menu_done(int choice, void *ctx) {
    unsigned id = (unsigned)(intptr_t)ctx;
    int mon = farm_mon_find(&A.f, id);
    if (mon < 0) return;
    farm_mon *m = &A.f.mons[mon];
    if (choice == 0) {
        farm_set_favorite(&A.f, (unsigned)mon, !(m->flags & FARM_MON_FAVORITE));
        app_changed(false);
    } else if (choice == 1) {
        if (m->place >= 0) farm_unassign(&A.f, (unsigned)mon);
        app_changed(false);
    } else if (choice == 2) {
        char text[200];
        snprintf(text, sizeof(text), T("agency.dismiss_ask"), mon_name(m));
        ui_confirm(text, dismiss_done, ctx);
    }
}

static void team_menu(unsigned mon) {
    const farm_mon *m = &A.f.mons[mon];
    const char *items[3] = {T(m->flags & FARM_MON_FAVORITE ? "agency.unfav" : "agency.fav"), T("agency.rest"),
                            T("agency.dismiss")};
    bool en[3] = {true, m->place >= 0, m->origin == MON_INTERNAL && !(m->flags & FARM_MON_FAVORITE) && !farm_mon_is_away(m)};
    ui_menu(mon_name(m), items, 3, en, team_menu_done, (void *)(intptr_t)m->id);
}

// --- Prestito ---------------------------------------------------------------------------

static bool loan_today(void) { return A.f.loan.day >= 0 && A.f.loan.day == A.f.last_seen / 1440 && !A.f.loan.taken; }

static void loan_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    int mon = -1;
    roster_loan_result r = roster_loan_accept(&A.f, &A.fd, &A.gd, &mon);
    if (r == LOAN_OK) {
        ui_toast(T("agency.loan_ok"), mon >= 0 ? mon_name(&A.f.mons[mon]) : "", A.f.loan.hours);
        app_changed(true);
    } else {
        char key[16];
        snprintf(key, sizeof(key), "loan.%d", (int)r);
        ui_toast("%s", T(key));
    }
}

static void ask_loan(void) {
    if (!loan_today()) return;
    const farm_loan *l = &A.f.loan;
    char price[64], text[220];
    if (l->money) {
        char money[32];
        ui_money(money, sizeof(money), l->money);
        snprintf(price, sizeof(price), "%s %s", money, T("ui.pokedollars"));
    } else {
        snprintf(price, sizeof(price), "%u %s", (unsigned)l->qty, res_name(l->res));
    }
    snprintf(text, sizeof(text), T("agency.loan_ask"), species_name(l->species), l->level, l->hours, price);
    ui_confirm(text, loan_done, NULL);
}

// --- Input e disegno ------------------------------------------------------------------

static void open_row(int i) {
    if (g_tab == TAB_OFFERS) ask_hire((unsigned)i);
    else if (g_tab == TAB_TEAM) team_menu(g_team[i]);
}

void agency_input(void) {
    refresh();
    build_team();
    if (IN.down & KEY_B) {
        app_go(SCR_HOME);
        return;
    }
    if (IN.down & KEY_R) g_tab = (g_tab + 1) % TAB_COUNT, g_list.sel = g_list.top = 0;
    if (IN.down & KEY_L) g_tab = (g_tab + TAB_COUNT - 1) % TAB_COUNT, g_list.sel = g_list.top = 0;
    if (g_tab == TAB_LOAN) {
        if (IN.down & KEY_A) ask_loan();
        return;
    }
    int n = (int)row_count();
    ui_list_keys(&g_list, n, VISIBLE);
    if ((IN.down & KEY_A) && n) open_row(g_list.sel);
    if (g_tab == TAB_TEAM && (IN.down & KEY_Y) && n) {
        unsigned mon = g_team[g_list.sel];
        farm_set_favorite(&A.f, mon, !(A.f.mons[mon].flags & FARM_MON_FAVORITE));
        app_changed(false);
    }
    int t = ui_list_touch(&g_list, 0, LIST_Y, BOT_W - 8, ROW, VISIBLE, n);
    if (t >= 0) {
        if (t == g_list.sel) open_row(t);
        else g_list.sel = t;
    }
}

static void draw_offer_row(int i, float y, bool sel) {
    const farm_offer *o = &A.f.offers[i];
    draw_panel(4, y, BOT_W - 16, ROW - 3, 5, o->taken ? COL_PAPER2 : sel ? COL_SUN : COL_PAPER, COL_WOOD2, 1);
    const gd_species *sp = gd_species_get(&A.gd, o->species);
    uint8_t types[2] = {sp ? sp->types[0] : 0, sp ? sp->types[1] : 0};
    draw_mon(6, y, 24, 24, (disc_inset){0, 0, 0}, o->species, types, o->shiny, MON_ICON, species_name(o->species));
    char buf[64];
    snprintf(buf, sizeof(buf), "%s  %s%u", species_name(o->species), T("mon.lv"), o->level);
    draw_text(34, y + 5, 11, o->taken ? COL_INK2 : COL_INK, ALIGN_LEFT, 150, buf);
    if (o->taken) draw_text(BOT_W - 18, y + 5, 11, COL_INK2, ALIGN_RIGHT, 0, T("agency.taken"));
    else ui_draw_money(BOT_W - 18, y + 5, 11, A.f.money >= o->price ? COL_INK : COL_BERRY, ALIGN_RIGHT, o->price);
}

static void draw_team_row(int i, float y, bool sel) {
    const farm_mon *m = &A.f.mons[g_team[i]];
    draw_panel(4, y, BOT_W - 16, ROW - 3, 5, sel ? COL_SUN : COL_PAPER, COL_WOOD2, 1);
    const gd_species *sp = gd_species_get(&A.gd, m->species);
    uint8_t types[2] = {sp ? sp->types[0] : 0, sp ? sp->types[1] : 0};
    draw_mon(6, y, 24, 24, (disc_inset){0, 0, 0}, farm_mon_is_egg(m) ? 0 : m->species, types,
             (m->flags & FARM_MON_SHINY) != 0, MON_ICON, mon_name(m));
    char buf[64];
    snprintf(buf, sizeof(buf), "%s%s  %s%u", (m->flags & FARM_MON_FAVORITE) ? "* " : "", mon_name(m), T("mon.lv"), m->level);
    draw_text(34, y + 5, 11, COL_INK, ALIGN_LEFT, 140, buf);
    const char *where = farm_mon_is_away(m) ? T("agency.away") : m->place >= 0 ? place_name(m->place) : T("agency.resting");
    draw_text(180, y + 6, 9, COL_INK2, ALIGN_LEFT, 80, where);
    static const char *const ORIGIN[3] = {"origin.0", "origin.1", "origin.2"};
    draw_text(BOT_W - 18, y + 6, 9, COL_WOOD, ALIGN_RIGHT, 0, T(ORIGIN[m->origin < 3 ? m->origin : 0]));
}

static void draw_loan(void) {
    ui_paper(8, LIST_Y, BOT_W - 16, 150);
    if (!loan_today()) {
        ui_text_wrap(20, LIST_Y + 12, BOT_W - 40, 12, COL_INK2,
                     T(A.f.loan.taken ? "agency.loan_taken" : "agency.loan_none"));
    } else {
        const farm_loan *l = &A.f.loan;
        char buf[128];
        snprintf(buf, sizeof(buf), "%s  %s%u", species_name(l->species), T("mon.lv"), l->level);
        draw_text(20, LIST_Y + 10, 13, COL_INK, ALIGN_LEFT, 260, buf);
        if (l->place >= 0) {
            snprintf(buf, sizeof(buf), T("agency.loan_job"), place_name(l->place), l->job_level);
            draw_text(20, LIST_Y + 32, 11, COL_INK2, ALIGN_LEFT, 260, buf);
        }
        snprintf(buf, sizeof(buf), T("agency.loan_hours"), l->hours);
        draw_text(20, LIST_Y + 50, 11, COL_INK2, ALIGN_LEFT, 260, buf);
        if (l->money) ui_draw_money(20, LIST_Y + 72, 13, COL_INK, ALIGN_LEFT, l->money);
        else {
            ui_res_icon(20, LIST_Y + 70, 18, &A.fd, l->res);
            snprintf(buf, sizeof(buf), "%u %s", (unsigned)l->qty, res_name(l->res));
            draw_text(44, LIST_Y + 72, 12, COL_INK, ALIGN_LEFT, 220, buf);
        }
        if (ui_button_tap(BOT_W / 2 - 70, LIST_Y + 110, 140, 28, T("agency.loan_accept"), true, true)) ask_loan();
    }
    char buf[64];
    snprintf(buf, sizeof(buf), T("agency.loans_active"), roster_loans_active(&A.f));
    draw_text(BOT_W / 2, SCR_H - 30, 10, COL_PAPER, ALIGN_CENTER, 0, buf);
}

void agency_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("home.agency"));
    const char *tabs[TAB_COUNT] = {T("agency.offers"), T("agency.team"), T("agency.loan")};
    int t = ui_tabs(4, CONTENT_Y, BOT_W - 8, tabs, TAB_COUNT, g_tab);
    if (t >= 0 && (unsigned)t != g_tab) g_tab = (unsigned)t, g_list.sel = g_list.top = 0;
    if (g_tab == TAB_LOAN) {
        draw_loan();
        return;
    }
    if (g_tab == TAB_OFFERS && !A.pool_ok) {
        ui_paper(16, LIST_Y + 10, BOT_W - 32, 70);
        ui_text_wrap(28, LIST_Y + 20, BOT_W - 56, 11, COL_INK2, T("agency.no_rom"));
        return;
    }
    int n = (int)row_count();
    if (!n) {
        draw_text(BOT_W / 2, 120, 12, COL_PAPER, ALIGN_CENTER, BOT_W - 20, T("agency.empty"));
        return;
    }
    ui_list_fix(&g_list, n, VISIBLE);
    for (int r = 0; r < VISIBLE && g_list.top + r < n; r++) {
        int i = g_list.top + r;
        float y = LIST_Y + r * ROW;
        if (g_tab == TAB_OFFERS) draw_offer_row(i, y, i == g_list.sel);
        else draw_team_row(i, y, i == g_list.sel);
    }
    ui_scrollbar(BOT_W - 8, LIST_Y, VISIBLE * ROW, (unsigned)g_list.top, VISIBLE, (unsigned)n);
    draw_text(BOT_W / 2, SCR_H - 16, 9, COL_WOOD3, ALIGN_CENTER, BOT_W - 12,
              T(g_tab == TAB_OFFERS ? "agency.help_offers" : "agency.help_team"));
}

void agency_top(void) {
    if (g_tab == TAB_TEAM && g_team_n) {
        ui_list_fix(&g_list, (int)g_team_n, VISIBLE);
        const farm_mon *m = &A.f.mons[g_team[g_list.sel]];
        mon_card_top(g_team[g_list.sel], m->place);
        return;
    }
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    char buf[128];
    snprintf(buf, sizeof(buf), T("agency.beds"), farm_beds_used(&A.f), farm_beds(&A.f, &A.fd));
    draw_text(TOP_W - 20, 16, 11, COL_INK2, ALIGN_RIGHT, 0, buf);
    unsigned species = 0, level = 0;
    bool shiny = false;
    uint32_t price = 0;
    if (g_tab == TAB_OFFERS && A.pool_ok && A.f.offer_count) {
        ui_list_fix(&g_list, (int)A.f.offer_count, VISIBLE);
        const farm_offer *o = &A.f.offers[g_list.sel];
        species = o->species, level = o->level, shiny = o->shiny, price = o->price;
    } else if (g_tab == TAB_LOAN && loan_today()) {
        species = A.f.loan.species, level = A.f.loan.level;
    }
    if (!species) {
        draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 0, T("home.agency"));
        ui_text_wrap(20, 50, TOP_W - 40, 12, COL_INK2, T("agency.intro"));
        return;
    }
    const gd_species *sp = gd_species_get(&A.gd, species);
    uint8_t types[2] = {sp ? sp->types[0] : 0, sp ? sp->types[1] : 0};
    draw_mon(20, 24, 112, 112, (disc_inset){0.12f, 0.08f, 0.04f}, species, types, shiny, MON_FRONT, species_name(species));
    draw_text(146, 24, 16, COL_INK, ALIGN_LEFT, 230, species_name(species));
    snprintf(buf, sizeof(buf), "%s%u", T("mon.lv"), level);
    draw_text(146, 48, 12, COL_INK2, ALIGN_LEFT, 0, buf);
    draw_type_icon(146, 70, types[0], ICON_TYPE18);
    if (types[1] != types[0]) draw_type_icon(168, 70, types[1], ICON_TYPE18);
    if (A.pool_ok) {
        unsigned bst = roster_bst(&A.pool, species);
        int tier = roster_tier_of(bst);
        char key[16];
        snprintf(key, sizeof(key), "tier.%d", tier < 0 ? 0 : tier);
        snprintf(buf, sizeof(buf), "%s · BST %u", T(key), bst);
        draw_text(146, 96, 11, COL_INK, ALIGN_LEFT, 230, buf);
    }
    if (shiny) draw_text(146, 114, 12, COL_SUN, ALIGN_LEFT, 0, T("agency.shiny"));
    if (price) {
        draw_text(146, 140, 11, COL_INK2, ALIGN_LEFT, 0, T("place.price"));
        ui_draw_money(TOP_W - 24, 138, 14, A.f.money >= price ? COL_INK : COL_BERRY, ALIGN_RIGHT, price);
    }
    ui_text_wrap(20, 170, TOP_W - 40, 10, COL_INK2, T("agency.bed_note"));
}
