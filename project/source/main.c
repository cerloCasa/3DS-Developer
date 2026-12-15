// FantaVincenzo per Nintendo 3DS: client di https://fantavincenzo.cerlo.it
//
// Accesso con le credenziali del sito, poi tre sezioni:
//   Live        gare della giornata, punteggi e voti dei giocatori
//   Formazione  modulo, titolari, panchina, capitano e vice
//   Mercato     finestre, movimenti, svincoli, offerte e clausole
//
// Le credenziali restano in sdmc:/3ds/fantavincenzo/accesso.ini finche' non si esce
// dall'account (SELECT nella home).

#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "app.h"
#include "net.h"
#include "ui.h"

#define CARTELLA "sdmc:/3ds/fantavincenzo"
#define FILE_ACCESSO CARTELLA "/accesso.ini"

app_state g_app;

// --- Ruoli -----------------------------------------------------------------

static const char *RUOLI[] = {"Por", "Dc", "B", "Dd", "Ds", "E", "M", "C", "W", "T", "A", "Pc"};

int ruolo_ordine(const char *r) {
    for (int i = 0; i < 12; i++)
        if (!strcmp(RUOLI[i], r)) return i;
    return 99;
}

void ruoli_testo(json_t *ruoli, char *out, size_t n) {
    size_t o = 0;
    out[0] = 0;
    size_t i;
    json_t *r;
    json_array_foreach(ruoli, i, r) {
        o += snprintf(out + o, o < n ? n - o : 0, "%s%s", i ? "/" : "", json_string_value(r));
        if (o >= n) break;
    }
}

int ruoli_min(json_t *ruoli) {
    int m = 99;
    size_t i;
    json_t *r;
    json_array_foreach(ruoli, i, r) {
        int k = ruolo_ordine(json_string_value(r));
        if (k < m) m = k;
    }
    return m;
}

unsigned ruolo_colore(const char *r) {
    int k = ruolo_ordine(r);
    if (k == 0) return C2D_Color32(0xf2, 0xa9, 0x3b, 0xff);           // portiere
    if (k <= 4) return C2D_Color32(0x4c, 0xa8, 0x6a, 0xff);           // difesa
    if (k <= 7) return C2D_Color32(0x4a, 0x8c, 0xd8, 0xff);           // centrocampo
    if (k <= 9) return C2D_Color32(0x9a, 0x6a, 0xd8, 0xff);           // trequarti
    return C2D_Color32(0xd8, 0x4a, 0x4a, 0xff);                       // attacco
}

// --- Credenziali -----------------------------------------------------------

static bool carica_accesso(char *user, size_t un, char *pass, size_t pn) {
    FILE *f = fopen(FILE_ACCESSO, "r");
    if (!f) return false;
    char riga[160];
    user[0] = pass[0] = 0;
    while (fgets(riga, sizeof(riga), f)) {
        riga[strcspn(riga, "\r\n")] = 0;
        if (!strncmp(riga, "username=", 9)) snprintf(user, un, "%.63s", riga + 9);
        else if (!strncmp(riga, "password=", 9)) snprintf(pass, pn, "%.63s", riga + 9);
    }
    fclose(f);
    return user[0] && pass[0];
}

static void salva_accesso(const char *user, const char *pass) {
    mkdir("sdmc:/3ds", 0777);
    mkdir(CARTELLA, 0777);
    FILE *f = fopen(FILE_ACCESSO, "w");
    if (!f) return;
    fprintf(f, "username=%s\npassword=%s\n", user, pass);
    fclose(f);
}

static void cancella_accesso(void) { remove(FILE_ACCESSO); }

// Prova le credenziali con GET /api/io e riempie g_app.
static api_esito accedi(const char *user, const char *pass) {
    net_set_credenziali(user, pass);
    json_t *io = NULL;
    api_esito e = api_get("/io", &io);
    if (!e.ok) {
        net_set_credenziali(NULL, NULL);
        return e;
    }
    json_t *u = jo(io, "utente"), *sq = jo(io, "fantasquadra");
    snprintf(g_app.username, sizeof(g_app.username), "%s", js(u, "username"));
    snprintf(g_app.nome, sizeof(g_app.nome), "%s", js(u, "nome"));
    g_app.squadra_id = sq ? ji(sq, "id") : 0;
    snprintf(g_app.squadra, sizeof(g_app.squadra), "%s", sq ? js(sq, "nome") : "");
    json_decref(io);
    return e;
}

