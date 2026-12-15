// formazione.c - inserimento della formazione (GET e PUT /api/formazione).
//
// Sopra il campo col modulo, sotto il modulo, il giocatore selezionato e la
// panchina. Le regole sono quelle del backend (FormazioneService.valida):
// 11 titolari con un ruolo ammesso dallo slot (naturale, o adattato con -1),
// al massimo 12 in panchina con almeno un portiere, capitano e vice titolari
// e diversi. Gli slot e i ruoli adattabili arrivano da GET /api/moduli.

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "ui.h"

#define MAX_ROSA     48
#define MAX_MODULI   16
#define TITOLARI     11
#define MAX_PANCHINA 12
#define MAX_RUOLI    12

typedef struct {
    long long id;
    char nome[40];
    char club[8];
    char partita[16];       // "ATA-NAP"
    char ruoli_txt[24];
    int ruoli[4], nruoli;
    int min_ruolo;
    // Probabili formazioni di fantacalcio.it
    char prob[16];          // "Titolare", "Panchina", "Infortunato", ...
    int perc;               // -1 se manca
    char nota[64];
} giocatore;

typedef struct {
    char codice[8];
    char etichetta[12];
    unsigned slot[TITOLARI];       // bitmask dei ruoli naturali
    unsigned adatt[TITOLARI];      // bitmask dei ruoli adattabili (-1)
    char slot_txt[TITOLARI][16];
    int linee[6], nlinee;          // giocatori per linea dopo il portiere
} modulo;

typedef struct {
    int modulo;
    long long tit[TITOLARI];       // 0 = slot vuoto
    long long pan[MAX_PANCHINA];
    int npan;
    long long cap, vice;
} bozza;

// Cosa si sta scegliendo nel selettore.
typedef enum { T_NESSUNO, T_SLOT, T_PANCHINA, T_AGGIUNGI } tipo_bersaglio;

typedef struct {
    giocatore rosa[MAX_ROSA];
    int nrosa;
    modulo moduli[MAX_MODULI];
    int nmoduli;
    bozza b, salvata;
    bool modificabile;
    int giornata, giornata_a;
    time_t scadenza;

    int cur;                       // 0 modulo, 1..11 slot, poi panchina, poi "aggiungi"
    ui_list pan_list;

    tipo_bersaglio scelta;         // selettore aperto se != T_NESSUNO
    int scelta_i;                  // slot o posizione in panchina
    int cand[MAX_ROSA + 1];        // indici nella rosa; -1 = "lascia vuoto"
    int ncand;
    ui_list cand_list;
} form_state;

static form_state *S;

// --- Dati ------------------------------------------------------------------

static unsigned maschera_ruoli(json_t *arr, char *txt, size_t n) {
    unsigned m = 0;
    size_t i;
    json_t *r;
    if (txt) txt[0] = 0;
    json_array_foreach(arr, i, r) {
        int k = ruolo_ordine(json_string_value(r));
        if (k < MAX_RUOLI) m |= 1u << k;
        if (txt) {
            size_t l = strlen(txt);
            snprintf(txt + l, n - l, "%s%s", i ? "/" : "", json_string_value(r));
        }
    }
    return m;
}

static giocatore *trova(long long id) {
    for (int i = 0; i < S->nrosa; i++)
        if (S->rosa[i].id == id) return &S->rosa[i];
    return NULL;
}

static unsigned maschera_giocatore(const giocatore *g) {
    unsigned m = 0;
    for (int i = 0; i < g->nruoli; i++) m |= 1u << g->ruoli[i];
    return m;
}

// 0 nel suo ruolo, 1 da adattato, -1 se nello slot non puo' stare.
static int malus(const giocatore *g, int slot) {
    const modulo *m = &S->moduli[S->b.modulo];
    unsigned gm = maschera_giocatore(g);
    if (gm & m->slot[slot]) return 0;
    if (gm & m->adatt[slot]) return 1;
    return -1;
}

static bool portiere(const giocatore *g) { return g && (maschera_giocatore(g) & 1u); }

