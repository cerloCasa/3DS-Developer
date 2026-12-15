// mercato.c - finestre di mercato e operazioni (regolamento 4.4).
//
// Sopra la finestra e la squadra "se chiudesse adesso", sotto i movimenti.
// X svincola un giocatore della rosa (riceve QA-1), Y offre per uno svincolato
// (almeno la QA) o paga la clausola sul giocatore di un altro (almeno 3 x QA).
// A su un'offerta in testa di un'altra squadra rilancia di 1 credito. SELECT aggiorna.
// I vincoli di rosa e crediti li controlla il backend all'invio.

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "ui.h"

#define MOLTIPLICATORE_CLAUSOLA 3

typedef struct {
    json_t *finestre;    // FinestreMercato
    json_t *movimenti;   // MovimentiFinestra della finestra mostrata
    json_t *scheda;      // SchedaSquadra della propria squadra
    int idx;             // finestra mostrata in finestre[]
    ui_list list;
} merc_state;

// --- Utilita' --------------------------------------------------------------

static bool finestra_aperta(json_t *f) { return f && !strcmp(js(f, "stato"), "Aperta"); }

static json_t *finestra(merc_state *s) { return json_array_get(ja(s->finestre, "finestre"), s->idx); }

static json_t *movimenti(merc_state *s) { return ja(s->movimenti, "movimenti"); }

// L'offerta o clausola in testa adesso sul giocatore, se c'e'.
static json_t *in_testa(merc_state *s, long long id_giocatore) {
    size_t i;
    json_t *m;
    json_array_foreach(movimenti(s), i, m) {
        if (ji(jo(m, "giocatore"), "id") == id_giocatore && jb(m, "vincente")) return m;
    }
    return NULL;
}

// Rilanciabile: in testa, di un'altra squadra, non uno svincolo, finestra aperta o rilancio ancora possibile.
static bool rilanciabile(merc_state *s, json_t *m) {
    if (!jb(m, "vincente") || !strcmp(js(m, "tipo"), "Svincolo")) return false;
    if (ji(jo(m, "autore"), "id") == g_app.squadra_id) return false;
    if (finestra_aperta(finestra(s))) return true;
    time_t fino = ui_parse_iso(js(m, "rilancio_fino"));
    return fino && fino > ui_now();
}

// --- Caricamento ------------------------------------------------------------

static int carica_movimenti(merc_state *s) {
    json_t *f = finestra(s);
    json_decref(s->movimenti);
    s->movimenti = NULL;
    if (!f) {
        ui_list_set_count(&s->list, 0);
        return 1;
    }
    char path[64];
    snprintf(path, sizeof(path), "/mercato/finestre/%lld/movimenti", ji(f, "id"));
    api_esito e = api_get(path, &s->movimenti);
    if (!e.ok) return mostra_errore("Movimenti non disponibili", &e) ? -1 : 0;
    ui_list_set_count(&s->list, (int)json_array_size(movimenti(s)));
    return 1;
}

// 1 ok, 0 errore mostrato, -1 da rifare l'accesso.
static int carica(merc_state *s, bool scegli_finestra) {
    json_t *fin = NULL, *sch = NULL;
    api_esito e = api_get("/mercato/finestre", &fin);
    if (e.ok && g_app.squadra_id) {
        char path[48];
        snprintf(path, sizeof(path), "/squadre/%lld", g_app.squadra_id);
        e = api_get(path, &sch);
    }
    if (!e.ok) {
        json_decref(fin);
        return mostra_errore("Mercato non disponibile", &e) ? -1 : 0;
    }
    json_decref(s->finestre);
    json_decref(s->scheda);
    s->finestre = fin;
    s->scheda = sch;

    int n = (int)json_array_size(ja(fin, "finestre"));
    if (scegli_finestra || s->idx >= n) {
        // L'aperta, altrimenti l'ultima gia' iniziata, altrimenti la prima.
        long long id_aperta = ji(jo(fin, "aperta"), "id");
        time_t adesso = ui_now(), migliore = 0;
        s->idx = 0;
        for (int i = 0; i < n; i++) {
            json_t *f = json_array_get(ja(fin, "finestre"), i);
            time_t ap = ui_parse_iso(js(f, "apertura"));
            if (id_aperta && ji(f, "id") == id_aperta) {
                s->idx = i;
                break;
            }
            if (ap <= adesso && ap > migliore) migliore = ap, s->idx = i;
        }
    }
    return carica_movimenti(s);
}

