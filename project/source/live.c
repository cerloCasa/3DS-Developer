// live.c - la giornata in diretta: GET /api/live/giornata e /api/live/gare/{id}.
//
// Giornata: sopra la classifica live, sotto le gare. A apre una gara.
// Gara: sopra le due formazioni affiancate, sotto il dettaglio del giocatore
// selezionato e il conto della squadra. X passa fra titolari e panchina.

#include <3ds.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "ui.h"

#define REFRESH_MS 60000

typedef struct {
    json_t *giornata;   // GiornataLive
    json_t *gara;       // GaraLive, NULL nella vista giornata
    int numero;         // giornata di lega chiesta (0 = quella attuale)
    ui_list gare;
    int lato, riga;     // selezione nella gara: 0 casa, 1 ospite
    bool panchina;
    u64 caricato;
} live_state;

// --- Testi -----------------------------------------------------------------

static void numero(double v, char *out, size_t n) {
    if ((long long)(v * 10) % 10 == 0) snprintf(out, n, "%.0f", v);
    else snprintf(out, n, "%.1f", v);
}

static const char *sigla_evento(const char *e) {
    static const struct { const char *ev, *s; } T[] = {
        {"GolSegnato", "Gol"},      {"RigoreSegnato", "Rig"},   {"Assist", "As"},
        {"AssistSoft", "As-"},      {"AssistGold", "As+"},      {"Ammonizione", "Amm"},
        {"Espulsione", "Esp"},      {"GolSubitoPortiere", "GS"}, {"RigoreParato", "RP"},
        {"RigoreSbagliato", "RS"},  {"Autogol", "AG"},          {"PortiereImbattuto", "PI"},
        {"GolVittoria", "GV"},      {"GolPareggio", "GP"},      {"MiglioreInCampo", "MVP"},
        {"Infortunio", "Inf"},      {"UltimoPassaggio", "UP"},  {"GolAnnullatoDalVar", "VAR"},
    };
    for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++)
        if (!strcmp(T[i].ev, e)) return T[i].s;
    return NULL; // Entrato/Uscito: lo dice gia' lo stato
}

static const char *etichetta_voce(const char *t) {
    if (!strcmp(t, "stadio")) return "Bonus stadio";
    if (!strcmp(t, "modulo")) return "Bonus modulo";
    if (!strcmp(t, "capitano")) return "Capitano";
    if (!strcmp(t, "modificatore")) return "Modificatore difesa";
    if (!strcmp(t, "fuori_ruolo")) return "Fuori ruolo";
    if (!strcmp(t, "multa")) return "Multa";
    return t;
}

// "M3412" -> "3-4-1-2"
static void etichetta_modulo(const char *m, char *out, size_t n) {
    size_t o = 0;
    for (const char *p = m + (m[0] == 'M'); *p && o + 2 < n; p++) {
        if (o) out[o++] = '-';
        out[o++] = *p;
    }
    out[o] = 0;
}

// --- Caricamento ------------------------------------------------------------

static bool carica_giornata(live_state *s) {
    char path[64] = "/live/giornata";
    if (s->numero > 0) snprintf(path, sizeof(path), "/live/giornata?giornata=%d", s->numero);
    json_t *g = NULL;
    api_esito e = api_get(path, &g);
    if (!e.ok) {
        if (mostra_errore("Live non disponibile", &e)) return false;
        return true;
    }
    json_decref(s->giornata);
    s->giornata = g;
    if (!jnull(g, "giornata")) s->numero = (int)ji(g, "giornata");
    ui_list_set_count(&s->gare, (int)json_array_size(ja(g, "gare")));
    s->caricato = osGetTime();
    return true;
}

static bool carica_gara(live_state *s, long long id) {
    char path[64];
    snprintf(path, sizeof(path), "/live/gare/%lld", id);
    json_t *g = NULL;
    api_esito e = api_get(path, &g);
    if (!e.ok) return !mostra_errore("Gara non disponibile", &e);
    json_decref(s->gara);
    s->gara = g;
    s->caricato = osGetTime();
    return true;
}

static json_t *lato_gara(live_state *s, int lato) { return jo(s->gara, lato ? "ospite" : "casa"); }

static json_t *giocatori_lato(live_state *s, int lato) {
    return ja(lato_gara(s, lato), s->panchina ? "panchina" : "titolari");
}

static void clamp_riga(live_state *s) {
    int n = (int)json_array_size(giocatori_lato(s, s->lato));
    if (s->riga >= n) s->riga = n - 1;
    if (s->riga < 0) s->riga = 0;
}