// 1 caricata, 0 errore mostrato, -1 credenziali non piu' valide.
static int carica(void) {
    json_t *jm = NULL, *jf = NULL, *jp = NULL;
    api_esito e = api_get("/moduli", &jm);
    if (e.ok) e = api_get("/formazione", &jf);
    if (!e.ok) {
        json_decref(jm);
        return mostra_errore("Formazione non disponibile", &e) ? -1 : 0;
    }
    // Le probabilita' sono un aiuto: se mancano si va avanti lo stesso.
    api_get("/formazione/probabilita", &jp);

    size_t i;
    json_t *m;
    S->nmoduli = 0;
    json_array_foreach(ja(jm, "moduli"), i, m) {
        if (S->nmoduli >= MAX_MODULI) break;
        modulo *d = &S->moduli[S->nmoduli++];
        memset(d, 0, sizeof(*d));
        snprintf(d->codice, sizeof(d->codice), "%s", js(m, "codice"));
        snprintf(d->etichetta, sizeof(d->etichetta), "%s", js(m, "etichetta"));
        json_t *sl = ja(m, "slot"), *ad = ja(m, "adattabili");
        for (int k = 0; k < TITOLARI; k++) {
            d->slot[k] = maschera_ruoli(json_array_get(sl, k), d->slot_txt[k], sizeof(d->slot_txt[k]));
            d->adatt[k] = maschera_ruoli(json_array_get(ad, k), NULL, 0);
        }
        // Linee dal codice: "M3412" -> 3, 4, 1, 2
        for (const char *p = d->codice + 1; *p && d->nlinee < 6; p++) d->linee[d->nlinee++] = *p - '0';
    }

    json_t *gio = jo(jf, "giornata");
    S->giornata = (int)ji(gio, "numero");
    S->giornata_a = (int)ji(gio, "numero_serie_a");
    S->scadenza = ui_parse_iso(js(gio, "scadenza"));
    S->modificabile = jb(jf, "modificabile");

    json_t *g;
    S->nrosa = 0;
    json_array_foreach(ja(jf, "rosa"), i, g) {
        if (S->nrosa >= MAX_ROSA) break;
        giocatore *d = &S->rosa[S->nrosa++];
        memset(d, 0, sizeof(*d));
        d->id = ji(g, "id");
        d->perc = -1;
        snprintf(d->nome, sizeof(d->nome), "%s", js(g, "nome"));
        snprintf(d->club, sizeof(d->club), "%s", js(g, "club"));
        json_t *p = jo(g, "partita");
        if (p) snprintf(d->partita, sizeof(d->partita), "%s-%s", js(p, "casa"), js(p, "ospite"));
        ruoli_testo(ja(g, "ruoli"), d->ruoli_txt, sizeof(d->ruoli_txt));
        size_t k;
        json_t *r;
        json_array_foreach(ja(g, "ruoli"), k, r) {
            if (d->nruoli >= 4) break;
            int o = ruolo_ordine(json_string_value(r));
            if (o < MAX_RUOLI) d->ruoli[d->nruoli++] = o;
        }
        d->min_ruolo = ruoli_min(ja(g, "ruoli"));
    }
    json_array_foreach(ja(jp, "giocatori"), i, g) {
        giocatore *d = trova(ji(g, "id"));
        if (!d) continue;
        snprintf(d->prob, sizeof(d->prob), "%s", js(g, "stato"));
        d->perc = jnull(g, "percentuale") ? -1 : (int)ji(g, "percentuale");
        snprintf(d->nota, sizeof(d->nota), "%s", js(g, "nota"));
    }

    // La formazione salvata, o una vuota col primo modulo.
    bozza *b = &S->b;
    memset(b, 0, sizeof(*b));
    json_t *f = jo(jf, "formazione");
    if (f) {
        for (int k = 0; k < S->nmoduli; k++)
            if (!strcmp(S->moduli[k].codice, js(f, "modulo"))) b->modulo = k;
        for (int k = 0; k < TITOLARI; k++) b->tit[k] = json_integer_value(json_array_get(ja(f, "titolari"), k));
        json_t *id;
        json_array_foreach(ja(f, "panchina"), i, id) {
            if (b->npan < MAX_PANCHINA) b->pan[b->npan++] = json_integer_value(id);
        }
        b->cap = ji(f, "capitano");
        b->vice = ji(f, "vice_capitano");
    }
    S->salvata = *b;

    json_decref(jm);
    json_decref(jf);
    json_decref(jp);
    return 1;
}

// --- Regole della bozza (come il sito) -------------------------------------

static void fasce_valide(bozza *b) {
    bool c = false, v = false;
    for (int i = 0; i < TITOLARI; i++) {
        if (b->tit[i] && b->tit[i] == b->cap) c = true;
        if (b->tit[i] && b->tit[i] == b->vice) v = true;
    }
    if (!c) b->cap = 0;
    if (!v) b->vice = 0;
}