// --- Invio -----------------------------------------------------------------

// 1 inviato, 0 no, -1 da rifare l'accesso.
static int invia(const char *tipo, long long id, int crediti, const char *nome) {
    json_t *body = json_object();
    json_object_set_new(body, "tipo", json_string(tipo));
    json_object_set_new(body, "id_giocatore", json_integer(id));
    json_object_set_new(body, "crediti", json_integer(crediti));
    ui_busy("Invio l'operazione...");
    json_t *r = NULL;
    api_esito e = api_send("POST", "/mercato/movimenti", body, &r);
    json_decref(body);
    if (!e.ok) return mostra_errore("Operazione non riuscita", &e) ? -1 : 0;
    json_t *m = jo(r, "movimento");
    char msg[128];
    if (!strcmp(js(m, "tipo"), "Svincolo"))
        snprintf(msg, sizeof(msg), "Hai svincolato %s: +%lld crediti", nome, ji(m, "crediti"));
    else
        snprintf(msg, sizeof(msg), "%s di %lld crediti su %s registrata", js(m, "tipo"), ji(m, "crediti"), nome);
    ui_toast(msg, COL_GREEN);
    json_decref(r);
    return 1;
}

// --- Scelta del giocatore ---------------------------------------------------

typedef struct {
    long long id;
    char nome[40], ruoli[24], club[8];
    int min_ruolo, quot;
    bool u21, in_a;
    long long prop_id;
    char prop[40];
} cand;

static int cmp_svincolo(const void *a, const void *b) {
    const cand *x = a, *y = b;
    if (x->min_ruolo != y->min_ruolo) return x->min_ruolo - y->min_ruolo;
    return strcmp(x->nome, y->nome);
}

static bool difendibile(merc_state *s, const cand *c) {
    if (c->prop_id != g_app.squadra_id) return false;
    json_t *t = in_testa(s, c->id);
    return t && !strcmp(js(t, "tipo"), "Clausola") && ji(jo(t, "autore"), "id") != g_app.squadra_id;
}

static int minimo(merc_state *s, const cand *c) {
    int m = c->prop_id ? MOLTIPLICATORE_CLAUSOLA * c->quot : c->quot;
    json_t *t = in_testa(s, c->id);
    if (t && ji(t, "crediti") + 1 > m) m = (int)ji(t, "crediti") + 1;
    return m;
}

// Perche' non si puo' offrire per il giocatore (NULL se si puo').
static const char *bloccato(merc_state *s, const cand *c, bool svincola) {
    if (svincola) return NULL;
    if (difendibile(s, c)) return NULL;
    if (c->prop_id == g_app.squadra_id) return "tuo";
    if (!c->in_a) return "non in A";
    if (c->prop_id && c->u21) return "U21";
    return NULL;
}

// Conferma e invio per il giocatore scelto. 1 inviato, 0 annullato, -1 accesso.
static int opera(merc_state *s, const cand *c, bool svincola) {
    char msg[256];
    bool difesa = difendibile(s, c);
    if (svincola && !difesa) {
        snprintf(msg, sizeof(msg), "Svincoli %s e ricevi %d crediti (quotazione %d meno 1). Lo svincolo e' definitivo.",
                 c->nome, c->quot > 0 ? c->quot - 1 : 0, c->quot);
        if (!ui_confirm("Svincolo", msg)) return 0;
        return invia("Svincolo", c->id, 0, c->nome);
    }
    const char *tipo = c->prop_id ? "Clausola" : "Offerta";
    int min = minimo(s, c), crediti;
    char hint[64];
    snprintf(hint, sizeof(hint), "Crediti (almeno %d)", min);
    if (!ui_kb_number(hint, min, &crediti)) return 0;
    if (crediti < min) {
        snprintf(msg, sizeof(msg), "Per %s servono almeno %d crediti.", c->nome, min);
        ui_message("Offerta troppo bassa", msg);
        return 0;
    }
    if (difesa)
        snprintf(msg, sizeof(msg), "Difendi %s con %d crediti? Devi superare la clausola in testa.", c->nome, crediti);
    else if (c->prop_id)
        snprintf(msg, sizeof(msg), "Clausola di %d crediti su %s di %s? Il proprietario puo' difenderlo offrendo di piu'.",
                 crediti, c->nome, c->prop);
    else
        snprintf(msg, sizeof(msg), "Offerta di %d crediti per %s? A fine finestra vince chi offre di piu'.", crediti, c->nome);
    if (!ui_confirm(difesa ? "Difesa" : tipo, msg)) return 0;
    return invia(tipo, c->id, crediti, c->nome);
}

