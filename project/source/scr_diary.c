// scr_diary.c - Diario: obiettivi, collezioni, Storia (capitoli e titoli), Almanacco e
// statistiche. Solo lettura, a parte la scelta del titolo del fattore.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "diary.h"
#include "lang.h"
#include "stats.h"
#include "story.h"

#define CONTENT_Y (BAR_H + 22)
#define LIST_Y (CONTENT_Y + 26)
#define ROW 26
#define VISIBLE 6

enum { TAB_GOALS, TAB_COLL, TAB_STORY, TAB_ALMANAC, TAB_STATS, TAB_COUNT };

static unsigned g_tab;
static ui_list g_list;

static const char *fd_name(const char (*names)[FD_NAME]) {
    const char *s = names[app_lang()];
    return s[0] ? s : names[0];
}

// --- Contenuto delle pagine ------------------------------------------------------------------

#define COLL_ROWS 6
#define STAT_ROWS (INCOME_COUNT + 9)

static unsigned story_rows(void) { return A.f.story.chapters + A.fd.title_count; }

static unsigned rows(void) {
    switch (g_tab) {
    case TAB_GOALS: return A.fd.goal_count;
    case TAB_COLL: return COLL_ROWS;
    case TAB_STORY: return story_rows();
    case TAB_ALMANAC: return ALM_KIND_COUNT;
    default: return STAT_ROWS;
    }
}

static void title_done(int yes, void *ctx) {
    int k = (int)(intptr_t)ctx;
    if (yes != 1) return;
    if (story_set_title(&A.f, &A.fd, k)) {
        app_changed(false);
        ui_toast("%s", T(k < 0 ? "diary.title_off" : "diary.title_set"));
    }
}

static void activate(int i) {
    if (g_tab != TAB_STORY || i < A.f.story.chapters) return;
    int k = i - A.f.story.chapters;
    if (!story_title_got(&A.f, (unsigned)k)) {
        ui_toast("%s", T("diary.title_locked"));
        return;
    }
    char text[160];
    if (A.f.story.title == k) {
        ui_confirm(T("diary.title_off_ask"), title_done, (void *)(intptr_t)-1);
        return;
    }
    snprintf(text, sizeof(text), T("diary.title_ask"), fd_name(A.fd.titles[k].name));
    ui_confirm(text, title_done, (void *)(intptr_t)k);
}

void diary_input(void) {
    if (IN.down & KEY_B) {
        app_go(SCR_HOME);
        return;
    }
    if (IN.down & KEY_Y) {
        g_tab = (g_tab + 1) % TAB_COUNT;
        g_list = (ui_list){0, 0};
    }
    int n = (int)rows();
    ui_list_keys(&g_list, n, VISIBLE);
    if ((IN.down & KEY_A) && n) activate(g_list.sel);
    int t = ui_list_touch(&g_list, 0, LIST_Y, BOT_W - 8, ROW, VISIBLE, n);
    if (t >= 0) {
        if (t == g_list.sel) activate(t);
        else g_list.sel = t;
    }
}

// Riga: testo a sinistra, valore a destra, barra facoltativa (v < 0 = niente barra).
static void row_box(int r, bool sel, bool dim) {
    float y = LIST_Y + r * ROW;
    draw_panel(4, y, BOT_W - 16, ROW - 2, 5, sel ? COL_SUN : dim ? COL_PAPER2 : COL_PAPER, COL_WOOD2, 1);
}

static void row_goal(int r, unsigned k, bool sel) {
    const fd_goal *g = &A.fd.goals[k];
    bool done = diary_done(&A.f, k);
    uint64_t v = diary_progress(&A.f, &A.fd, k);
    if (v > g->target) v = g->target;
    float y = LIST_Y + r * ROW;
    row_box(r, sel, done);
    draw_text(10, y + 3, 10, done ? COL_INK2 : COL_INK, ALIGN_LEFT, 200, fd_name(g->name));
    char buf[48];
    if (done) snprintf(buf, sizeof(buf), "%s", T("diary.done"));
    else snprintf(buf, sizeof(buf), "%llu/%lu", (unsigned long long)v, (unsigned long)g->target);
    draw_text(BOT_W - 18, y + 3, 10, done ? COL_LEAF2 : COL_INK2, ALIGN_RIGHT, 90, buf);
    ui_bar(10, y + 16, BOT_W - 36, 4, g->target ? (float)v / (float)g->target : 1.0f, done ? COL_LEAF : COL_SUN);
}

static void count_text(char *buf, size_t size, diary_count c) {
    if (c.total) snprintf(buf, size, "%u/%u", c.got, c.total);
    else snprintf(buf, size, "%u", c.got);
}

static void row_kv(int r, bool sel, const char *label, const char *value, float bar) {
    float y = LIST_Y + r * ROW;
    row_box(r, sel, false);
    draw_text(10, y + (bar >= 0 ? 3 : 6), 11, COL_INK, ALIGN_LEFT, 190, label);
    draw_text(BOT_W - 18, y + (bar >= 0 ? 3 : 6), 11, COL_INK2, ALIGN_RIGHT, 100, value);
    if (bar >= 0) ui_bar(10, y + 17, BOT_W - 36, 4, bar, COL_LEAF);
}

