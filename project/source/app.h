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

// Badge e fumetti: quante cose aspettano nella sezione.
bool place_needs_attention(int place);  // deposito pieno, guasto, uovo pronto...
unsigned badge_farm(void);
unsigned badge_orders(void);            // ordini consegnabili
unsigned badge_mail(void);              // lettere da leggere

// Barra in alto dello schermo inferiore: ₽, stagione, meteo e ora.
void draw_status_bar(void);
// Intestazione della sezione sotto la barra (titolo e "B indietro").
void draw_section_title(const char *title);

// Mappa della fattoria (home.c): disegnata sullo schermo superiore, cursore su A.place.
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
// Fine giornata con l'anteprima e la conferma (sezione Fattoria e home).
void farm_endday_ask(void);

// Risorse mostrate al massimo nelle liste del Magazzino e del Mercato.
#define FD_MAX_RES_FOR_UI 192
// Menu delle azioni su una risorsa del magazzino (vendi, usa, cibo).
void store_actions(int res);

// Scheda di un Pokemon sullo schermo superiore (lista di scelta e posti).
void mon_card_top(int mon, int place);