static void togli(bozza *b, long long id) {
    for (int i = 0; i < TITOLARI; i++)
        if (b->tit[i] == id) b->tit[i] = 0;
    for (int i = 0; i < b->npan; i++)
        if (b->pan[i] == id) {
            memmove(&b->pan[i], &b->pan[i + 1], (b->npan - i - 1) * sizeof(long long));
            b->npan--;
            i--;
        }
    fasce_valide(b);
}

// Cambio modulo: ogni titolare prova a restare in uno slot naturale del nuovo modulo.
static void cambia_modulo(bozza *b, int nuovo) {
    long long prima[TITOLARI];
    memcpy(prima, b->tit, sizeof(prima));
    memset(b->tit, 0, sizeof(b->tit));
    b->modulo = nuovo;
    const modulo *m = &S->moduli[nuovo];
    for (int i = 0; i < TITOLARI; i++) {
        giocatore *g = prima[i] ? trova(prima[i]) : NULL;
        if (!g) continue;
        for (int k = 0; k < TITOLARI; k++)
            if (!b->tit[k] && (maschera_giocatore(g) & m->slot[k])) {
                b->tit[k] = g->id;
                break;
            }
    }
    fasce_valide(b);
}

// Mette `id` nello slot i: chi c'era prende il posto lasciato libero, se puo'.
static void metti_slot(bozza *b, int i, long long id) {
    int j = -1, k = -1;
    for (int t = 0; t < TITOLARI; t++)
        if (b->tit[t] == id) j = t;
    for (int t = 0; t < b->npan; t++)
        if (b->pan[t] == id) k = t;
    long long uscente = b->tit[i];
    b->tit[i] = id;
    if (j >= 0 && j != i) {
        giocatore *u = uscente ? trova(uscente) : NULL;
        b->tit[j] = (u && (maschera_giocatore(u) & S->moduli[b->modulo].slot[j])) ? uscente : 0;
    }
    if (k >= 0) {
        if (uscente) b->pan[k] = uscente;
        else {
            memmove(&b->pan[k], &b->pan[k + 1], (b->npan - k - 1) * sizeof(long long));
            b->npan--;
        }
    }
    fasce_valide(b);
}

// In panchina alla posizione k (k == npan: in fondo).
static void metti_panchina(bozza *b, int k, long long id) {
    long long vecchio = k < b->npan ? b->pan[k] : 0;
    // Posizione del vecchio prima di togliere il nuovo, che potrebbe stare piu' in alto.
    togli(b, id);
    if (vecchio) {
        for (int t = 0; t < b->npan; t++)
            if (b->pan[t] == vecchio) {
                b->pan[t] = id;
                return;
            }
    }
    if (b->npan < MAX_PANCHINA) b->pan[b->npan++] = id;
}

static int problemi(const bozza *b, char *out, size_t n) {
    int vuoti = 0, np = 0;
    for (int i = 0; i < TITOLARI; i++)
        if (!b->tit[i]) vuoti++;
    bool por = false;
    for (int i = 0; i < b->npan; i++)
        if (portiere(trova(b->pan[i]))) por = true;
    out[0] = 0;
    size_t o = 0;
#define AGGIUNGI(...) do { o += snprintf(out + o, o < n ? n - o : 0, "%s", np++ ? ", " : ""); \
                           o += snprintf(out + o, o < n ? n - o : 0, __VA_ARGS__); } while (0)
    if (vuoti == 1) AGGIUNGI("manca un titolare");
    else if (vuoti > 1) AGGIUNGI("mancano %d titolari", vuoti);
    if (!por) AGGIUNGI("in panchina serve un portiere");
    if (!b->cap) AGGIUNGI("manca il capitano");
    if (!b->vice) AGGIUNGI("manca il vice");
#undef AGGIUNGI
    return np;
}

static bool modificata(void) {
    const bozza *a = &S->b, *c = &S->salvata;
    if (a->modulo != c->modulo || a->npan != c->npan || a->cap != c->cap || a->vice != c->vice) return true;
    return memcmp(a->tit, c->tit, sizeof(a->tit)) || memcmp(a->pan, c->pan, a->npan * sizeof(long long));
}

// --- Selettore -------------------------------------------------------------

static int peso_prob(const giocatore *g) {
    if (!strcmp(g->prob, "Titolare")) return 100 + (g->perc > 0 ? g->perc : 0);
    if (!strcmp(g->prob, "Panchina")) return g->perc > 0 ? g->perc : 0;
    return 0;
}