static void row_coll(int r, unsigned k, bool sel, const diary_collections *c) {
    const diary_count *v[COLL_ROWS] = {&c->legends, &c->museum, &c->bestiary, &c->registry, &c->plaques, &c->goals};
    char key[16], buf[24];
    snprintf(key, sizeof(key), "coll.%u", k);
    count_text(buf, sizeof(buf), *v[k]);
    row_kv(r, sel, T(key), buf, v[k]->total ? (float)v[k]->got / (float)v[k]->total : -1.0f);
}

static void row_story(int r, unsigned i, bool sel) {
    float y = LIST_Y + r * ROW;
    if (i < A.f.story.chapters) {
        row_box(r, sel, false);
        char buf[64];
        snprintf(buf, sizeof(buf), T("diary.chapter"), i + 1, fd_name(A.fd.chapters[i].name));
        draw_text(10, y + 6, 11, COL_INK, ALIGN_LEFT, BOT_W - 40, buf);
        return;
    }
    unsigned k = i - A.f.story.chapters;
    bool got = story_title_got(&A.f, k);
    row_box(r, sel, !got);
    draw_text(10, y + 6, 11, got ? COL_INK : COL_DISABLED, ALIGN_LEFT, 200, got ? fd_name(A.fd.titles[k].name) : "???");
    if (A.f.story.title == (int)k) draw_text(BOT_W - 18, y + 6, 10, COL_LEAF2, ALIGN_RIGHT, 0, T("diary.title_on"));
    else draw_text(BOT_W - 18, y + 6, 10, COL_WOOD, ALIGN_RIGHT, 0, T("diary.title"));
}

static void row_almanac(int r, unsigned k, bool sel) {
    char key[16], buf[24];
    snprintf(key, sizeof(key), "alm.%u", k);
    unsigned got = almanac_count(&A.f, &A.fd, (almanac_kind)k), total = almanac_total(&A.fd, (almanac_kind)k);
    snprintf(buf, sizeof(buf), "%u/%u", got, total);
    row_kv(r, sel, T(key), buf, total ? (float)got / (float)total : 0.0f);
}

static uint64_t produced_total(void) {
    uint64_t n = 0;
    for (unsigned r = 0; r < FARM_STATS_RES; r++) n += A.f.stats.produced[r];
    return n;
}

static void row_stat(int r, unsigned k, bool sel) {
    const farm_stats *s = &A.f.stats;
    char key[16], buf[32];
    if (k < INCOME_COUNT) {
        snprintf(key, sizeof(key), "inc.%u", k);
        float y = LIST_Y + r * ROW;
        row_box(r, sel, false);
        draw_text(10, y + 6, 11, COL_INK, ALIGN_LEFT, 190, T(key));
        ui_draw_money(BOT_W - 18, y + 6, 11, COL_INK2, ALIGN_RIGHT, (int64_t)s->income[k]);
        return;
    }
    k -= INCOME_COUNT;
    uint64_t v = 0;
    switch (k) {
    case 0: v = produced_total(); break;
    case 1: v = s->stars3; break;
    case 2: v = s->work_min / 60; break;
    case 3: v = s->batches; break;
    case 4: v = s->hatched; break;
    case 5: v = s->trips; break;
    case 6: v = s->levelups; break;
    case 7: v = s->coins_bought; break;
    default: v = s->coins_sold; break;
    }
    snprintf(key, sizeof(key), "stat.%u", k);
    char num[32];
    ui_money(num, sizeof(num), (int64_t)v);
    snprintf(buf, sizeof(buf), "%s", num);
    row_kv(r, sel, T(key), buf, -1.0f);
}

void diary_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("home.diary"));
    const char *tabs[TAB_COUNT] = {T("diary.goals"), T("diary.coll"), T("diary.story"), T("diary.almanac"),
                                   T("diary.stats")};
    int t = ui_tabs(4, CONTENT_Y, BOT_W - 8, tabs, TAB_COUNT, g_tab);
    if (t >= 0 && (unsigned)t != g_tab) {
        g_tab = (unsigned)t;
        g_list = (ui_list){0, 0};
    }
    int n = (int)rows();
    ui_list_fix(&g_list, n, VISIBLE);
    if (!n) {
        draw_text(BOT_W / 2, 120, 12, COL_PAPER, ALIGN_CENTER, BOT_W - 20, T("diary.empty"));
        return;
    }
    diary_collections coll;
    if (g_tab == TAB_COLL) diary_collect(&A.f, &A.fd, &A.gd, &coll);
    for (int r = 0; r < VISIBLE && g_list.top + r < n; r++) {
        unsigned i = (unsigned)(g_list.top + r);
        bool sel = (int)i == g_list.sel;
        switch (g_tab) {
        case TAB_GOALS: row_goal(r, i, sel); break;
        case TAB_COLL: row_coll(r, i, sel, &coll); break;
        case TAB_STORY: row_story(r, i, sel); break;
        case TAB_ALMANAC: row_almanac(r, i, sel); break;
        default: row_stat(r, i, sel); break;
        }
    }
    ui_scrollbar(BOT_W - 8, LIST_Y, VISIBLE * ROW, (unsigned)g_list.top, VISIBLE, (unsigned)n);
    draw_text(BOT_W / 2, SCR_H - 14, 9, COL_WOOD3, ALIGN_CENTER, BOT_W - 12, T("diary.help"));
}