static cand *leggi_candidati(json_t *giocatori, int *n) {
    size_t tot = json_array_size(giocatori), i;
    cand *v = calloc(tot ? tot : 1, sizeof(cand));
    if (!v) return NULL;
    json_t *g;
    json_array_foreach(giocatori, i, g) {
        cand *c = &v[i];
        c->id = ji(g, "id");
        snprintf(c->nome, sizeof(c->nome), "%s", js(g, "nome"));
        ruoli_testo(ja(g, "ruoli"), c->ruoli, sizeof(c->ruoli));
        snprintf(c->club, sizeof(c->club), "%s", js(jo(g, "club"), "codice"));
        c->min_ruolo = ruoli_min(ja(g, "ruoli"));
        c->quot = (int)ji(g, "quotazione");
        c->u21 = jb(g, "under_21");
        c->in_a = jb(g, "in_serie_a");
        json_t *p = jo(g, "proprietario");
        c->prop_id = p ? ji(p, "id") : 0;
        snprintf(c->prop, sizeof(c->prop), "%s", p ? js(p, "nome") : "");
    }
    *n = (int)tot;
    return v;
}

// Svincola (rosa propria) o Offri (ricerca nel listone). 1 se ha inviato qualcosa, -1 accesso.
static int scegli_giocatore(merc_state *s, bool svincola) {
    char path[160], cerca[48] = "";
    if (svincola) {
        snprintf(path, sizeof(path), "/giocatori?squadra=%lld", g_app.squadra_id);
    } else {
        if (!ui_kb_text("Nome, club o squadra (vuoto = tutti)", "", cerca, sizeof(cerca), false)) return 0;
        char enc[160];
        url_encode(cerca, enc, sizeof(enc));
        snprintf(path, sizeof(path), cerca[0] ? "/giocatori?cerca=%s" : "/giocatori", enc);
    }
    ui_busy(svincola ? "Carico la tua rosa..." : "Cerco nel listone...");
    json_t *r = NULL;
    api_esito e = api_get(path, &r);
    if (!e.ok) return mostra_errore("Listone non disponibile", &e) ? -1 : 0;
    int n = 0;
    cand *tutti = leggi_candidati(ja(r, "giocatori"), &n);
    json_decref(r);
    if (!tutti) return 0;
    if (svincola) qsort(tutti, n, sizeof(cand), cmp_svincolo);
    // Prima i propri da difendere (sotto clausola di un altro), poi l'ordine del server (dal piu' quotato).
    int *vis = calloc(n ? n : 1, sizeof(int));
    int ruolo = -1; // filtro: -1 tutti, altrimenti indice del ruolo
    static const char *RUOLI[] = {"Por", "Dc", "B", "Dd", "Ds", "E", "M", "C", "W", "T", "A", "Pc"};

    ui_list l = {0};
    ui_list_setup(&l, 6, 46, BOT_W - 8, SCR_H - 68, 22);
    int esito = 0;
    bool rifiltra = true;

    while (aptMainLoop()) {
        if (rifiltra) {
            int nv = 0;
            for (int pass = 0; pass < 2; pass++)
                for (int i = 0; i < n; i++) {
                    cand *c = &tutti[i];
                    bool dif = difendibile(s, c);
                    if (!svincola && c->prop_id == g_app.squadra_id && !dif) continue;
                    if ((pass == 0) != dif) continue;
                    if (ruolo >= 0) { // "C" non deve trovare "Pc": controllo sul ruolo intero
                        char tmp[28], *tok, *sv = NULL;
                        bool ok = false;
                        snprintf(tmp, sizeof(tmp), "%s", c->ruoli);
                        for (tok = strtok_r(tmp, "/", &sv); tok; tok = strtok_r(NULL, "/", &sv))
                            if (!strcmp(tok, RUOLI[ruolo])) ok = true;
                        if (!ok) continue;
                    }
                    vis[nv++] = i;
                }
            l.sel = l.scroll = 0;
            ui_list_set_count(&l, nv);
            rifiltra = false;
        }

        ui_input in;
        ui_read_input(&in);
        if (in.down & KEY_B) break;
        ui_list_input(&l, in.down & (KEY_UP | KEY_DOWN | KEY_L | KEY_R));
        if (in.down & (KEY_LEFT | KEY_RIGHT)) {
            ruolo += (in.down & KEY_LEFT) ? -1 : 1;
            if (ruolo < -1) ruolo = 11;
            if (ruolo > 11) ruolo = -1;
            rifiltra = true;
        }
        int t = in.touch ? ui_list_touch(&l, &in.tp) : -1;
        if (t >= 0) l.sel = t;
        if (((in.down & KEY_A) || t >= 0) && l.count) {
            cand *c = &tutti[vis[l.sel]];
            const char *b = bloccato(s, c, svincola);
            if (b) {
                ui_toast(!strcmp(b, "U21") ? "Gli Under-21 di un'altra squadra non si comprano con la clausola"
                         : !strcmp(b, "non in A") ? "Il giocatore non e' piu' in Serie A"
                                                  : "E' gia' tuo",
                         COL_RED);
            } else {
                esito = opera(s, c, svincola);
                if (esito != 0) break;
            }
        }

        ui_frame_begin();
        ui_top();
        ui_header(TOP_W, svincola ? "MERCATO  ·  Svincola" : "MERCATO  ·  Offri", NULL);
        json_t *ff = NULL;
        size_t i;
        json_t *q;
        json_array_foreach(ja(s->movimenti, "squadre"), i, q) {
            if (ji(jo(q, "squadra"), "id") == g_app.squadra_id) ff = jo(q, "fine_finestra");
        }
        if (l.count) {
            cand *c = &tutti[vis[l.sel]];
            ui_text(16, 40, 20, COL_GOLD, AL_LEFT, TOP_W - 32, c->nome);
            ui_textf(16, 68, 14, COL_TEXT, AL_LEFT, TOP_W - 32, "%s  ·  %s  ·  quotazione %d%s", c->ruoli, c->club, c->quot,
                     c->u21 ? "  ·  Under-21" : "");
            ui_textf(16, 88, 13, COL_MUTED, AL_LEFT, TOP_W - 32, "%s%s", c->prop_id ? "Di " : "Svincolato",
                     c->prop_id ? c->prop : "");
            json_t *tt = in_testa(s, c->id);
            if (tt)
                ui_textf(16, 108, 13, COL_ORANGE, AL_LEFT, TOP_W - 32, "In testa: %s di %s con %lld", js(tt, "tipo"),
                         js(jo(tt, "autore"), "nome"), ji(tt, "crediti"));
            const char *b = bloccato(s, c, svincola);
            if (svincola && !difendibile(s, c))
                ui_textf(16, 134, 15, COL_GREEN, AL_LEFT, 0, "Svincolandolo ricevi %d crediti", c->quot > 0 ? c->quot - 1 : 0);
            else if (b)
                ui_text(16, 134, 15, COL_RED, AL_LEFT, 0, "Non acquistabile");
            else
                ui_textf(16, 134, 15, COL_GOLD, AL_LEFT, 0, "%s: almeno %d crediti",
                         difendibile(s, c) ? "Difesa" : c->prop_id ? "Clausola" : "Offerta", minimo(s, c));
        }
        if (ff)
            ui_textf(TOP_W / 2, 186, 13, COL_MUTED, AL_CENTER, TOP_W - 20,
                     "Se la finestra chiudesse adesso: %lld crediti  ·  %lld Por  ·  %lld mov.  ·  %lld U21",
                     ji(ff, "crediti"), ji(ff, "portieri"), ji(ff, "movimento"), ji(ff, "under_21"));
        ui_toast_draw();

        ui_bottom();
        ui_textf(BOT_W / 2, 6, 13, COL_TEXT, AL_CENTER, BOT_W - 16, G_DPAD " ruolo: %s", ruolo < 0 ? "tutti" : RUOLI[ruolo]);
        if (cerca[0]) ui_textf(BOT_W / 2, 24, 11, COL_MUTED, AL_CENTER, BOT_W - 16, "Ricerca: \"%s\"  ·  %d giocatori", cerca, l.count);
        else ui_textf(BOT_W / 2, 24, 11, COL_MUTED, AL_CENTER, BOT_W - 16, "%d giocatori", l.count);
        int nvis = ui_list_visible(&l);
        for (int k = 0; k < nvis && l.scroll + k < l.count; k++) {
            int idx = l.scroll + k;
            cand *c = &tutti[vis[idx]];
            float y = l.y + k * l.row_h;
            bool sel = idx == l.sel;
            const char *b = bloccato(s, c, svincola);
            if (sel) ui_rrect(l.x, y, l.w - 4, l.row_h, 3, COL_SEL);
            u32 cn = b ? COL_MUTED : sel ? COL_GOLD : COL_TEXT;
            ui_text(l.x + 4, y + 3, 13, cn, AL_LEFT, 116, c->nome);
            ui_text(l.x + 124, y + 5, 10, COL_MUTED, AL_LEFT, 50, c->ruoli);
            ui_text(l.x + 178, y + 5, 10, COL_MUTED, AL_LEFT, 30, c->club);
            char dx[32];
            if (difendibile(s, c)) snprintf(dx, sizeof(dx), "difendi %d", minimo(s, c));
            else if (svincola) snprintf(dx, sizeof(dx), "+%d cr", c->quot > 0 ? c->quot - 1 : 0);
            else if (b) snprintf(dx, sizeof(dx), "%s", b);
            else snprintf(dx, sizeof(dx), "%s%d", c->prop_id ? "cl. " : "QA ", c->prop_id ? minimo(s, c) : c->quot);
            ui_text(l.x + l.w - 8, y + 4, 11, difendibile(s, c) ? COL_ORANGE : b ? COL_MUTED : COL_GOLD, AL_RIGHT, 0, dx);
        }
        if (!l.count) ui_text(BOT_W / 2, 110, 13, COL_MUTED, AL_CENTER, 0, "Nessun giocatore");
        ui_list_scrollbar(&l);
        ui_footer(BOT_W, G_A " scegli   " G_DPAD " ruolo   " G_L G_R " pagina   " G_B " indietro");
        ui_frame_end();
    }
    free(vis);
    free(tutti);
    return esito;
}

