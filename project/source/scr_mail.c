// scr_mail.c - Posta: lettere dalla piu' recente, testo sullo schermo superiore,
// ritiro dei premi (A) e cestino per le lettere senza premi (X, con conferma).
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "audio.h"
#include "lang.h"
#include "mail.h"

#define CONTENT_Y (BAR_H + 22)
#define LIST_Y (CONTENT_Y + 4)
#define ROW 28
#define VISIBLE 6

static ui_list g_list;

// Riga k della lista = lettera dalla piu' recente.
static int mail_at(int k) { return (int)A.f.mail_count - 1 - k; }

static const char *mail_from(const farm_mail *m) {
    if (m->client >= 0 && (unsigned)m->client < A.fd.client_count) return A.fd.clients[m->client].name[app_lang()];
    char key[24];
    snprintf(key, sizeof(key), "mfrom.%d", (int)m->kind);
    const char *s = T(key);
    return strcmp(s, key) ? s : T("mfrom.farm");
}

static const char *mail_subject(const farm_mail *m) {
    static char buf[96];
    if (m->kind == MAIL_STORY && m->param < A.fd.chapter_count) return A.fd.chapters[m->param].name[app_lang()];
    if (m->kind == MAIL_GOAL && m->param < A.fd.goal_count) {
        snprintf(buf, sizeof(buf), T("mail.goal_subject"), A.fd.goals[m->param].name[app_lang()]);
        return buf;
    }
    snprintf(buf, sizeof(buf), "mkind.%d", (int)m->kind);
    return T(buf);
}

static void claim(int idx) {
    int mon = -1;
    bool legend = A.f.mail[idx].kind == MAIL_LEGEND;
    mail_claim_result r = mail_claim(&A.f, &A.fd, &A.gd, (unsigned)idx, &mon);
    switch (r) {
    case MAIL_CLAIM_OK:
        audio_play(legend && mon >= 0 ? SFX_LEGEND : SFX_ORDER);
        if (mon >= 0) ui_toast(T("mail.got_mon"), mon_name(&A.f.mons[mon]));
        else ui_toast("%s", T("mail.claimed"));
        app_changed(true);
        break;
    case MAIL_CLAIM_NO_BED: ui_toast("%s", T("mail.no_bed")); break;
    default: break;
    }
}

static void open_row(int k) {
    int idx = mail_at(k);
    if (idx < 0) return;
    farm_mail *m = &A.f.mail[idx];
    if (!m->read) {
        mail_mark_read(&A.f, (unsigned)idx);
        app_changed(false);
    }
    if (mail_has_prize(m)) claim(idx);
}

static void delete_done(int yes, void *ctx) {
    int idx = (int)(intptr_t)ctx;
    if (yes != 1 || idx < 0 || (unsigned)idx >= A.f.mail_count) return;
    mail_delete(&A.f, (unsigned)idx);
    app_changed(false);
    ui_list_fix(&g_list, (int)A.f.mail_count, VISIBLE);
}

static void ask_delete(int k) {
    int idx = mail_at(k);
    if (idx < 0) return;
    if (mail_has_prize(&A.f.mail[idx])) {
        ui_toast("%s", T("mail.has_prize"));
        return;
    }
    ui_confirm(T("mail.delete_ask"), delete_done, (void *)(intptr_t)idx);
}

void mail_input(void) {
    int n = (int)A.f.mail_count;
    if (IN.down & KEY_B) {
        app_go(SCR_HOME);
        return;
    }
    ui_list_keys(&g_list, n, VISIBLE);
    if (!n) return;
    if (IN.down & KEY_A) open_row(g_list.sel);
    if (IN.down & KEY_X) ask_delete(g_list.sel);
    int t = ui_list_touch(&g_list, 0, LIST_Y, BOT_W - 8, ROW, VISIBLE, n);
    if (t >= 0) {
        if (t == g_list.sel) open_row(t);
        else g_list.sel = t;
    }
}