// --- Schermo superiore ------------------------------------------------------------------------

static void top_goal(unsigned k) {
    const fd_goal *g = &A.fd.goals[k];
    char buf[160];
    draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, TOP_W - 40, fd_name(g->name));
    uint64_t v = diary_progress(&A.f, &A.fd, k);
    bool done = diary_done(&A.f, k);
    snprintf(buf, sizeof(buf), T("diary.progress"), (unsigned long long)(v > g->target ? g->target : v),
             (unsigned long)g->target);
    draw_text(20, 44, 12, COL_INK2, ALIGN_LEFT, 0, buf);
    ui_bar(20, 64, TOP_W - 40, 8, g->target ? (float)(v > g->target ? g->target : v) / (float)g->target : 1.0f,
           done ? COL_LEAF : COL_SUN);
    draw_text(20, 88, 12, COL_INK, ALIGN_LEFT, 0, T("diary.reward"));
    float y = 108;
    if (g->money) {
        ui_draw_money(32, y, 12, COL_INK, ALIGN_LEFT, g->money);
        y += 20;
    }
    if (g->res >= 0 && g->qty) {
        ui_res_icon(32, y - 2, 18, &A.fd, g->res);
        snprintf(buf, sizeof(buf), "%u %s", g->qty, res_name(g->res));
        draw_text(56, y, 12, COL_INK, ALIGN_LEFT, 0, buf);
        y += 22;
    }
    if (g->rep) {
        snprintf(buf, sizeof(buf), T("diary.rep"), g->rep);
        draw_text(32, y, 12, COL_INK, ALIGN_LEFT, 0, buf);
        y += 20;
    }
    draw_text(20, SCR_H - 34, 11, done ? COL_LEAF2 : COL_INK2, ALIGN_LEFT, 0, T(done ? "diary.goal_done" : "diary.goal_open"));
}

static void top_story(unsigned i) {
    if (i < A.f.story.chapters) {
        const fd_chapter *ch = &A.fd.chapters[i];
        char buf[64];
        snprintf(buf, sizeof(buf), T("diary.chapter"), i + 1, fd_name(ch->name));
        draw_text(20, 14, 14, COL_INK, ALIGN_LEFT, TOP_W - 40, buf);
        const char *text = ch->text[app_lang()] ? ch->text[app_lang()] : ch->text[0];
        if (text) ui_text_wrap(20, 36, TOP_W - 40, 10, COL_INK2, text);
        return;
    }
    unsigned k = i - A.f.story.chapters;
    draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 0, T("diary.titles"));
    ui_text_wrap(20, 44, TOP_W - 40, 12, COL_INK2,
                 T(story_title_got(&A.f, k) ? "diary.title_info" : "diary.title_hidden"));
    const char *cur = story_title_name(&A.f, &A.fd, app_lang());
    char buf[96];
    snprintf(buf, sizeof(buf), T("diary.title_now"), cur ? cur : T("diary.title_none"));
    draw_text(20, SCR_H - 40, 12, COL_INK, ALIGN_LEFT, TOP_W - 40, buf);
}

void diary_top(void) {
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    int n = (int)rows();
    if (g_tab == TAB_GOALS && n) {
        top_goal((unsigned)g_list.sel);
        return;
    }
    if (g_tab == TAB_STORY && n) {
        top_story((unsigned)g_list.sel);
        return;
    }
    static const char *const TITLES[TAB_COUNT] = {"diary.goals", "diary.coll", "diary.story", "diary.almanac", "diary.stats"};
    static const char *const INFO[TAB_COUNT] = {"diary.info_goals", "diary.info_coll", "diary.info_story",
                                                "diary.info_almanac", "diary.info_stats"};
    draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 0, T(TITLES[g_tab]));
    ui_text_wrap(20, 44, TOP_W - 40, 12, COL_INK2, T(INFO[g_tab]));
    if (g_tab == TAB_STATS) {
        char buf[96], num[32];
        ui_money(num, sizeof(num), (int64_t)A.f.stats.festival[0] + A.f.stats.festival[1] + A.f.stats.festival[2] +
                                       A.f.stats.festival[3]);
        snprintf(buf, sizeof(buf), T("diary.festival"), num);
        draw_text(20, 140, 12, COL_INK, ALIGN_LEFT, 0, buf);
        draw_text(20, 164, 12, COL_INK, ALIGN_LEFT, 0, T("diary.income_total"));
        ui_draw_money(TOP_W - 30, 164, 12, COL_INK, ALIGN_RIGHT, (int64_t)stats_income_total(&A.f));
        if (A.f.stats.shiny) draw_text(20, 188, 12, COL_LEAF2, ALIGN_LEFT, 0, T("diary.shiny"));
    }
}