// --- Disegno ---------------------------------------------------------------

static void draw_top(merc_state *s) {
    json_t *f = finestra(s);
    char a[40], c[40], dur[32];
    int n = (int)json_array_size(ja(s->finestre, "finestre"));
    char dx[32] = "";
    if (n > 1) snprintf(dx, sizeof(dx), G_L " %d/%d " G_R, s->idx + 1, n);
    ui_header(TOP_W, "MERCATO", dx);

    float y = 34;
    ui_panel(10, y, TOP_W - 20, 62, 8, COL_PANEL, COL_LINE);
    if (f) {
        const char *st = js(f, "stato");
        ui_fmt_data(ui_parse_iso(js(f, "apertura")), a, sizeof(a));
        ui_fmt_data(ui_parse_iso(js(f, "chiusura")), c, sizeof(c));
        ui_text(20, y + 6, 15, COL_TEXT, AL_LEFT, 280, "Finestra di mercato");
        u32 col = !strcmp(st, "Aperta") ? COL_GREEN : !strcmp(st, "Futura") ? COL_GOLD : COL_MUTED;
        ui_chip(TOP_W - 28 - ui_text_w(12, st), y + 8, 12, COL_PANEL2, col, st);
        ui_textf(20, y + 26, 12, COL_MUTED, AL_LEFT, TOP_W - 40, "Dal %s al %s", a, c);
        if (!strcmp(st, "Aperta")) {
            ui_fmt_durata((long)(ui_parse_iso(js(f, "chiusura")) - ui_now()), dur, sizeof(dur));
            ui_textf(20, y + 42, 13, COL_GREEN, AL_LEFT, 0, "Chiude fra %s", dur);
        } else if (!strcmp(st, "Futura")) {
            ui_fmt_durata((long)(ui_parse_iso(js(f, "apertura")) - ui_now()), dur, sizeof(dur));
            ui_textf(20, y + 42, 13, COL_GOLD, AL_LEFT, 0, "Apre fra %s", dur);
        } else {
            ui_text(20, y + 42, 13, COL_MUTED, AL_LEFT, 0,
                    jnull(f, "aggiudicata") ? "Chiusa, non ancora aggiudicata: rilanci aperti" : "Chiusa e aggiudicata");
        }
    } else {
        ui_text(20, y + 22, 14, COL_MUTED, AL_LEFT, 0, "Nessuna finestra di mercato");
    }

    y += 70;
    ui_panel(10, y, TOP_W - 20, 72, 8, COL_PANEL, COL_LINE);
    json_t *sq = jo(s->scheda, "squadra");
    ui_text(20, y + 6, 15, COL_TEXT, AL_LEFT, 250, g_app.squadra[0] ? g_app.squadra : "Senza squadra");
    if (sq) ui_textf(TOP_W - 20, y + 7, 14, COL_GOLD, AL_RIGHT, 0, "%lld crediti", ji(sq, "crediti"));
    json_t *ff = NULL;
    size_t i;
    json_t *q;
    json_array_foreach(ja(s->movimenti, "squadre"), i, q) {
        if (ji(jo(q, "squadra"), "id") == g_app.squadra_id) ff = jo(q, "fine_finestra");
    }
    if (ff) {
        ui_text(20, y + 28, 11, COL_MUTED, AL_LEFT, 0, "Se la finestra chiudesse adesso:");
        long long cr = ji(ff, "crediti"), por = ji(ff, "portieri"), mov = ji(ff, "movimento"), u21 = ji(ff, "under_21");
        float x = 20;
        char t[32];
        snprintf(t, sizeof(t), "%lld crediti", cr);
        x += ui_chip(x, y + 46, 12, COL_PANEL2, cr >= 0 ? COL_GREEN : COL_RED, t) + 6;
        snprintf(t, sizeof(t), "%lld Por", por);
        x += ui_chip(x, y + 46, 12, COL_PANEL2, por == 3 ? COL_GREEN : COL_RED, t) + 6;
        snprintf(t, sizeof(t), "%lld movimento", mov);
        x += ui_chip(x, y + 46, 12, COL_PANEL2, mov >= 22 && mov <= 28 ? COL_GREEN : COL_RED, t) + 6;
        snprintf(t, sizeof(t), "%lld U21", u21);
        ui_chip(x, y + 46, 12, COL_PANEL2, u21 >= 2 ? COL_GREEN : COL_RED, t);
    } else {
        ui_text(20, y + 36, 12, COL_MUTED, AL_LEFT, TOP_W - 40, "Regole: 3 Por, da 22 a 28 di movimento, almeno 2 Under-21.");
    }

    // Il movimento selezionato
    json_t *m = json_array_get(movimenti(s), s->list.sel);
    if (m && rilanciabile(s, m))
        ui_textf(TOP_W / 2, 186, 13, COL_ORANGE, AL_CENTER, TOP_W - 20, G_A " rilancia a %lld su %s",
                 ji(m, "crediti") + 1, js(jo(m, "giocatore"), "nome"));
    ui_toast_draw();
}

