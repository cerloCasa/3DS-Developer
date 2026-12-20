// extra.c - Gazzetta, opzioni (START), schede rapide (L+R tenuti) e riepilogo
// "Mentre eri via" (fase 8, blocco 4).
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "gazette.h"
#include "lang.h"
#include "story.h"
#include "vacation.h"

#define OPTIONS_PATH FARM_DIR "/opzioni.ini"

// --- Opzioni --------------------------------------------------------------------------------

static void options_save(void) {
    FILE *fp = fopen(OPTIONS_PATH, "w");
    if (!fp) return;
    fprintf(fp, "lingua=%s\n", A.opt_lang < 0 ? "auto" : A.opt_lang == LANG_IT ? "it" : "en");
    fclose(fp);
}

void options_load(void) {
    A.opt_lang = -1;
    FILE *fp = fopen(OPTIONS_PATH, "r");
    if (!fp) return;
    char line[64];
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "lingua=", 7)) continue;
        if (!strncmp(line + 7, "it", 2)) A.opt_lang = LANG_IT;
        else if (!strncmp(line + 7, "en", 2)) A.opt_lang = LANG_EN;
    }
    fclose(fp);
}

static void apply_lang(void) { lang_load(A.opt_lang < 0 ? A.sys_lang : (fd_lang)A.opt_lang); }

static const unsigned VAC_DAYS[5] = {1, 3, 7, 14, 30};

static void vacation_done(int yes, void *ctx) {
    unsigned days = (unsigned)(uintptr_t)ctx;
    if (yes != 1) return;
    vacation_result r = vacation_start(&A.f, days);
    char key[16];
    snprintf(key, sizeof(key), "vac.%d", (int)r);
    if (r == VAC_OK) {
        ui_toast(T(key), days);
        app_changed(true);
    } else {
        ui_toast("%s", T(key));
    }
}

static void vacation_pick(int choice, void *ctx) {
    (void)ctx;
    if (choice < 0 || choice >= 5) return;
    char text[200];
    snprintf(text, sizeof(text), T("opt.vacation_ask"), VAC_DAYS[choice]);
    ui_confirm(text, vacation_done, (void *)(uintptr_t)VAC_DAYS[choice]);
}

static void vacation_end_done(int yes, void *ctx) {
    (void)ctx;
    if (yes != 1) return;
    if (vacation_end(&A.f, A.now) == VAC_OK) {
        ui_toast("%s", T("opt.vacation_ended"));
        app_changed(true);
    }
}

static void vacation_menu(void) {
    if (vacation_active(&A.f)) {
        ui_confirm(T("opt.vacation_end_ask"), vacation_end_done, NULL);
        return;
    }
    if (vacation_next(&A.f) > A.f.last_seen) {
        int64_t days = (vacation_next(&A.f) - A.f.last_seen + 1439) / 1440;
        ui_toast(T("opt.vacation_wait"), (unsigned)days);
        return;
    }
    static char labels[5][32];
    const char *items[5];
    for (unsigned k = 0; k < 5; k++) {
        snprintf(labels[k], sizeof(labels[k]), T(VAC_DAYS[k] == 1 ? "opt.day1" : "opt.days"), VAC_DAYS[k]);
        items[k] = labels[k];
    }
    ui_menu(T("opt.vacation"), items, 5, NULL, vacation_pick, NULL);
}

enum { OPT_LANG, OPT_VACATION, OPT_STEPS, OPT_GAZETTE, OPT_QUIT, OPT_COUNT };

static void options_done(int choice, void *ctx) {
    (void)ctx;
    switch (choice) {
    case OPT_LANG:
        A.opt_lang = A.opt_lang < 0 ? LANG_IT : A.opt_lang == LANG_IT ? LANG_EN : -1;
        apply_lang();
        options_save();
        options_open(); // resta aperto, con la nuova lingua
        break;
    case OPT_VACATION: vacation_menu(); break;
    case OPT_STEPS: farm_steps_menu(); break;
    case OPT_GAZETTE: app_go(SCR_GAZETTE); break;
    case OPT_QUIT: A.quit = true; break;
    default: break;
    }
}