// --- Vista giornata ---------------------------------------------------------

static void draw_classifica(live_state *s) {
    json_t *g = s->giornata;
    char tit[64], agg[32] = "";
    if (!jnull(g, "giornata")) snprintf(tit, sizeof(tit), "LIVE  ·  %lldª giornata", ji(g, "giornata"));
    else snprintf(tit, sizeof(tit), "LIVE  ·  %lldª di Serie A", ji(g, "giornata_serie_a"));
    time_t t = ui_parse_iso(js(g, "aggiornato"));
    if (t) {
        char o[8];
        ui_fmt_ora(t, o, sizeof(o));
        snprintf(agg, sizeof(agg), "%s  ·  agg. %s", js(g, "fase"), o);
    } else {
        snprintf(agg, sizeof(agg), "%s", js(g, "fase"));
    }
    ui_header(TOP_W, tit, agg);

    float y = 34;
    ui_text(14, y, 11, COL_MUTED, AL_LEFT, 0, "#");
    ui_text(34, y, 11, COL_MUTED, AL_LEFT, 0, "Squadra");
    ui_text(232, y, 11, COL_MUTED, AL_RIGHT, 0, "G");
    ui_text(272, y, 11, COL_MUTED, AL_RIGHT, 0, "Pt");
    ui_text(328, y, 11, COL_MUTED, AL_RIGHT, 0, "FP");
    ui_text(388, y, 11, COL_MUTED, AL_RIGHT, 0, "Oggi");
    y += 16;

    size_t i;
    json_t *r;
    json_array_foreach(ja(g, "classifica"), i, r) {
        if (y > SCR_H - 22) break;
        json_t *sq = jo(r, "squadra");
        bool mia = ji(sq, "id") == g_app.squadra_id;
        if (mia) ui_rrect(6, y - 2, TOP_W - 12, 22, 4, COL_SEL);
        else if (i % 2) ui_rect(6, y - 2, TOP_W - 12, 22, COL_BG2);
        ui_textf(14, y + 1, 14, COL_MUTED, AL_LEFT, 0, "%lld", ji(r, "posizione"));
        ui_text(34, y + 1, 14, mia ? COL_GOLD : COL_TEXT, AL_LEFT, 170, js(sq, "nome"));
        ui_textf(232, y + 1, 14, COL_MUTED, AL_RIGHT, 0, "%lld", ji(r, "giocate"));
        ui_textf(272, y + 1, 14, COL_TEXT, AL_RIGHT, 0, "%lld", ji(r, "punti"));
        char fp[16];
        numero(jd(r, "fantapunti"), fp, sizeof(fp));
        ui_text(328, y + 1, 14, COL_MUTED, AL_RIGHT, 0, fp);
        json_t *oggi = jo(r, "oggi");
        if (oggi) {
            const char *es = js(oggi, "esito");
            u32 c = !strcmp(es, "V") ? COL_GREEN : !strcmp(es, "P") ? COL_RED : COL_GOLD;
            ui_textf(388, y + 1, 14, c, AL_RIGHT, 0, "%lld-%lld %s", ji(oggi, "gol_fatti"), ji(oggi, "gol_subiti"), es);
        }
        y += 22;
    }
}

static void draw_gare(live_state *s) {
    json_t *gare = ja(s->giornata, "gare");
    ui_list *l = &s->gare;
    if (!json_array_size(gare)) {
        ui_text(BOT_W / 2, 100, 14, COL_MUTED, AL_CENTER, 0, "Nessuna gara in questa giornata");
    }
    int vis = ui_list_visible(l);
    for (int k = 0; k < vis && l->scroll + k < l->count; k++) {
        int i = l->scroll + k;
        json_t *g = json_array_get(gare, i);
        json_t *c = jo(g, "casa"), *o = jo(g, "ospite");
        float y = l->y + k * l->row_h;
        bool sel = i == l->sel;
        bool mia = ji(c, "id") == g_app.squadra_id || ji(o, "id") == g_app.squadra_id;
        ui_panel(l->x, y + 2, l->w - 6, l->row_h - 4, 8, sel ? COL_SEL : COL_PANEL, sel ? COL_GOLD : mia ? COL_ORANGE : COL_LINE);
        json_t *lati[2] = {c, o};
        for (int j = 0; j < 2; j++) {
            float ry = y + 7 + j * 20;
            ui_text(l->x + 10, ry, 14, COL_TEXT, AL_LEFT, 170, js(lati[j], "nome"));
            if (!jnull(lati[j], "totale")) {
                char t[16];
                numero(jd(lati[j], "totale"), t, sizeof(t));
                ui_text(l->x + 236, ry, 14, COL_MUTED, AL_RIGHT, 0, t);
                ui_textf(l->x + l->w - 18, ry - 1, 16, COL_GOLD, AL_RIGHT, 0, "%lld", ji(lati[j], "gol"));
            } else {
                ui_text(l->x + l->w - 18, ry, 14, COL_MUTED, AL_RIGHT, 0, "-");
            }
        }
    }
    ui_list_scrollbar(l);
}