static int cmp_cand(const void *pa, const void *pb) {
    int a = *(const int *)pa, b = *(const int *)pb;
    if (a < 0 || b < 0) return a < 0 ? -1 : 1;
    const giocatore *ga = &S->rosa[a], *gb = &S->rosa[b];
    if (S->scelta == T_SLOT) {
        int ma = malus(ga, S->scelta_i), mb = malus(gb, S->scelta_i);
        if (ma != mb) return ma - mb;
    }
    if (ga->min_ruolo != gb->min_ruolo) return ga->min_ruolo - gb->min_ruolo;
    int pa_ = peso_prob(ga), pb_ = peso_prob(gb);
    if (pa_ != pb_) return pb_ - pa_;
    return strcmp(ga->nome, gb->nome);
}

static bool in_panchina(long long id) {
    for (int i = 0; i < S->b.npan; i++)
        if (S->b.pan[i] == id) return true;
    return false;
}

static bool titolare(long long id) {
    for (int i = 0; i < TITOLARI; i++)
        if (S->b.tit[i] == id) return true;
    return false;
}

static void apri_scelta(tipo_bersaglio t, int i) {
    S->scelta = t;
    S->scelta_i = i;
    S->ncand = 0;
    long long occupante = t == T_SLOT ? S->b.tit[i] : t == T_PANCHINA ? S->b.pan[i] : 0;
    if (occupante) S->cand[S->ncand++] = -1;
    for (int k = 0; k < S->nrosa; k++) {
        const giocatore *g = &S->rosa[k];
        if (g->id == occupante) continue;
        if (t == T_SLOT && malus(g, i) < 0) continue;
        if (t != T_SLOT && in_panchina(g->id)) continue;
        S->cand[S->ncand++] = k;
    }
    qsort(S->cand, S->ncand, sizeof(int), cmp_cand);
    S->cand_list.sel = S->cand_list.scroll = 0;
    ui_list_set_count(&S->cand_list, S->ncand);
}

static void conferma_scelta(void) {
    int c = S->cand[S->cand_list.sel];
    bozza *b = &S->b;
    if (c < 0) {
        long long id = S->scelta == T_SLOT ? b->tit[S->scelta_i] : b->pan[S->scelta_i];
        togli(b, id);
    } else if (S->scelta == T_SLOT) {
        metti_slot(b, S->scelta_i, S->rosa[c].id);
    } else {
        metti_panchina(b, S->scelta == T_AGGIUNGI ? b->npan : S->scelta_i, S->rosa[c].id);
    }
    S->scelta = T_NESSUNO;
}

// --- Salvataggio -----------------------------------------------------------

static bool salva(void) {
    bozza *b = &S->b;
    json_t *body = json_object();
    json_object_set_new(body, "giornata", json_integer(S->giornata));
    json_object_set_new(body, "modulo", json_string(S->moduli[b->modulo].codice));
    json_t *t = json_array(), *p = json_array();
    for (int i = 0; i < TITOLARI; i++) json_array_append_new(t, json_integer(b->tit[i]));
    for (int i = 0; i < b->npan; i++) json_array_append_new(p, json_integer(b->pan[i]));
    json_object_set_new(body, "titolari", t);
    json_object_set_new(body, "panchina", p);
    json_object_set_new(body, "capitano", json_integer(b->cap));
    json_object_set_new(body, "vice_capitano", json_integer(b->vice));

    ui_busy("Salvo la formazione...");
    json_t *r = NULL;
    api_esito e = api_send("PUT", "/formazione", body, &r);
    json_decref(body);
    if (!e.ok) return !mostra_errore("Formazione non salvata", &e);
    char ora[8] = "";
    time_t quando = ui_parse_iso(js(r, "salvata"));
    if (quando) ui_fmt_ora(quando, ora, sizeof(ora));
    char msg[64];
    snprintf(msg, sizeof(msg), "Formazione salvata%s%s", ora[0] ? " alle " : "", ora);
    ui_toast(msg, COL_GREEN);
    json_decref(r);
    S->salvata = S->b;
    return true;
}

// --- Disegno ---------------------------------------------------------------

static u32 colore_prob(const giocatore *g) {
    if (!g || !g->prob[0]) return COL_LINE;
    if (!strcmp(g->prob, "Titolare")) return COL_GREEN;
    if (!strcmp(g->prob, "Panchina")) return COL_GOLD;
    if (!strcmp(g->prob, "Infortunato") || !strcmp(g->prob, "Squalificato")) return COL_RED;
    return COL_MUTED;
}