bool mostra_errore(const char *titolo, const api_esito *e) {
    if (!strcmp(e->codice, "AUTENTICAZIONE_RICHIESTA")) {
        ui_message("Accesso scaduto", "Le credenziali non sono piu' valide. Accedi di nuovo.");
        cancella_accesso();
        net_set_credenziali(NULL, NULL);
        return true;
    }
    ui_message(titolo, e->messaggio);
    return false;
}

// --- Login -----------------------------------------------------------------

screen_id login_run(void) {
    char user[64] = "", pass[64] = "";
    const char *avviso = NULL;
    int sel = 0; // 0 username, 1 password, 2 accedi

    while (aptMainLoop()) {
        ui_input in;
        ui_read_input(&in);
        if (in.down & KEY_START) return SCR_ESCI;
        if (in.down & KEY_UP) sel = (sel + 2) % 3;
        if (in.down & KEY_DOWN) sel = (sel + 1) % 3;

        int azione = -1;
        if (in.down & KEY_A) azione = sel;
        for (int i = 0; i < 3; i++)
            if (ui_touch_in(&in, 20, 40 + i * 56, BOT_W - 40, 46)) azione = sel = i;

        if (azione == 0) ui_kb_text("Username del sito", user, user, sizeof(user), false);
        if (azione == 1) ui_kb_text("Password", NULL, pass, sizeof(pass), true);
        if (azione == 2) {
            if (!user[0] || !pass[0]) {
                avviso = "Inserisci username e password.";
            } else {
                ui_busy("Accesso in corso...");
                api_esito e = accedi(user, pass);
                if (e.ok) {
                    salva_accesso(user, pass);
                    memset(pass, 0, sizeof(pass));
                    return SCR_HOME;
                }
                ui_message("Accesso non riuscito", e.http == 401 ? "Username o password sbagliati." : e.messaggio);
            }
        }

        ui_frame_begin();
        ui_top();
        ui_rect(0, 0, TOP_W, SCR_H, COL_BG2);
        ui_text(TOP_W / 2, 58, 40, COL_GOLD, AL_CENTER, 0, "FANTA");
        ui_text(TOP_W / 2, 100, 40, COL_ORANGE, AL_CENTER, 0, "VINCENZO");
        ui_text(TOP_W / 2, 156, 14, COL_MUTED, AL_CENTER, 0, "La lega che non c'era. Ed era meglio cosi'.");
        ui_text(TOP_W / 2, 210, 11, COL_MUTED, AL_CENTER, 0, "fantavincenzo.cerlo.it  -  v" APP_VERSION);

        ui_bottom();
        ui_text(BOT_W / 2, 10, 15, COL_TEXT, AL_CENTER, 0, "Accedi con il tuo account del sito");
        char stelle[64];
        size_t np = strlen(pass);
        if (np > sizeof(stelle) - 1) np = sizeof(stelle) - 1;
        memset(stelle, '*', np);
        stelle[np] = 0;
        const char *etichette[] = {"Username", "Password", NULL};
        const char *valori[] = {user, stelle, NULL};
        for (int i = 0; i < 3; i++) {
            float y = 40 + i * 56;
            if (i < 2) {
                ui_panel(20, y, BOT_W - 40, 46, 8, sel == i ? COL_SEL : COL_PANEL, sel == i ? COL_GOLD : COL_LINE);
                ui_text(30, y + 5, 11, COL_MUTED, AL_LEFT, 0, etichette[i]);
                ui_text(30, y + 20, 16, valori[i][0] ? COL_TEXT : COL_MUTED, AL_LEFT, BOT_W - 70,
                        valori[i][0] ? valori[i] : "tocca per scrivere");
            } else {
                ui_panel(20, y, BOT_W - 40, 46, 8, COL_ORANGE, sel == i ? COL_TEXT : COL_GOLD);
                ui_text(BOT_W / 2, y + 13, 18, COL_BG, AL_CENTER, 0, "Accedi");
            }
        }
        if (avviso) ui_text(BOT_W / 2, 208, 12, COL_RED, AL_CENTER, 0, avviso);
        ui_footer(BOT_W, G_DPAD " scegli   " G_A " modifica   START chiudi");
        ui_frame_end();
    }
    return SCR_ESCI;
}