// --- Vista gara -------------------------------------------------------------

static void draw_lato(live_state *s, int lato, float x, float w) {
    json_t *l = lato_gara(s, lato);
    json_t *gs = giocatori_lato(s, lato);
    float y = 64;
    size_t i;
    json_t *g;
    json_array_foreach(gs, i, g) {
        if (y > SCR_H - 14) break;
        bool sel = s->lato == lato && s->riga == (int)i;
        if (sel) ui_rrect(x, y - 1, w, 15, 3, COL_SEL);
        const char *stato = js(g, "stato");
        u32 cn = !strcmp(stato, "esce") || !strcmp(stato, "scoperto") ? COL_MUTED : COL_TEXT;
        json_t *ruoli = ja(g, "ruoli");
        const char *r0 = json_string_value(json_array_get(ruoli, 0));
        ui_rect(x + 2, y + 1, 3, 11, r0 ? ruolo_colore(r0) : COL_LINE);
        char nome[64];
        const char *fascia = js(g, "fascia");
        snprintf(nome, sizeof(nome), "%s%s", js(g, "nome"),
                 !strcmp(fascia, "capitano") ? " (C)" : !strcmp(fascia, "vice_capitano") ? " (VC)" : "");
        ui_text(x + 8, y, 12, sel ? COL_GOLD : cn, AL_LEFT, w - 84, nome);

        // Segno dello stato: entrato, uscito, senza cambio.
        if (!strcmp(stato, "entra")) ui_text(x + w - 70, y, 11, COL_GREEN, AL_RIGHT, 0, "IN");
        else if (!strcmp(stato, "esce")) ui_text(x + w - 70, y, 11, COL_RED, AL_RIGHT, 0, "OUT");
        else if (!strcmp(stato, "scoperto")) ui_text(x + w - 70, y, 11, COL_RED, AL_RIGHT, 0, "X");
        if (jb(g, "fuori_ruolo")) ui_text(x + w - 88, y, 11, COL_ORANGE, AL_RIGHT, 0, "-1");

        char v[16], fv[16];
        if (jb(g, "sv")) snprintf(v, sizeof(v), "sv");
        else if (jnull(g, "voto")) snprintf(v, sizeof(v), "-");
        else numero(jd(g, "voto"), v, sizeof(v));
        if (jnull(g, "fantavoto")) snprintf(fv, sizeof(fv), "-");
        else numero(jd(g, "fantavoto"), fv, sizeof(fv));
        ui_text(x + w - 32, y, 12, COL_MUTED, AL_RIGHT, 0, v);
        double fvv = jd(g, "fantavoto"), vv = jd(g, "voto");
        u32 cf = jnull(g, "fantavoto") ? COL_MUTED : fvv > vv ? COL_GREEN : fvv < vv ? COL_RED : COL_TEXT;
        ui_text(x + w - 2, y, 12, cf, AL_RIGHT, 0, fv);
        y += 15;
    }
    if (!json_array_size(gs))
        ui_text(x + w / 2, 100, 12, COL_MUTED, AL_CENTER, w - 10, jnull(l, "modulo") ? "Senza formazione" : "Panchina vuota");
}

