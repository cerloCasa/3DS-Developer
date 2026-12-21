// app.h - stato dell'app della Pokefattoria sul 3DS (fase 8, blocchi 2 e 3).
//
// Una sola partita in memoria statica (la struttura pesa piu' di 60 KB: niente stack).
// Le schermate sono funzioni separate per l'input e per i due schermi; si passa
// dall'una all'altra con app_go, e B torna sempre verso la home.
#pragma once

#include <3ds.h>
#include <stdbool.h>
#include <stdint.h>

#include "farm.h"
#include "farmdata.h"
#include "farmrom.h"
#include "gamedata.h"
#include "gbarom.h"
#include "placeinfo.h"
#include "roster.h"
#include "summary.h"
#include "sim.h"
#include "ui.h"

typedef enum {
    SCR_HOME = 0,
    SCR_FARM,       // miniatura della mappa e azioni della fattoria
    SCR_PLACE,      // dettaglio di un luogo, a pagine
    SCR_PICK,       // scelta di un Pokemon per un posto
    SCR_STORE,      // Magazzino
    SCR_MARKET,     // Mercato
    SCR_ORDERS,     // Ordini e contratto
    SCR_MAIL,       // Posta
    SCR_AGENCY,     // Agenzia: offerte, squadra, prestito
    SCR_BANK,       // Banca: dalla banca, verso la banca, Monete di gioco
    SCR_DIARY,      // Diario: obiettivi, collezioni, Storia, Almanacco, statistiche
    SCR_GAZETTE,    // Gazzetta del giorno
    SCR_AWAY,       // riepilogo "Mentre eri via"
    SCR_MINIGAME,   // minigiochi (accelerometro, microfono, pennino)
    SCR_COUNT
} screen_id;

typedef struct {
    // Dati e partita.
    gamedata gd;
    farmdata fd;
    farm f;
    bool data_ok, farm_ok;
    bool read_only;         // file danneggiato o piu' nuovo: non si scrive mai
    char error[320];
    // ROM di Unbound (facoltativa: sprite e pensione).
    gbarom rom;
    farmrom fr;
    bool has_rom;

    // Tempo e salvataggio.
    int64_t now;            // minuto attuale dell'orologio del 3DS
    sim_date date;          // data di f.last_seen
    bool dirty;
    u64 save_at;            // ms in cui salvare (0 = nessun salvataggio in attesa)
    u64 frame_ms;

    // Schermate.
    screen_id scr;
    int place;              // luogo aperto (mappa, dettaglio)
    unsigned page;          // pagina del dettaglio del luogo
    int pick_slot;          // posto da riempire (SCR_PICK); FARM_GUARD_SLOT per la guardia

    // Agenzia: specie per fascia, dai BST della ROM.
    uint16_t *bst;
    unsigned bst_n;
    roster_pool pool;
    bool pool_ok;

    // Riepilogo "Mentre eri via".
    summary_line away[SUMMARY_MAX];
    unsigned away_n;

    // Opzioni (sdmc:/3ds/pokefattoria/opzioni.ini).
    int opt_lang;           // -1 = come il 3DS, altrimenti fd_lang
    bool opt_news;          // notifiche nel menu HOME alla chiusura
    bool opt_music;         // tema della fattoria (fase 10)
    bool opt_sfx;           // suoni di raccolta, vendita, ordini, schiuse, leggendari
    uint32_t news_hash;     // ultima notifica inviata (per non ripeterla)
    fd_lang sys_lang;       // lingua del 3DS
    bool quit;              // "Salva ed esci" dalle opzioni
} app;

extern app A;

// Lingua dei dati della fattoria (nomi di luoghi e risorse).
fd_lang app_lang(void);
const char *place_name(int place);
const char *res_name(int res);
const char *mon_name(const farm_mon *m);

// Cambia schermata (e mangia i tasti di questo fotogramma).
void app_go(screen_id s);
// Segna la partita come cambiata: si salva fra poco (o subito, se now e' vero).
void app_changed(bool now);
void app_save_now(void);