static void draw_movimenti(merc_state *s) {
    ui_list *l = &s->list;
    json_t *mv = movimenti(s);
    int vis = ui_list_visible(l);
    for (int k = 0; k < vis && l->scroll + k < l->count; k++) {
        int i = l->scroll + k;
        json_t *m = json_array_get(mv, i);
        float y = l->y + k * l->row_h;
        bool sel = i == l->sel;
        bool mio = ji(jo(m, "autore"), "id") == g_app.squadra_id;
        ui_panel(l->x, y + 1, l->w - 6, l->row_h - 2, 5, sel ? COL_SEL : COL_PANEL, sel ? COL_GOLD : mio ? COL_ORANGE : COL_LINE);
        const char *tipo = js(m, "tipo");
        u32 tc = !strcmp(tipo, "Svincolo") ? COL_MUTED : !strcmp(tipo, "Clausola") ? COL_ORANGE : COL_BLUE;
        float w = ui_chip(l->x + 6, y + 5, 10, COL_PANEL2, tc, tipo);
        json_t *g = jo(m, "giocatore");
        ui_text(l->x + 12 + w, y + 3, 13, COL_TEXT, AL_LEFT, 150 - w, js(g, "nome"));
        ui_textf(l->x + l->w - 14, y + 3, 13, COL_GOLD, AL_RIGHT, 0, "%lld", ji(m, "crediti"));
        char orario[8] = "";
        ui_fmt_ora(ui_parse_iso(js(m, "orario")), orario, sizeof(orario));
        ui_textf(l->x + 8, y + 19, 10, COL_MUTED, AL_LEFT, 200, "%s  ·  %s  ·  %s", js(jo(m, "autore"), "nome"), js(g, "club"), orario);
        if (!jnull(m, "vincente"))
            ui_text(l->x + l->w - 14, y + 19, 10, jb(m, "vincente") ? COL_GREEN : COL_RED, AL_RIGHT, 0,
                    jb(m, "vincente") ? "in testa" : "superata");
    }
    if (!l->count) ui_text(BOT_W / 2, 100, 13, COL_MUTED, AL_CENTER, 0, "Nessun movimento in questa finestra");
    ui_list_scrollbar(l);
}