void mail_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T("home.mail"));
    int n = (int)A.f.mail_count;
    if (!n) {
        ui_paper(16, 80, BOT_W - 32, 50);
        draw_text(BOT_W / 2, 96, 12, COL_INK2, ALIGN_CENTER, BOT_W - 50, T("mail.none"));
        return;
    }
    ui_list_fix(&g_list, n, VISIBLE);
    char buf[64];
    for (int r = 0; r < VISIBLE && g_list.top + r < n; r++) {
        int k = g_list.top + r;
        const farm_mail *m = &A.f.mail[mail_at(k)];
        float y = LIST_Y + r * ROW;
        bool sel = k == g_list.sel;
        draw_panel(4, y, BOT_W - 16, ROW - 3, 5, sel ? COL_SUN : m->read ? COL_PAPER2 : COL_PAPER, COL_WOOD2, 1);
        if (!m->read) draw_rrect(9, y + 9, 7, 7, 3.5f, COL_BERRY);
        draw_text(22, y + 2, 11, COL_INK, ALIGN_LEFT, 190, mail_subject(m));
        draw_text(22, y + 14, 9, COL_INK2, ALIGN_LEFT, 150, mail_from(m));
        sim_date d;
        sim_date_from_minutes(m->time, &d);
        snprintf(buf, sizeof(buf), "%d/%d %02d:%02d", d.day, d.month, d.hour, d.minute);
        draw_text(BOT_W - 18, y + 3, 9, COL_INK2, ALIGN_RIGHT, 0, buf);
        if (mail_has_prize(m)) draw_text(BOT_W - 18, y + 14, 9, COL_LEAF2, ALIGN_RIGHT, 0, T("mail.prize"));
    }
    ui_scrollbar(BOT_W - 8, LIST_Y, VISIBLE * ROW, (unsigned)g_list.top, VISIBLE, (unsigned)n);
    draw_text(BOT_W / 2, SCR_H - 16, 9, COL_WOOD3, ALIGN_CENTER, BOT_W - 12, T("mail.help"));
}

void mail_top(void) {
    ui_wood_bg();
    ui_paper(8, 8, TOP_W - 16, SCR_H - 16);
    if (!A.f.mail_count) return;
    ui_list_fix(&g_list, (int)A.f.mail_count, VISIBLE); // lo schermo superiore si disegna per primo
    const farm_mail *m = &A.f.mail[mail_at(g_list.sel)];
    char buf[160];
    draw_text(20, 16, 15, COL_INK, ALIGN_LEFT, 360, mail_subject(m));
    snprintf(buf, sizeof(buf), "%s %s", T("mail.from"), mail_from(m));
    draw_text(20, 38, 11, COL_INK2, ALIGN_LEFT, 360, buf);
    float y = 58;
    // Testo: i capitoli della Storia hanno il loro, le altre lettere una frase per tipo.
    const char *body = NULL;
    if (m->kind == MAIL_STORY && m->param < A.fd.chapter_count) body = A.fd.chapters[m->param].text[app_lang()];
    if (!body) {
        snprintf(buf, sizeof(buf), "mtext.%d", (int)m->kind);
        body = T(buf);
        if (!strcmp(body, buf)) body = NULL;
    }
    if (body) y += ui_text_wrap(20, y, TOP_W - 40, 11, COL_INK, body) + 6;
    // Premio.
    bool prize = m->money || (m->res >= 0 && m->qty) || m->species;
    if (prize) {
        draw_text(20, y, 11, COL_WOOD, ALIGN_LEFT, 0, T(m->claimed ? "mail.prize_taken" : "mail.prize_inside"));
        y += 18;
        if (m->money) {
            ui_draw_money(40, y, 12, COL_INK, ALIGN_LEFT, m->money);
            y += 18;
        }
        if (m->res >= 0 && m->qty) {
            ui_res_icon(40, y - 1, 16, &A.fd, m->res);
            snprintf(buf, sizeof(buf), "%u × %s", (unsigned)m->qty, res_name(m->res));
            draw_text(62, y, 12, COL_INK, ALIGN_LEFT, 300, buf);
            y += 20;
        }
        if (m->species) {
            const char *sp = gd_species_name(&A.gd, m->species);
            if (m->stars & MAIL_FLAG_EGG) snprintf(buf, sizeof(buf), "%s %s", T("mail.egg_of"), sp ? sp : "?");
            else snprintf(buf, sizeof(buf), "%s", sp ? sp : "?");
            draw_text(40, y, 12, COL_INK, ALIGN_LEFT, 320, buf);
            y += 18;
        }
    }
    if (mail_has_prize(m)) draw_text(TOP_W / 2, SCR_H - 30, 12, COL_LEAF2, ALIGN_CENTER, 0, T("mail.claim_hint"));
}