void options_open(void) {
    static char lang[48], vac[48];
    const char *mode = A.opt_lang < 0 ? T("opt.lang_auto") : A.opt_lang == LANG_IT ? "Italiano" : "English";
    snprintf(lang, sizeof(lang), "%s: %s", T("opt.lang"), mode);
    snprintf(vac, sizeof(vac), "%s", T(vacation_active(&A.f) ? "opt.vacation_end" : "opt.vacation"));
    const char *items[OPT_COUNT] = {lang, vac, T("farm.steps"), T("quick.gazette"), T("opt.quit")};
    ui_menu(T("opt.title"), items, OPT_COUNT, NULL, options_done, NULL);
}

// --- Schede rapide (L+R tenuti) ---------------------------------------------------------------

enum { Q_GAZETTE, Q_ENDDAY, Q_COLLECT, Q_OPTIONS, Q_COUNT };
static const char *const Q_KEYS[Q_COUNT] = {"quick.gazette", "quick.endday", "quick.collect", "quick.options"};
static const char *const Q_BTN[Q_COUNT] = {"Y", "A", "X", "SELECT"};

bool quick_active(void) { return (IN.held & KEY_L) && (IN.held & KEY_R) && !ui_modal_active(); }

static void quick_do(unsigned k) {
    switch (k) {
    case Q_GAZETTE: app_go(SCR_GAZETTE); break;
    case Q_ENDDAY: farm_endday_ask(); break;
    case Q_COLLECT: app_collect_all(); break;
    default: options_open(); break;
    }
}

#define Q_W 140
#define Q_H 70

static void q_rect(unsigned k, float *x, float *y) {
    *x = 14 + (k % 2) * (Q_W + 12);
    *y = 40 + (k / 2) * (Q_H + 12);
}

void quick_input(void) {
    if (IN.down & KEY_Y) quick_do(Q_GAZETTE);
    else if (IN.down & KEY_A) quick_do(Q_ENDDAY);
    else if (IN.down & KEY_X) quick_do(Q_COLLECT);
    else if (IN.down & KEY_SELECT) quick_do(Q_OPTIONS);
    else
        for (unsigned k = 0; k < Q_COUNT; k++) {
            float x, y;
            q_rect(k, &x, &y);
            if (ui_tap(x, y, Q_W, Q_H)) {
                quick_do(k);
                break;
            }
        }
}

void quick_draw(void) {
    draw_rect(0, 0, BOT_W, SCR_H, COL_SHADE);
    draw_text(BOT_W / 2, 12, 13, COL_PAPER, ALIGN_CENTER, 0, T("quick.title"));
    for (unsigned k = 0; k < Q_COUNT; k++) {
        float x, y;
        q_rect(k, &x, &y);
        ui_button(x, y, Q_W, Q_H, T(Q_KEYS[k]), false, true);
        draw_text(x + Q_W / 2, y + Q_H - 18, 10, COL_INK2, ALIGN_CENTER, 0, Q_BTN[k]);
    }
    draw_text(BOT_W / 2, SCR_H - 22, 10, COL_PAPER, ALIGN_CENTER, BOT_W - 20, T("quick.help"));
}

// --- Gazzetta ---------------------------------------------------------------------------------

static gazette g_gz;
static unsigned g_gz_scroll;

#define GZ_LINES 24
#define GZ_LINE 120
static char g_lines[GZ_LINES][GZ_LINE];
static unsigned g_lines_n;

static void line_add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void line_add(const char *fmt, ...) {
    if (g_lines_n >= GZ_LINES) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_lines[g_lines_n++], GZ_LINE, fmt, ap);
    va_end(ap);
}

static const char *weather_name(sim_weather w) {
    static char key[16];
    snprintf(key, sizeof(key), "weather.%d", (int)w);
    return T(key);
}

