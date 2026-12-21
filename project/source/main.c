// Pokefattoria - app per 3DS (fase 8: base dell'app, sezioni, Agenzia, Banca e Diario).
//
// All'avvio legge i dati dalla romfs, la ROM di Unbound se c'e' (sprite e pensione) e
// la partita da sdmc:/3ds/pokefattoria/fattoria.pkf, o ne crea una nuova. Poi a ogni
// fotogramma porta la simulazione all'ora del 3DS, minuto per minuto, e salva:
// qualche secondo dopo ogni azione, ogni minuto mentre la fattoria lavora, e sempre
// all'uscita, prima della sospensione e prima dello spegnimento dello schermo.
//
// Comandi della home: croce = cursore sulla mappa, A = apri il luogo, X = raccogli
// tutto, L/R + Y = pulsanti del menu (o il pennino), L+R tenuti = schede rapide,
// START = opzioni (lingua, vacanza, passi della Fine giornata, salva ed esci).
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "app.h"
#include "audio.h"
#include "draw.h"
#include "exchange.h"
#include "farm_bank.h"
#include "lang.h"
#include "library.h"
#include "pixart.h"
#include "playcoins.h"
#include "probe.h"
#include "story.h"

#define SAVE_EVERY_MS 60000     // mentre la simulazione avanza
#define CATCHUP_NOTICE 30       // minuti di assenza oltre i quali si mostra "Calcolo..."

// Stack del thread principale: i 32 KB predefiniti di libctru sono pochi per la
// simulazione e i caricamenti (le strutture grandi stanno comunque sull'heap).
u32 __stacksize__ = 256 * 1024;

static C3D_RenderTarget *g_top, *g_top_r, *g_bot;

// --- Avvio ------------------------------------------------------------------------

static void frame_message(const char *msg) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    draw_frame_begin();
    C2D_TargetClear(g_top, COL_WOOD);
    C2D_SceneBegin(g_top);
    ui_wood_bg();
    ui_paper(40, 80, TOP_W - 80, 80);
    ui_text_wrap(56, 96, TOP_W - 112, 13, COL_INK, msg);
    C2D_TargetClear(g_bot, COL_WOOD);
    C2D_SceneBegin(g_bot);
    ui_wood_bg();
    C3D_FrameEnd(0);
}

// ROM di Unbound accanto a un salvataggio: serve per sprite, mosse e pensione.
static library g_lib;

static void open_rom(void) {
    library *lib = &g_lib;
    library_scan(lib);
    for (unsigned i = 0; i < lib->count && !A.has_rom; i++) {
        const save_entry *e = &lib->items[i];
        if (!e->rom_ok || e->game != GAME_UNBOUND) continue;
        if (!gbarom_open(&A.rom, e->rom_path)) continue;
        if (farmrom_load(&A.fr, &A.rom, &A.gd)) {
            A.has_rom = true;
            A.fd.rom = &A.fr;
            draw_set_rom(&A.rom);
        } else {
            gbarom_close(&A.rom);
        }
    }
}

// Agenzia: BST di ogni specie dalla ROM (le offerte si scelgono per fascia).
static void build_pool(void) {
    if (!A.has_rom || !A.gd.species_count) return;
    A.bst = calloc(A.gd.species_count, sizeof(uint16_t));
    if (!A.bst) return;
    A.bst_n = A.gd.species_count;
    for (unsigned sp = 1; sp < A.bst_n; sp++) {
        gbarom_breeding b;
        if (!gbarom_species_breeding(&A.rom, sp, &b)) continue;
        unsigned sum = 0;
        for (unsigned k = 0; k < 6; k++) sum += b.base[k];
        A.bst[sp] = (uint16_t)sum;
    }
    A.pool_ok = roster_pool_build(&A.pool, &A.gd, &A.fd, A.bst, A.bst_n);
}

// fattoria.ini sulla SD (facoltativo) al posto di quello della romfs.
static void load_sd_cfg(void) {
    FILE *fp = fopen(FARM_DIR "/fattoria.ini", "rb");
    if (!fp) return;
    static char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    fd_cfg_parse(&A.fd.cfg, buf);
    if (A.fd.cfg.bad_keys) ui_toast(T("cfg.bad"), (unsigned)A.fd.cfg.bad_keys);
}