static void draw_gara_top(live_state *s) {
    json_t *g = s->gara;
    json_t *c = jo(g, "casa"), *o = jo(g, "ospite");
    char tit[64], fase[48];
    const char *f = js(g, "fase");
    snprintf(tit, sizeof(tit), "%s", jb(g, "ufficiale") ? "Gara  ·  ufficiale" : "Gara");
    snprintf(fase, sizeof(fase), "%s", !strcmp(f, "Live") ? "Finale simulato" : !strcmp(f, "Conclusa") ? "Finale" : f);
    ui_header(TOP_W, tit, fase);

    json_t *lati[2] = {c, o};
    for (int j = 0; j < 2; j++) {
        json_t *sq = jo(lati[j], "squadra");
        float cx = j ? TOP_W * 3 / 4 : TOP_W / 4;
        ui_text(cx, 30, 13, ji(sq, "id") == g_app.squadra_id ? COL_GOLD : COL_TEXT, AL_CENTER, 170, js(sq, "nome"));
        char tot[16], mod[16] = "";
        numero(jd(lati[j], "totale"), tot, sizeof(tot));
        if (!jnull(lati[j], "modulo")) etichetta_modulo(js(lati[j], "modulo"), mod, sizeof(mod));
        ui_textf(cx, 46, 11, COL_MUTED, AL_CENTER, 170, "%s pt  ·  %s", tot, mod[0] ? mod : "-");
    }
    ui_textf(TOP_W / 2, 32, 22, COL_GOLD, AL_CENTER, 0, "%lld-%lld", ji(c, "gol"), ji(o, "gol"));
    ui_rect(TOP_W / 2, 62, 1, SCR_H - 64, COL_LINE);
    draw_lato(s, 0, 4, TOP_W / 2 - 8);
    draw_lato(s, 1, TOP_W / 2 + 4, TOP_W / 2 - 8);
}

static void draw_gara_bottom(live_state *s) {
    json_t *g = json_array_get(giocatori_lato(s, s->lato), s->riga);
    json_t *l = lato_gara(s, s->lato);
    float y = 6;
    if (g) {
        char ruoli[32];
        ruoli_testo(ja(g, "ruoli"), ruoli, sizeof(ruoli));
        ui_text(10, y, 16, COL_GOLD, AL_LEFT, 200, js(g, "nome"));
        ui_textf(BOT_W - 10, y + 3, 12, COL_MUTED, AL_RIGHT, 100, "%s  ·  %s", ruoli, js(g, "club"));
        y += 22;
        json_t *p = jo(g, "partita");
        char riga[128], v[16] = "-", fv[16] = "-";
        if (!jnull(g, "voto")) numero(jd(g, "voto"), v, sizeof(v));
        if (!jnull(g, "fantavoto")) numero(jd(g, "fantavoto"), fv, sizeof(fv));
        snprintf(riga, sizeof(riga), "Voto %s  ·  Fantavoto %s%s", jb(g, "sv") ? "sv" : v, fv,
                 p ? "" : "  ·  non gioca");
        ui_text(10, y, 13, COL_TEXT, AL_LEFT, BOT_W - 20, riga);
        y += 18;
        size_t i;
        json_t *e;
        float x = 10;
        json_array_foreach(ja(g, "eventi"), i, e) {
            char ev[48];
            const char *sg = sigla_evento(js(e, "evento"));
            if (!sg) continue;
            if (!jnull(e, "minuto")) snprintf(ev, sizeof(ev), "%s %lld'", sg, ji(e, "minuto"));
            else snprintf(ev, sizeof(ev), "%s", sg);
            double b = jd(e, "bonus_malus");
            float w = ui_text_w(11, ev) + 8;
            if (x + w > BOT_W - 10) {
                x = 10;
                y += 17;
            }
            ui_chip(x, y, 11, COL_PANEL2, b > 0 ? COL_GREEN : b < 0 ? COL_RED : COL_TEXT, ev);
            x += w + 4;
        }
        y += 20;
    }

    // Il conto della squadra del giocatore selezionato.
    ui_rect(8, y, BOT_W - 16, 1, COL_LINE);
    y += 6;
    char t[16];
    json_t *sq = jo(l, "squadra");
    ui_text(10, y, 13, COL_TEXT, AL_LEFT, 200, js(sq, "nome"));
    y += 18;
    numero(jd(l, "punti_base"), t, sizeof(t));
    ui_text(14, y, 12, COL_MUTED, AL_LEFT, 0, "Punti base");
    ui_text(BOT_W - 14, y, 12, COL_TEXT, AL_RIGHT, 0, t);
    y += 15;
    size_t i;
    json_t *v;
    json_array_foreach(ja(l, "voci"), i, v) {
        if (y > SCR_H - 52) break;
        double p = jd(v, "punti");
        if (jnull(v, "punti")) continue;
        char pt[16];
        numero(p, pt, sizeof(pt));
        ui_text(14, y, 12, COL_MUTED, AL_LEFT, 0, etichetta_voce(js(v, "tipo")));
        ui_textf(BOT_W - 14, y, 12, p >= 0 ? COL_GREEN : COL_RED, AL_RIGHT, 0, "%s%s", p >= 0 ? "+" : "", pt);
        y += 15;
    }
    numero(jd(l, "totale"), t, sizeof(t));
    ui_text(14, y, 13, COL_GOLD, AL_LEFT, 0, "Totale");
    ui_textf(BOT_W - 14, y, 13, COL_GOLD, AL_RIGHT, 0, "%s  (%lld gol)", t, ji(l, "gol"));
    y += 17;
    char info[96];
    snprintf(info, sizeof(info), "%zu cambi  ·  %zu senza cambio  ·  %lld da giocare", json_array_size(ja(l, "cambi")),
             json_array_size(ja(l, "scoperti")), ji(l, "da_giocare"));
    if (y < SCR_H - 34) ui_text(BOT_W / 2, y, 11, COL_MUTED, AL_CENTER, BOT_W - 20, info);
}