// --- Home ------------------------------------------------------------------

static void aggiorna_stato(void) {
    json_t *s = NULL;
    api_esito e = api_get("/stato", &s);
    if (!e.ok) {
        ui_toast(e.messaggio, COL_RED);
        return;
    }
    json_decref(g_app.stato);
    g_app.stato = s;
}

static void disegna_stato(void) {
    json_t *s = g_app.stato;
    char buf[128], data[48], dur[32];
    float y = 36;

    json_t *gio = jo(s, "giornata");
    ui_panel(10, y, TOP_W - 20, 54, 8, COL_PANEL, COL_LINE);
    if (gio) {
        if (!jnull(gio, "numero"))
            snprintf(buf, sizeof(buf), "%lldª giornata  ·  %lldª di Serie A", ji(gio, "numero"), ji(gio, "numero_serie_a"));
        else
            snprintf(buf, sizeof(buf), "%lldª giornata di Serie A", ji(gio, "numero_serie_a"));
        ui_text(20, y + 6, 16, COL_TEXT, AL_LEFT, 280, buf);
        const char *fase = js(s, "fase");
        u32 fc = !strcmp(fase, "Live") ? COL_RED : !strcmp(fase, "Formazione") ? COL_GOLD : COL_MUTED;
        if (*fase) ui_chip(TOP_W - 20 - ui_text_w(12, fase) - 8, y + 8, 12, COL_PANEL2, fc, fase);
        time_t sc = ui_parse_iso(js(s, "scadenza_formazione"));
        if (sc && !strcmp(fase, "Formazione")) {
            ui_fmt_data(sc, data, sizeof(data));
            ui_fmt_durata((long)(sc - ui_now()), dur, sizeof(dur));
            snprintf(buf, sizeof(buf), "Formazione entro %s  ·  mancano %s", data, dur);
            ui_text(20, y + 30, 13, COL_GOLD, AL_LEFT, TOP_W - 50, buf);
        } else if (!strcmp(fase, "Live")) {
            ui_text(20, y + 30, 13, COL_RED, AL_LEFT, 0, "Giornata in corso: guarda il live");
        } else {
            ui_text(20, y + 30, 13, COL_MUTED, AL_LEFT, 0, "Giornata conclusa");
        }
    } else {
        ui_text(20, y + 18, 14, COL_MUTED, AL_LEFT, 0, "Nessuna giornata in programma");
    }

    y += 62;
    json_t *m = jo(s, "mercato");
    json_t *aperta = jo(m, "aperta"), *prossima = jo(m, "prossima");
    ui_panel(10, y, TOP_W - 20, 54, 8, COL_PANEL, COL_LINE);
    ui_text(20, y + 6, 16, COL_TEXT, AL_LEFT, 0, "Mercato");
    if (aperta) {
        time_t ch = ui_parse_iso(js(aperta, "chiusura"));
        ui_fmt_data(ch, data, sizeof(data));
        ui_fmt_durata((long)(ch - ui_now()), dur, sizeof(dur));
        ui_chip(TOP_W - 20 - ui_text_w(12, "Aperto") - 8, y + 8, 12, COL_PANEL2, COL_GREEN, "Aperto");
        snprintf(buf, sizeof(buf), "Chiude %s  ·  mancano %s", data, dur);
        ui_text(20, y + 30, 13, COL_GREEN, AL_LEFT, TOP_W - 50, buf);
    } else if (prossima) {
        ui_fmt_data(ui_parse_iso(js(prossima, "apertura")), data, sizeof(data));
        snprintf(buf, sizeof(buf), "Prossima finestra: %s", data);
        ui_text(20, y + 30, 13, COL_MUTED, AL_LEFT, TOP_W - 50, buf);
    } else {
        ui_text(20, y + 30, 13, COL_MUTED, AL_LEFT, 0, "Nessuna finestra in programma");
    }

    y += 62;
    ui_text(TOP_W / 2, y + 4, 13, COL_MUTED, AL_CENTER, TOP_W - 20,
            g_app.squadra[0] ? g_app.squadra : "Non hai una squadra in questa stagione");
    ui_textf(TOP_W / 2, y + 22, 11, COL_MUTED, AL_CENTER, TOP_W - 20, "Allenatore: %s", g_app.nome);
}