// Scambi e cambi lasciati a meta' (app chiusa o spenta durante la scrittura).
static void recover(void) {
    char msg[200];
    fbank_recover_result br = fbank_recover(FBANK_JOURNAL, FARM_PATH, BANK_PATH, &A.fd, msg, sizeof(msg));
    if (br == FBANK_RECOVER_DONE) ui_toast("%s", T("recover.bank_done"));
    else if (br == FBANK_RECOVER_FAILED) ui_toast("%s", T("recover.bank_failed"));
    FILE *fp = fopen(FX_JOURNAL, "rb");
    if (!fp) return;
    fclose(fp);
    wallet w;
    fx_recover_result xr = FX_RECOVER_FAILED;
    if (playcoins_open(&w)) xr = fx_recover(FX_JOURNAL, FARM_PATH, &A.fd, &w, msg, sizeof(msg));
    playcoins_close();
    if (xr == FX_RECOVER_DONE) ui_toast("%s", T("recover.fx_done"));
    else if (xr == FX_RECOVER_FAILED) ui_toast("%s", T("recover.fx_failed"));
}

// Allenatore del giocatore (per i Pokemon interni spediti nella banca): dal primo
// salvataggio di Unbound, solo in lettura.
static void find_trainer(void) {
    if (A.f.trainer.known) return;
    for (unsigned i = 0; i < g_lib.count; i++) {
        const save_entry *e = &g_lib.items[i];
        if (e->game != GAME_UNBOUND || !e->supported) continue;
        if (fbank_trainer_from_save(&A.f, e->sav_path)) {
            A.dirty = true;
            return;
        }
    }
}

static void mkdirs(void) {
    mkdir("sdmc:/3ds", 0777);
    mkdir(FARM_DIR, 0777);
}

static void load_farm(const probe_profile *prof) {
    int64_t now = sim_minutes_from_3ds_ms(osGetTime());
    farm_status st = farm_load(&A.f, &A.fd, FARM_PATH);
    if (st == FARM_NEW) {
        if (!farm_new(&A.f, &A.fd, &A.gd, now)) {
            snprintf(A.error, sizeof(A.error), "%s", T("err.new"));
            return;
        }
        A.farm_ok = true;
        A.dirty = true;
        ui_toast("%s", T("app.welcome"));
    } else if (st == FARM_OK) {
        A.farm_ok = true;
    } else {
        // File danneggiato o di una versione piu' nuova: si mostra l'errore e non si scrive.
        snprintf(A.error, sizeof(A.error), "%s\n(%s)", T(st == FARM_ERR_VERSION ? "err.version" : "err.corrupt"),
                 farm_status_str(st));
        A.read_only = true;
        return;
    }
    // Profilo del 3DS: nome e compleanno per la Storia.
    if (prof->ok || prof->birthday_ok) {
        if (story_set_profile(&A.f, prof->ok ? prof->name : "", prof->birthday_ok ? prof->month : 0,
                              prof->birthday_ok ? prof->day : 0))
            A.dirty = true;
    }
}

// --- Simulazione --------------------------------------------------------------------

static void report_toasts(const sim_report *r) {
    if (r->orders_new) ui_toast(T("toast.orders"), (unsigned)r->orders_new);
    if (r->hatched) {
        audio_play(SFX_HATCH);
        ui_toast(T("toast.hatched"), (unsigned)r->hatched);
    }
    if (r->incident_total) ui_toast(T("toast.incidents"), (unsigned)r->incident_total);
    if (r->levelups) ui_toast(T("toast.levelups"), (unsigned)r->levelups);
    if (r->full_places) ui_toast("%s", T("toast.full"));
}

static u64 g_last_sim_save;