static void gazette_lines(void) {
    gazette_build(&A.f, &A.fd, &A.gd, A.f.last_seen, &g_gz);
    const gazette *g = &g_gz;
    g_lines_n = 0;
    char buf[96];
    line_add(T("gz.weather"), weather_name(g->weather));
    if (g->forecast_n) {
        buf[0] = 0;
        for (unsigned k = 0; k < g->forecast_n; k++) {
            size_t n = strlen(buf);
            snprintf(buf + n, sizeof(buf) - n, "%s%s", k ? ", " : "", weather_name(g->forecast[k]));
        }
        line_add(T("gz.forecast"), buf);
    }
    for (unsigned k = 0; k < g->trend_n; k++) {
        int pct = (int)((g->trend[k] - 1.0f) * 100.0f + (g->trend[k] >= 1.0f ? 0.5f : -0.5f));
        line_add(T(pct >= 0 ? "gz.trend_up" : "gz.trend_down"), res_name(g->trend_res[k]), pct >= 0 ? pct : -pct);
    }
    if (g->fair_today) line_add("%s", T(g->grand_fair ? "gz.grand_fair_today" : "gz.fair_today"));
    else if (g->fair_tomorrow) line_add("%s", T(g->grand_fair ? "gz.grand_fair_tomorrow" : "gz.fair_tomorrow"));
    if (g->vendor_today) line_add("%s", T("gz.vendor_today"));
    else if (g->vendor_tomorrow) line_add("%s", T("gz.vendor_tomorrow"));
    if (g->auction_today || g->auction_tomorrow) {
        line_add("%s", T(g->auction_today ? "gz.auction_today" : "gz.auction_tomorrow"));
        for (unsigned k = 0; k < FARM_LOTS; k++) {
            const farm_lot *l = &g->lots[k];
            if (l->kind == LOT_RES) line_add("  - %u %s", (unsigned)l->qty, res_name(l->res));
            else if (l->kind == LOT_EGG) line_add("  - %s", T("gz.lot_egg"));
        }
    }
    if (g->legend_rumor) line_add("%s", T("gz.legend"));
    for (unsigned k = 0; k < g->market_boost_n; k++) line_add(T("gz.boost"), res_name(g->market_boost[k]));
    if (g->work >= 0 && (unsigned)g->work < A.fd.work_count) {
        const fd_work *w = &A.fd.works[g->work];
        line_add(T("gz.work"), w->name[app_lang()][0] ? w->name[app_lang()] : w->name[0], g->work_percent);
    }
    if (g->tickets) {
        char m[32];
        ui_money(m, sizeof(m), g->tickets);
        line_add(T("gz.tickets"), m);
    }
    if (g->contest_res >= 0) line_add(T(g->contest_new ? "gz.contest_new" : "gz.contest"), res_name(g->contest_res));
    if (g->birthday) line_add("%s", T("gz.birthday"));
}

void gazette_input(void) {
    if (IN.down & (KEY_B | KEY_A)) {
        app_go(SCR_HOME);
        return;
    }
    if ((IN.down & KEY_DOWN) && g_gz_scroll + 12 < g_lines_n) g_gz_scroll++;
    if ((IN.down & KEY_UP) && g_gz_scroll) g_gz_scroll--;
}

void gazette_top(void) {
    gazette_lines();
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    char key[16], buf[96];
    snprintf(key, sizeof(key), "wday.%d", g_gz.date.wday);
    snprintf(buf, sizeof(buf), T("gz.head"), T(key), g_gz.date.day, g_gz.date.month);
    draw_text(TOP_W / 2, 14, 16, COL_INK, ALIGN_CENTER, TOP_W - 40, buf);
    draw_rect(20, 36, TOP_W - 40, 1, COL_WOOD2);
    if (g_gz_scroll + 12 > g_lines_n) g_gz_scroll = g_lines_n > 12 ? g_lines_n - 12 : 0;
    for (unsigned k = 0; k < 12 && g_gz_scroll + k < g_lines_n; k++)
        draw_text(22, 44 + k * 15, 11, COL_INK, ALIGN_LEFT, TOP_W - 52, g_lines[g_gz_scroll + k]);
    if (g_lines_n > 12) ui_scrollbar(TOP_W - 22, 44, 12 * 15, g_gz_scroll, 12, g_lines_n);
}