static void testo_prob(const giocatore *g, char *out, size_t n) {
    out[0] = 0;
    if (!g->prob[0]) return;
    if (!strcmp(g->prob, "Titolare")) snprintf(out, n, "Tit %d%%", g->perc);
    else if (!strcmp(g->prob, "Panchina")) snprintf(out, n, "Pan %d%%", g->perc);
    else if (!strcmp(g->prob, "Infortunato")) snprintf(out, n, "Infort.");
    else if (!strcmp(g->prob, "Squalificato")) snprintf(out, n, "Squal.");
    else snprintf(out, n, "Non prev.");
}

// Posizione dello slot i sul campo (attacco a destra, linea dall'alto in basso).
static void pos_slot(int i, float *x, float *y, float *w, float *h) {
    const modulo *m = &S->moduli[S->b.modulo];
    int col = 0, idx = 0, quanti = 1;
    if (i > 0) {
        int k = i - 1;
        for (int l = 0; l < m->nlinee; l++) {
            if (k < m->linee[l]) {
                col = l + 1;
                idx = k;
                quanti = m->linee[l];
                break;
            }
            k -= m->linee[l];
        }
    }
    int ncol = m->nlinee + 1;
    float top = 30, alto = 182, cw = (float)TOP_W / ncol;
    *w = cw - 6 > 96 ? 96 : cw - 6;
    *h = 32;
    *x = col * cw + (cw - *w) / 2;
    float passo = alto / quanti;
    *y = top + idx * passo + (passo - *h) / 2;
}

static void draw_campo(void) {
    const modulo *m = &S->moduli[S->b.modulo];
    char dx[48], data[40];
    if (S->scadenza) {
        ui_fmt_data(S->scadenza, data, sizeof(data));
        snprintf(dx, sizeof(dx), S->modificabile ? "entro %s" : "chiusa %s", data);
    } else {
        dx[0] = 0;
    }
    char tit[48];
    snprintf(tit, sizeof(tit), "%dª giornata  ·  %s", S->giornata, m->etichetta);
    ui_header(TOP_W, tit, dx);

    // Erba a strisce e linee del campo.
    for (int k = 0; k < 8; k++) ui_rect(k * 50, 27, 50, 187, k % 2 ? COL_PITCH : COL_PITCH2);
    u32 linea = C2D_Color32(0xff, 0xff, 0xff, 0x30);
    ui_rect(TOP_W / 2, 27, 1, 187, linea);
    C2D_DrawCircleSolid(TOP_W / 2, 120, 0, 3, linea);

    for (int i = 0; i < TITOLARI; i++) {
        float x, y, w, h;
        pos_slot(i, &x, &y, &w, &h);
        bool sel = S->scelta == T_NESSUNO ? S->cur == i + 1 : (S->scelta == T_SLOT && S->scelta_i == i);
        giocatore *g = S->b.tit[i] ? trova(S->b.tit[i]) : NULL;
        ui_panel(x, y, w, h, 5, sel ? COL_SEL : C2D_Color32(0x10, 0x1c, 0x12, 0xe0), sel ? COL_GOLD : COL_LINE);
        ui_rect(x + 1, y + 4, 3, h - 8, colore_prob(g));
        ui_text(x + 7, y + 2, 10, COL_MUTED, AL_LEFT, w - 30, m->slot_txt[i]);
        if (g) {
            float bx = x + w - 3;
            if (g->id == S->b.cap) bx -= ui_chip(bx - ui_text_w(9, "C") - 8, y + 2, 9, COL_GOLD, COL_BG, "C") + 2;
            else if (g->id == S->b.vice) bx -= ui_chip(bx - ui_text_w(9, "VC") - 8, y + 2, 9, COL_MUTED, COL_BG, "VC") + 2;
            if (malus(g, i) == 1) ui_chip(bx - ui_text_w(9, "-1") - 8, y + 2, 9, COL_ORANGE, COL_BG, "-1");
            ui_text(x + 7, y + 15, 12, COL_TEXT, AL_LEFT, w - 10, g->nome);
        } else {
            ui_text(x + 7, y + 15, 12, COL_MUTED, AL_LEFT, w - 10, "+ scegli");
        }
    }

    char prob[160];
    if (!S->modificabile)
        ui_text(TOP_W / 2, 219, 12, COL_RED, AL_CENTER, TOP_W - 16, "Formazione chiusa: non si puo' piu' modificare.");
    else if (problemi(&S->b, prob, sizeof(prob)))
        ui_textf(TOP_W / 2, 219, 12, COL_GOLD, AL_CENTER, TOP_W - 16, "Per salvare: %s.", prob);
    else
        ui_text(TOP_W / 2, 219, 12, modificata() ? COL_GREEN : COL_MUTED, AL_CENTER, TOP_W - 16,
                modificata() ? "Pronta: premi START per salvare." : "Formazione salvata.");
}