screen_id home_run(void) {
    static const char *VOCI[] = {"Live", "Formazione", "Mercato"};
    static const char *SOTTO[] = {"Gare, punteggi e voti", "Modulo, titolari e panchina", "Svincoli, offerte e clausole"};
    static const screen_id DEST[] = {SCR_LIVE, SCR_FORMAZIONE, SCR_MERCATO};
    static int sel = 0;

    ui_busy("Aggiorno lo stato della lega...");
    aggiorna_stato();
    u64 ultimo = osGetTime();

    while (aptMainLoop()) {
        ui_input in;
        ui_read_input(&in);
        if (in.down & KEY_START) return SCR_ESCI;
        if (in.down & KEY_SELECT) {
            if (ui_confirm("Esci dall'account", "Vuoi uscire dall'account? Al prossimo avvio dovrai accedere di nuovo.")) {
                cancella_accesso();
                net_set_credenziali(NULL, NULL);
                return SCR_LOGIN;
            }
        }
        if (in.down & KEY_UP) sel = (sel + 2) % 3;
        if (in.down & KEY_DOWN) sel = (sel + 1) % 3;
        if (in.down & KEY_Y || osGetTime() - ultimo > 60000) {
            aggiorna_stato();
            ultimo = osGetTime();
        }
        for (int i = 0; i < 3; i++)
            if (ui_touch_in(&in, 14, 12 + i * 68, BOT_W - 28, 60)) return DEST[i];
        if (in.down & KEY_A) return DEST[sel];

        ui_frame_begin();
        ui_top();
        ui_header(TOP_W, "FANTAVINCENZO", g_app.username);
        if (g_app.stato) disegna_stato();
        ui_toast_draw();

        ui_bottom();
        for (int i = 0; i < 3; i++) {
            float y = 12 + i * 68;
            ui_panel(14, y, BOT_W - 28, 60, 10, sel == i ? COL_SEL : COL_PANEL, sel == i ? COL_GOLD : COL_LINE);
            ui_text(30, y + 10, 20, sel == i ? COL_GOLD : COL_TEXT, AL_LEFT, 0, VOCI[i]);
            ui_text(30, y + 36, 12, COL_MUTED, AL_LEFT, 0, SOTTO[i]);
        }
        ui_footer(BOT_W, G_A " apri   " G_Y " aggiorna   SELECT esci account   START chiudi");
        ui_frame_end();
    }
    return SCR_ESCI;
}

// --- Avvio -----------------------------------------------------------------

int main(void) {
    gfxInitDefault();
    romfsInit();
    if (!ui_init()) {
        gfxExit();
        return 1;
    }
    bool rete = net_init();

    screen_id s = SCR_LOGIN;
    if (!rete) {
        ui_message("Rete non disponibile", "Non riesco ad avviare la rete. Attiva il Wi-Fi e riapri l'app.");
        s = SCR_ESCI;
    } else {
        char user[64], pass[64];
        if (carica_accesso(user, sizeof(user), pass, sizeof(pass))) {
            ui_busy("Accesso in corso...");
            api_esito e = accedi(user, pass);
            if (e.ok) s = SCR_HOME;
            else if (e.http == 401) cancella_accesso();
            else ui_message("Accesso non riuscito", e.messaggio);
            memset(pass, 0, sizeof(pass));
        }
    }

    while (s != SCR_ESCI) {
        switch (s) {
        case SCR_LOGIN: s = login_run(); break;
        case SCR_HOME: s = home_run(); break;
        case SCR_LIVE: s = live_run(); break;
        case SCR_FORMAZIONE: s = formazione_run(); break;
        case SCR_MERCATO: s = mercato_run(); break;
        default: s = SCR_ESCI; break;
        }
    }

    json_decref(g_app.stato);
    if (rete) net_exit();
    ui_exit();
    romfsExit();
    gfxExit();
    return 0;
}