// --- Ciclo -----------------------------------------------------------------

screen_id mercato_run(void) {
    if (!g_app.squadra_id) {
        ui_message("Mercato", "Non hai una squadra in questa stagione.");
        return SCR_HOME;
    }
    merc_state s = {0};
    ui_list_setup(&s.list, 6, 4, BOT_W - 8, SCR_H - 26, 36);
    ui_busy("Carico il mercato...");
    int r = carica(&s, true);
    screen_id out = SCR_ESCI;
    if (r <= 0) {
        out = r < 0 ? SCR_LOGIN : SCR_HOME;
        goto fine;
    }

    while (aptMainLoop()) {
        ui_input in;
        ui_read_input(&in);
        if (in.down & KEY_B) {
            out = SCR_HOME;
            break;
        }
        ui_list_input(&s.list, in.down & (KEY_UP | KEY_DOWN));
        int n = (int)json_array_size(ja(s.finestre, "finestre"));
        int dir = (in.down & KEY_L) ? -1 : (in.down & KEY_R) ? 1 : 0;
        if (dir && s.idx + dir >= 0 && s.idx + dir < n) {
            s.idx += dir;
            s.list.sel = s.list.scroll = 0;
            ui_busy("Carico i movimenti...");
            if (carica_movimenti(&s) < 0) {
                out = SCR_LOGIN;
                break;
            }
        }
        if (in.down & KEY_SELECT) {
            ui_busy("Aggiorno il mercato...");
            if (carica(&s, false) < 0) {
                out = SCR_LOGIN;
                break;
            }
        }

        int t = in.touch ? ui_list_touch(&s.list, &in.tp) : -1;
        bool tocco_sel = t >= 0 && t == s.list.sel;
        if (t >= 0) s.list.sel = t;
        json_t *m = json_array_get(movimenti(&s), s.list.sel);
        int esito = 0;
        if (((in.down & KEY_A) || tocco_sel) && m) {
            if (rilanciabile(&s, m)) {
                char msg[200];
                long long cr = ji(m, "crediti") + 1;
                snprintf(msg, sizeof(msg), "Offri %lld crediti per %s? Ora e' in testa %s con %lld. Paghi solo se resti in testa.",
                         cr, js(jo(m, "giocatore"), "nome"), js(jo(m, "autore"), "nome"), ji(m, "crediti"));
                if (ui_confirm("Rilancio +1", msg))
                    esito = invia(js(m, "tipo"), ji(jo(m, "giocatore"), "id"), (int)cr, js(jo(m, "giocatore"), "nome"));
            }
        }
        bool aperta = finestra_aperta(json_object_get(s.finestre, "aperta"));
        if (in.down & KEY_X) {
            if (aperta) esito = scegli_giocatore(&s, true);
            else ui_toast("Il mercato e' chiuso: si apre il mercoledi', ogni 2 settimane", COL_RED);
        }
        if (in.down & KEY_Y) {
            if (aperta) esito = scegli_giocatore(&s, false);
            else ui_toast("Il mercato e' chiuso: si apre il mercoledi', ogni 2 settimane", COL_RED);
        }
        if (esito < 0) {
            out = SCR_LOGIN;
            break;
        }
        if (esito > 0) {
            ui_busy("Aggiorno il mercato...");
            if (carica(&s, false) < 0) {
                out = SCR_LOGIN;
                break;
            }
        }

        ui_frame_begin();
        ui_top();
        draw_top(&s);
        ui_bottom();
        draw_movimenti(&s);
        ui_footer(BOT_W, G_X " svincola  " G_Y " offri  " G_A " rilancia  SELECT aggiorna  " G_B " home");
        ui_frame_end();
    }
fine:
    json_decref(s.finestre);
    json_decref(s.movimenti);
    json_decref(s.scheda);
    return out;
}