static void draw_riga_giocatore(float x, float y, float w, const giocatore *g, bool sel, const char *tag, u32 tagc) {
    ui_rect(x, y + 2, 3, 13, colore_prob(g));
    ui_text(x + 7, y + 1, 13, sel ? COL_GOLD : COL_TEXT, AL_LEFT, 112, g->nome);
    ui_text(x + 124, y + 3, 10, COL_MUTED, AL_LEFT, 52, g->ruoli_txt);
    ui_text(x + 180, y + 3, 10, COL_MUTED, AL_LEFT, 54, g->partita[0] ? g->partita : g->club);
    char p[16];
    testo_prob(g, p, sizeof(p));
    if (tag && *tag) ui_text(x + w - 4, y + 2, 11, tagc, AL_RIGHT, 0, tag);
    else ui_text(x + w - 4, y + 3, 10, colore_prob(g), AL_RIGHT, 0, p);
}

static void draw_bottom_normale(void) {
    // Modulo
    bool sm = S->cur == 0;
    ui_panel(6, 4, BOT_W - 12, 26, 6, sm ? COL_SEL : COL_PANEL, sm ? COL_GOLD : COL_LINE);
    ui_text(16, 9, 13, COL_MUTED, AL_LEFT, 0, "Modulo");
    ui_textf(BOT_W / 2 + 20, 7, 16, COL_GOLD, AL_CENTER, 0, G_L "  %s  " G_R, S->moduli[S->b.modulo].etichetta);

    // Dettaglio dell'elemento selezionato
    giocatore *g = NULL;
    if (S->cur >= 1 && S->cur <= TITOLARI) g = S->b.tit[S->cur - 1] ? trova(S->b.tit[S->cur - 1]) : NULL;
    else if (S->cur > TITOLARI && S->cur - TITOLARI - 1 < S->b.npan) g = trova(S->b.pan[S->cur - TITOLARI - 1]);
    ui_panel(6, 34, BOT_W - 12, 40, 6, COL_BG2, COL_LINE);
    if (g) {
        char p[16];
        testo_prob(g, p, sizeof(p));
        ui_text(14, 37, 14, COL_TEXT, AL_LEFT, 150, g->nome);
        ui_textf(BOT_W - 14, 39, 11, COL_MUTED, AL_RIGHT, 140, "%s  ·  %s", g->ruoli_txt, g->partita[0] ? g->partita : g->club);
        ui_textf(14, 56, 11, colore_prob(g), AL_LEFT, BOT_W - 28, "%s%s%s", p[0] ? p : "Probabili non disponibili",
                 g->nota[0] ? "  ·  " : "", g->nota);
    } else if (S->cur >= 1 && S->cur <= TITOLARI) {
        ui_textf(14, 46, 12, COL_MUTED, AL_LEFT, BOT_W - 28, "Slot %s vuoto: " G_A " per scegliere",
                 S->moduli[S->b.modulo].slot_txt[S->cur - 1]);
    } else {
        ui_text(14, 46, 12, COL_MUTED, AL_LEFT, BOT_W - 28, "Scegli uno slot o la panchina");
    }

    // Panchina
    ui_textf(10, 78, 12, COL_MUTED, AL_LEFT, 0, "Panchina  %d/%d", S->b.npan, MAX_PANCHINA);
    ui_list *l = &S->pan_list;
    int righe = S->b.npan + (S->b.npan < MAX_PANCHINA ? 1 : 0);
    ui_list_set_count(l, righe);
    if (S->cur > TITOLARI) l->sel = S->cur - TITOLARI - 1;
    ui_list_set_count(l, righe);
    int vis = ui_list_visible(l);
    for (int k = 0; k < vis && l->scroll + k < righe; k++) {
        int i = l->scroll + k;
        float y = l->y + k * l->row_h;
        bool sel = S->cur == TITOLARI + 1 + i;
        if (sel) ui_rrect(l->x, y, l->w - 4, l->row_h, 3, COL_SEL);
        if (i < S->b.npan) {
            giocatore *p = trova(S->b.pan[i]);
            ui_textf(l->x + 2, y + 2, 11, COL_MUTED, AL_LEFT, 0, "%d", i + 1);
            if (p) draw_riga_giocatore(l->x + 16, y, l->w - 20, p, sel, NULL, 0);
        } else {
            ui_text(l->x + 16, y + 1, 13, sel ? COL_GOLD : COL_MUTED, AL_LEFT, 0, "+ Aggiungi in panchina");
        }
    }
    ui_list_scrollbar(l);
}