// --- Ciclo -----------------------------------------------------------------

screen_id live_run(void) {
    live_state s = {0};
    ui_list_setup(&s.gare, 8, 6, BOT_W - 10, SCR_H - 30, 52);
    ui_busy("Carico il live...");
    if (!carica_giornata(&s)) return SCR_LOGIN;
    if (!s.giornata) return SCR_HOME;

    screen_id out = SCR_ESCI;
    while (aptMainLoop()) {
        ui_input in;
        ui_read_input(&in);

        bool in_corso = !strcmp(js(s.giornata, "fase"), "Live");
        bool refresh = (in.down & KEY_Y) || (in_corso && osGetTime() - s.caricato > REFRESH_MS);

        if (!s.gara) {
            if (in.down & KEY_B) { out = SCR_HOME; break; }
            ui_list_input(&s.gare, in.down & (KEY_UP | KEY_DOWN));
            int dir = (in.down & KEY_LEFT) ? -1 : (in.down & KEY_RIGHT) ? 1 : 0;
            if (dir && s.numero + dir >= 1) {
                s.numero += dir;
                s.gare.sel = s.gare.scroll = 0;
                ui_busy("Carico la giornata...");
                if (!carica_giornata(&s)) { out = SCR_LOGIN; break; }
                refresh = false;
            }
            int t = in.touch ? ui_list_touch(&s.gare, &in.tp) : -1;
            if (t >= 0) s.gare.sel = t;
            if (((in.down & KEY_A) || t >= 0) && s.gare.count > 0) {
                json_t *g = json_array_get(ja(s.giornata, "gare"), s.gare.sel);
                ui_busy("Carico la gara...");
                if (!carica_gara(&s, ji(g, "id"))) { out = SCR_LOGIN; break; }
                s.lato = (ji(jo(g, "ospite"), "id") == g_app.squadra_id);
                s.riga = 0;
                s.panchina = false;
                refresh = false;
            }
            if (refresh && !carica_giornata(&s)) { out = SCR_LOGIN; break; }
        } else {
            if (in.down & KEY_B) {
                json_decref(s.gara);
                s.gara = NULL;
                continue;
            }
            if (in.down & KEY_X) {
                s.panchina = !s.panchina;
                s.riga = 0;
            }
            if (in.down & KEY_LEFT) s.lato = 0;
            if (in.down & KEY_RIGHT) s.lato = 1;
            int n = (int)json_array_size(giocatori_lato(&s, s.lato));
            if ((in.down & KEY_UP) && n) s.riga = (s.riga + n - 1) % n;
            if ((in.down & KEY_DOWN) && n) s.riga = (s.riga + 1) % n;
            if (in.touch && in.tp.py < 30) s.panchina = !s.panchina;
            clamp_riga(&s);
            if (refresh && !carica_gara(&s, ji(s.gara, "id"))) { out = SCR_LOGIN; break; }
            if (refresh) clamp_riga(&s);
        }

        ui_frame_begin();
        ui_top();
        if (s.gara) draw_gara_top(&s);
        else draw_classifica(&s);
        ui_toast_draw();
        ui_bottom();
        if (s.gara) {
            draw_gara_bottom(&s);
            ui_footer(BOT_W, s.panchina ? G_DPAD " giocatore   " G_X " titolari   " G_Y " aggiorna   " G_B " indietro"
                                        : G_DPAD " giocatore   " G_X " panchina   " G_Y " aggiorna   " G_B " indietro");
        } else {
            draw_gare(&s);
            ui_footer(BOT_W, G_A " gara   " G_DPAD " giornata   " G_Y " aggiorna   " G_B " home");
        }
        ui_frame_end();
    }
    json_decref(s.gara);
    json_decref(s.giornata);
    return out;
}