// Stato dei luoghi (fase 11): calcolato in memoria e aggiornato un luogo per fotogramma
// (place_info_tick), cosi' la mappa resta fluida. Il luogo aperto e' sempre aggiornato.
const place_info *place_info_of(int place);
void place_info_tick(void);
void place_info_dirty(void);            // la partita e' cambiata: tutti da rifare
const char *place_state_name(place_state s);
u32 place_state_color(place_state s);
// Gettone dello stato (pallino e parola). Restituisce la larghezza.
float ui_state_chip(float x, float y, float px, place_state s);
// Tempi e numeri: "ora", "4 min", "1 h 05", "3 h", "> 1 g", "-" se mai; "~" davanti
// alle stime oltre l'ora. Decimali con la virgola in italiano.
void fmt_eta(char *out, size_t size, int32_t minutes);
void fmt_dec(char *out, size_t size, float v);

// Azioni dei servizi (scr_store.c), usate anche dalle pagine dei luoghi: messaggio
// dell'esito, scorta della Bancarella (poi il posto), dono al Museo, spedizione dal Molo.
void srv_toast(int serv_status_code);
void srv_stall_ask(int res);
void srv_museum_give(int res, uint32_t qty);
void srv_ship_ask(int res);

// Badge e fumetti: quante cose aspettano nella sezione.
bool place_needs_attention(int place);  // fermo: deposito pieno, ingredienti, guasto, letti
unsigned badge_farm(void);
unsigned badge_orders(void);            // ordini consegnabili
unsigned badge_mail(void);              // lettere da leggere

// Barra in alto dello schermo inferiore: ₽, stagione, meteo e ora.
void draw_status_bar(void);
// Intestazione della sezione sotto la barra (titolo e "B indietro").
void draw_section_title(const char *title);

// Mappa della fattoria (home.c): disegnata sullo schermo superiore, cursore su A.place.
// 3D leggero: spostamento degli oggetti sollevati per l'occhio disegnato (0 = piatto).
void map_set_eye(float shift, bool main_pass);
void map_draw(bool cursor, int highlight);
void map_move_cursor(int dx, int dy);
// Miniatura toccabile per la sezione Fattoria: luogo toccato o -1.
int map_mini(float x, float y, float w, float h);

// Schermate.
void home_input(void);
void home_bottom(void);
void farm_input(void);
void farm_bottom(void);
void place_input(void);
void place_top(void);
void place_bottom(void);
void pick_input(void);
void pick_top(void);
void pick_bottom(void);
void store_input(void);
void store_top(void);
void store_bottom(void);
void market_input(void);
void market_top(void);
void market_bottom(void);
void orders_input(void);
void orders_top(void);
void orders_bottom(void);
void mail_input(void);
void mail_top(void);
void mail_bottom(void);
void agency_input(void);
void agency_top(void);
void agency_bottom(void);
void bank_input(void);
void bank_top(void);
void bank_bottom(void);
void bank_leave(void);          // chiude la banca in memoria
void diary_input(void);
void diary_top(void);
void diary_bottom(void);
void gazette_input(void);
void gazette_top(void);
void gazette_bottom(void);
void away_input(void);
void away_top(void);
void away_bottom(void);

// Minigiochi (scr_minigame.c). minigame_for_place: true se il luogo ne ha; con open
// apre il gioco (o il menu, se sono due).
void minigame_open(int kind, int place);
bool minigame_for_place(int place, bool open);
void minigame_input(void);
void minigame_top(void);
void minigame_bottom(void);
void minigame_leave(void);

// Opzioni (START) e schede rapide (L+R tenuti): extra.c.
void options_open(void);
void news_on_exit(void);   // notifica del menu HOME con depositi pieni e cliente speciale
void options_load(void);
bool quick_active(void);
void quick_input(void);
void quick_draw(void);
// Prepara il riepilogo dopo un'assenza; true se vale la pena mostrarlo.
bool away_prepare(const sim_report *r);

// Fine giornata con l'anteprima e la conferma (sezione Fattoria e home).
void farm_endday_ask(void);
void farm_steps_menu(void);       // passi della Fine giornata (resta aperto)
void app_collect_all(void);       // raccoglie i depositi di tutti i luoghi

// Risorse mostrate al massimo nelle liste del Magazzino e del Mercato.
#define FD_MAX_RES_FOR_UI 192
// Menu delle azioni su una risorsa del magazzino (vendi, usa, cibo).
void store_actions(int res);

// Scheda di un Pokemon sullo schermo superiore (lista di scelta e posti).
void mon_card_top(int mon, int place);