static void draw_bottom_scelta(void) {
    char tit[64];
    if (S->scelta == T_SLOT) snprintf(tit, sizeof(tit), "Slot %s", S->moduli[S->b.modulo].slot_txt[S->scelta_i]);
    else if (S->scelta == T_PANCHINA) snprintf(tit, sizeof(tit), "Panchina, posto %d", S->scelta_i + 1);
    else snprintf(tit, sizeof(tit), "Aggiungi in panchina");
    ui_header(BOT_W, tit, NULL);

    ui_list *l = &S->cand_list;
    int vis = ui_list_visible(l);
    for (int k = 0; k < vis && l->scroll + k < l->count; k++) {
        int i = l->scroll + k;
        float y = l->y + k * l->row_h;
        bool sel = i == l->sel;
        if (sel) ui_rrect(l->x, y, l->w - 4, l->row_h, 3, COL_SEL);
        int c = S->cand[i];
        if (c < 0) {
            ui_text(l->x + 7, y + 2, 13, COL_RED, AL_LEFT, 0, "Lascia vuoto");
            continue;
        }
        const giocatore *g = &S->rosa[c];
        const char *tag = NULL;
        u32 tc = COL_MUTED;
        if (S->scelta == T_SLOT && malus(g, S->scelta_i) == 1) tag = "-1", tc = COL_ORANGE;
        else if (titolare(g->id)) tag = "in campo";
        else if (in_panchina(g->id)) tag = "panchina";
        draw_riga_giocatore(l->x, y, l->w - 4, g, sel, tag, tc);
    }
    if (!l->count) ui_text(BOT_W / 2, 100, 13, COL_MUTED, AL_CENTER, 0, "Nessun giocatore disponibile");
    ui_list_scrollbar(l);
}

// --- Ciclo -----------------------------------------------------------------

// Primo slot della linea accanto (dir -1 o +1), per muoversi sul campo.
static int slot_linea_vicina(int slot, int dir) {
    float x, y, w, h;
    pos_slot(slot, &x, &y, &w, &h);
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < TITOLARI; i++) {
        float x2, y2, w2, h2;
        pos_slot(i, &x2, &y2, &w2, &h2);
        if ((dir < 0 && x2 >= x - 1) || (dir > 0 && x2 <= x + 1)) continue;
        float d = (x2 - x) * (x2 - x) * 0.2f + (y2 - y) * (y2 - y);
        if (d < bd) bd = d, best = i;
    }
    return best < 0 ? slot : best;
}