static void tick(bool first) {
    if (!A.farm_ok || A.read_only) return;
    A.now = sim_minutes_from_3ds_ms(osGetTime());
    if (A.now > A.f.last_seen) {
        int64_t away = A.now - A.f.last_seen;
        if (first && away > CATCHUP_NOTICE) frame_message(T("app.catchup"));
        sim_report rep;
        sim_advance(&A.f, &A.fd, &A.gd, A.now, &rep);
        // Dopo un'assenza (avvio o risveglio) il riepilogo "Mentre eri via"; se non vale
        // la pena, bastano i soliti avvisi.
        if (!((first || away > CATCHUP_NOTICE) && away_prepare(&rep))) report_toasts(&rep);
        A.dirty = true;
        u64 t = osGetTime();
        if (!A.save_at && t - g_last_sim_save > SAVE_EVERY_MS) A.save_at = t;
    }
    sim_date_from_minutes(A.f.last_seen, &A.date);
    if (A.save_at && osGetTime() >= A.save_at) {
        app_save_now();
        g_last_sim_save = osGetTime();
    }
}

static aptHookCookie g_hook;
static void on_apt(APT_HookType type, void *param) {
    (void)param;
    if (type == APTHOOK_ONSUSPEND || type == APTHOOK_ONSLEEP || type == APTHOOK_ONEXIT) app_save_now();
}

// --- Schermate ----------------------------------------------------------------------

static void screen_input(void) {
    switch (A.scr) {
    case SCR_HOME: home_input(); break;
    case SCR_FARM: farm_input(); break;
    case SCR_PLACE: place_input(); break;
    case SCR_PICK: pick_input(); break;
    case SCR_STORE: store_input(); break;
    case SCR_MARKET: market_input(); break;
    case SCR_ORDERS: orders_input(); break;
    case SCR_MAIL: mail_input(); break;
    case SCR_AGENCY: agency_input(); break;
    case SCR_BANK: bank_input(); break;
    case SCR_DIARY: diary_input(); break;
    case SCR_GAZETTE: gazette_input(); break;
    case SCR_AWAY: away_input(); break;
    case SCR_MINIGAME: minigame_input(); break;
    default: break;
    }
}

static void screen_top(void) {
    switch (A.scr) {
    case SCR_PLACE: place_top(); break;
    case SCR_PICK: pick_top(); break;
    case SCR_STORE: store_top(); break;
    case SCR_MARKET: market_top(); break;
    case SCR_ORDERS: orders_top(); break;
    case SCR_MAIL: mail_top(); break;
    case SCR_AGENCY: agency_top(); break;
    case SCR_BANK: bank_top(); break;
    case SCR_DIARY: diary_top(); break;
    case SCR_GAZETTE: gazette_top(); break;
    case SCR_AWAY: away_top(); break;
    case SCR_MINIGAME: minigame_top(); break;
    default: map_draw(A.scr == SCR_HOME || A.scr == SCR_FARM, -1); break;
    }
}

static void screen_bottom(void) {
    switch (A.scr) {
    case SCR_HOME: home_bottom(); break;
    case SCR_FARM: farm_bottom(); break;
    case SCR_PLACE: place_bottom(); break;
    case SCR_PICK: pick_bottom(); break;
    case SCR_STORE: store_bottom(); break;
    case SCR_MARKET: market_bottom(); break;
    case SCR_ORDERS: orders_bottom(); break;
    case SCR_MAIL: mail_bottom(); break;
    case SCR_AGENCY: agency_bottom(); break;
    case SCR_BANK: bank_bottom(); break;
    case SCR_DIARY: diary_bottom(); break;
    case SCR_GAZETTE: gazette_bottom(); break;
    case SCR_AWAY: away_bottom(); break;
    case SCR_MINIGAME: minigame_bottom(); break;
    default: break;
    }
}

static void error_screen(void) {
    C2D_TargetClear(g_top, COL_WOOD);
    C2D_SceneBegin(g_top);
    ui_wood_bg();
    ui_paper(30, 50, TOP_W - 60, 140);
    draw_text(TOP_W / 2, 60, 14, COL_BERRY, ALIGN_CENTER, 0, T("app.title"));
    ui_text_wrap(46, 86, TOP_W - 92, 12, COL_INK, A.error[0] ? A.error : T("err.data"));
    C2D_TargetClear(g_bot, COL_WOOD);
    C2D_SceneBegin(g_bot);
    ui_wood_bg();
    draw_text(BOT_W / 2, SCR_H / 2 - 8, 12, COL_PAPER, ALIGN_CENTER, BOT_W - 20, T("err.exit"));
}