void gazette_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("quick.gazette"));
    ui_paper(8, BAR_H + 24, BOT_W - 16, 150);
    char text[FD_TEXT * 2];
    float y = BAR_H + 32;
    if (g_gz.title >= 0) {
        const char *t = story_title_name(&A.f, &A.fd, app_lang());
        if (t) {
            snprintf(text, sizeof(text), T("gz.title"), t);
            draw_text(18, y, 10, COL_LEAF2, ALIGN_LEFT, BOT_W - 36, text);
            y += 16;
        }
    }
    if (gazette_news_text(&A.f, &A.fd, &g_gz, app_lang(), text, sizeof(text))) {
        draw_text(18, y, 11, COL_BERRY, ALIGN_LEFT, 0, T("gz.news"));
        y += 14 + ui_text_wrap(18, y + 14, BOT_W - 36, 10, COL_INK, text) + 6;
    }
    if (g_gz.tip >= 0 && (unsigned)g_gz.tip < A.fd.tip_count) {
        const fd_text *tip = &A.fd.tips[g_gz.tip];
        draw_text(18, y, 11, COL_LEAF2, ALIGN_LEFT, 0, T("gz.tip"));
        ui_text_wrap(18, y + 14, BOT_W - 36, 10, COL_INK2, tip->text[app_lang()][0] ? tip->text[app_lang()] : tip->text[0]);
    }
    if (ui_button_tap(BOT_W / 2 - 60, SCR_H - 34, 120, 24, T("ui.close"), true, true)) app_go(SCR_HOME);
}

// --- Mentre eri via ---------------------------------------------------------------------------

static unsigned g_away_scroll;
static screen_id g_away_back = SCR_HOME;
#define AWAY_VISIBLE 13

bool away_prepare(const sim_report *r) {
    if (!summary_worth(r)) return false;
    A.away_n = summary_build(&A.fd, &A.gd, r, A.away, SUMMARY_MAX);
    if (!A.away_n) return false;
    g_away_scroll = 0;
    if (A.scr != SCR_AWAY) g_away_back = A.scr;
    app_go(SCR_AWAY);
    return true;
}

static void away_close(void) { app_go(g_away_back == SCR_AWAY ? SCR_HOME : g_away_back); }

void away_input(void) {
    if (IN.down & (KEY_A | KEY_B)) {
        away_close();
        return;
    }
    if ((IN.down & KEY_DOWN) && g_away_scroll + AWAY_VISIBLE < A.away_n) g_away_scroll++;
    if ((IN.down & KEY_UP) && g_away_scroll) g_away_scroll--;
}

void away_top(void) {
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    draw_text(TOP_W / 2, 14, 15, COL_INK, ALIGN_CENTER, 0, T("away.title"));
    for (unsigned k = 0; k < AWAY_VISIBLE && g_away_scroll + k < A.away_n; k++)
        draw_text(22, 38 + k * 14, 10, COL_INK, ALIGN_LEFT, TOP_W - 52, A.away[g_away_scroll + k].text);
    if (A.away_n > AWAY_VISIBLE) ui_scrollbar(TOP_W - 22, 38, AWAY_VISIBLE * 14, g_away_scroll, AWAY_VISIBLE, A.away_n);
}

void away_bottom(void) {
    ui_wood_bg();
    ui_paper(16, 40, BOT_W - 32, 110);
    ui_text_wrap(28, 52, BOT_W - 56, 11, COL_INK2, T("away.info"));
    if (ui_button_tap(BOT_W / 2 - 60, 170, 120, 28, T("away.ok"), true, true)) away_close();
}