screen_id formazione_run(void) {
    if (!g_app.squadra_id) {
        ui_message("Formazione", "Non hai una squadra in questa stagione.");
        return SCR_HOME;
    }
    S = calloc(1, sizeof(form_state));
    if (!S) return SCR_HOME;
    ui_list_setup(&S->pan_list, 6, 94, BOT_W - 8, SCR_H - 116, 17);
    ui_list_setup(&S->cand_list, 6, 30, BOT_W - 8, SCR_H - 52, 18);

    ui_busy("Carico la formazione...");
    screen_id out = SCR_HOME;
    int esito = carica();
    if (esito <= 0) {
        out = esito < 0 ? SCR_LOGIN : SCR_HOME;
        free(S);
        S = NULL;
        return out;
    }
    if (!S->nmoduli) {
        ui_message("Formazione", "Il server non ha mandato i moduli.");
        free(S);
        S = NULL;
        return SCR_HOME;
    }
    S->cur = 1;

    out = SCR_ESCI;
    while (aptMainLoop()) {
        ui_input in;
        ui_read_input(&in);
        bozza *b = &S->b;
        int ultimo = TITOLARI + b->npan + (b->npan < MAX_PANCHINA ? 1 : 0);

        if (S->scelta != T_NESSUNO) {
            ui_list_input(&S->cand_list, in.down);
            int t = in.touch ? ui_list_touch(&S->cand_list, &in.tp) : -1;
            if (t >= 0) S->cand_list.sel = t;
            if (in.down & KEY_B) S->scelta = T_NESSUNO;
            else if (((in.down & KEY_A) || t >= 0) && S->cand_list.count) conferma_scelta();
        } else {
            if (in.down & KEY_B) {
                if (!modificata() || ui_confirm("Modifiche non salvate", "Esci senza salvare la formazione?")) {
                    out = SCR_HOME;
                    break;
                }
            }
            if (in.down & KEY_UP) S->cur = S->cur > 0 ? S->cur - 1 : ultimo;
            if (in.down & KEY_DOWN) S->cur = S->cur < ultimo ? S->cur + 1 : 0;
            if (S->cur > ultimo) S->cur = ultimo;

            if (S->modificabile) {
                int dm = (in.down & KEY_L) ? -1 : (in.down & KEY_R) ? 1 : 0;
                if (S->cur == 0) dm += (in.down & KEY_LEFT) ? -1 : (in.down & KEY_RIGHT) ? 1 : 0;
                if (dm) cambia_modulo(b, (b->modulo + dm + S->nmoduli) % S->nmoduli);
            }
            // Sul campo le frecce laterali passano alla linea accanto.
            if (S->cur >= 1 && S->cur <= TITOLARI && (in.down & (KEY_LEFT | KEY_RIGHT)))
                S->cur = 1 + slot_linea_vicina(S->cur - 1, (in.down & KEY_LEFT) ? -1 : 1);

            // In panchina le frecce laterali spostano il giocatore nell'ordine dei cambi.
            int k = S->cur - TITOLARI - 1;
            if (S->modificabile && k >= 0 && k < b->npan && (in.down & (KEY_LEFT | KEY_RIGHT))) {
                int j = k + ((in.down & KEY_LEFT) ? -1 : 1);
                if (j >= 0 && j < b->npan) {
                    long long t = b->pan[k];
                    b->pan[k] = b->pan[j];
                    b->pan[j] = t;
                    S->cur = TITOLARI + 1 + j;
                }
            }

            // Tocco: modulo e panchina sullo schermo inferiore.
            if (in.touch) {
                if (ui_touch_in(&in, 6, 4, BOT_W / 2, 26) && S->modificabile)
                    cambia_modulo(b, (b->modulo + S->nmoduli - 1) % S->nmoduli);
                else if (ui_touch_in(&in, BOT_W / 2, 4, BOT_W / 2 - 6, 26) && S->modificabile)
                    cambia_modulo(b, (b->modulo + 1) % S->nmoduli);
                int t = ui_list_touch(&S->pan_list, &in.tp);
                if (t >= 0) {
                    if (S->cur == TITOLARI + 1 + t && S->modificabile)
                        apri_scelta(t < b->npan ? T_PANCHINA : T_AGGIUNGI, t);
                    S->cur = TITOLARI + 1 + t;
                }
            }

            if (S->modificabile && S->scelta == T_NESSUNO) {
                long long sel_id = 0;
                if (S->cur >= 1 && S->cur <= TITOLARI) sel_id = b->tit[S->cur - 1];
                else if (k >= 0 && k < b->npan) sel_id = b->pan[k];

                if (in.down & KEY_A) {
                    if (S->cur >= 1 && S->cur <= TITOLARI) apri_scelta(T_SLOT, S->cur - 1);
                    else if (k >= 0 && k < b->npan) apri_scelta(T_PANCHINA, k);
                    else if (k == b->npan) apri_scelta(T_AGGIUNGI, k);
                }
                if ((in.down & KEY_X) && sel_id && titolare(sel_id)) {
                    if (b->vice == sel_id) b->vice = b->cap;
                    b->cap = sel_id;
                }
                if ((in.down & KEY_Y) && sel_id && titolare(sel_id)) {
                    if (b->cap == sel_id) b->cap = b->vice;
                    b->vice = sel_id;
                }
                if ((in.down & KEY_SELECT) && sel_id) togli(b, sel_id);
                if (in.down & KEY_START) {
                    char p[160];
                    if (problemi(b, p, sizeof(p))) {
                        char m[200];
                        snprintf(m, sizeof(m), "Per salvare: %s.", p);
                        ui_message("Formazione incompleta", m);
                    } else if (!salva()) {
                        out = SCR_LOGIN;
                        break;
                    }
                }
            } else if (!S->modificabile && (in.down & (KEY_A | KEY_START))) {
                ui_toast("La formazione di questa giornata e' chiusa", COL_RED);
            }
        }

        ui_frame_begin();
        ui_top();
        draw_campo();
        ui_toast_draw();
        ui_bottom();
        if (S->scelta != T_NESSUNO) {
            draw_bottom_scelta();
            ui_footer(BOT_W, G_A " scegli   " G_B " annulla   " G_L G_R " pagina");
        } else {
            draw_bottom_normale();
            ui_footer(BOT_W, S->modificabile
                                 ? G_A " scegli  " G_X " C  " G_Y " VC  SELECT togli  START salva  " G_B " esci"
                                 : G_DPAD " guarda   " G_B " indietro");
        }
        ui_frame_end();
    }
    free(S);
    S = NULL;
    return out;
}