int main(void) {
    romfsInit();
    cfguInit();
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2);
    C2D_Prepare();
    g_top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    g_top_r = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    g_bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    if (!draw_init()) svcBreak(USERBREAK_PANIC);
    pixart_init(); // senza l'atlante restano i disegni semplici
    osSetSpeedupEnable(true);

    // Lingua: quella scelta nelle opzioni, o italiano se il 3DS e' in italiano e
    // inglese altrimenti.
    probe_profile prof;
    probe_profile_read(&prof);
    A.sys_lang = prof.lang_ok && prof.language == CFG_LANGUAGE_IT ? LANG_IT : LANG_EN;
    options_load();
    lang_load(A.opt_lang < 0 ? A.sys_lang : (fd_lang)A.opt_lang);
    // Audio: senza sdmc:/3ds/dspfirm.cdc l'app resta muta.
    if (audio_init()) {
        audio_set(A.opt_music, A.opt_sfx);
        audio_music(true);
    }
    frame_message(T("app.loading"));

    A.data_ok = gamedata_load(&A.gd, "romfs:/data/unbound") && farmdata_load(&A.fd, "romfs:/data/fattoria", &A.gd);
    if (!A.data_ok) {
        snprintf(A.error, sizeof(A.error), "%s %s", T("err.data"), A.fd.error);
    } else {
        pixart_bind(&A.fd);
        open_rom();
        mkdirs();
        load_sd_cfg();
        recover();
        load_farm(&prof);
        build_pool();
    }
    if (A.farm_ok) {
        // Il luogo iniziale del cursore: il primo posseduto.
        for (unsigned p = 0; p < A.f.place_count; p++)
            if (A.f.places[p].owned) {
                A.place = (int)p;
                break;
            }
        find_trainer();
        tick(true);
        if (A.dirty) app_save_now();
    }
    aptHook(&g_hook, on_apt, NULL);

    while (aptMainLoop()) {
        ui_input_scan();
        bool ok = A.farm_ok && !A.read_only;
        if (!ok && (IN.down & KEY_START)) break;
        if (ok) {
            tick(false);
            place_info_tick();
            if (ui_modal_active()) ui_modal_input();
            else if (quick_active()) quick_input();
            else if (IN.down & KEY_START) options_open();
            else screen_input();
            if (A.quit) break;
        }

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        draw_frame_begin();
        if (!ok) {
            error_screen();
        } else {
            // 3D leggero solo sulla mappa: gli oggetti sollevati si spostano in senso
            // opposto per i due occhi; con il cursore a zero tutto resta piatto.
            float slider = osGet3DSliderState();
            bool stereo = slider > 0.01f && (A.scr == SCR_HOME || A.scr == SCR_FARM) && !ui_modal_active();
            gfxSet3D(stereo);
            float d = stereo ? slider * 3.0f : 0;
            C2D_TargetClear(g_top, COL_GRASS);
            C2D_SceneBegin(g_top);
            map_set_eye(d, true);
            screen_top();
            ui_toast_draw();
            if (stereo) {
                C2D_TargetClear(g_top_r, COL_GRASS);
                C2D_SceneBegin(g_top_r);
                map_set_eye(-d, false);
                screen_top();
                ui_toast_draw();
            }
            map_set_eye(0, true);
            C2D_TargetClear(g_bot, COL_WOOD);
            C2D_SceneBegin(g_bot);
            screen_bottom();
            if (quick_active()) quick_draw();
            ui_modal_draw();
        }
        C3D_FrameEnd(0);
    }

    bank_leave();
    if (A.scr == SCR_MINIGAME) minigame_leave();
    app_save_now();
    if (A.farm_ok && !A.read_only) news_on_exit();
    aptUnhook(&g_hook);
    if (A.pool_ok) roster_pool_free(&A.pool);
    free(A.bst);
    if (A.farm_ok) farm_free(&A.f);
    if (A.has_rom) {
        draw_set_rom(NULL);
        farmrom_free(&A.fr);
        gbarom_close(&A.rom);
    }
    if (A.data_ok) farmdata_free(&A.fd);
    gamedata_free(&A.gd);
    lang_free();
    audio_exit();
    pixart_exit();
    draw_exit();
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    cfguExit();
    romfsExit();
    return 0;
}
