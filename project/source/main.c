// Pokefattoria - prototipo della fase 1 (vedi ROADMAP.md, "Fasi").
//
// Prova sul 3DS i rischi tecnici del progetto prima di scrivere il gioco:
//   - profilo del 3DS (nome, compleanno, lingua) con cfg:u;
//   - accelerometro, per "Scuoti l'albero";
//   - microfono, per "Soffia sul mulino" e "Spegni l'incendio";
//   - notifiche del menu HOME con news:s, da .cia con Luma3DS;
//   - lettura, solo in lettura, di banca.pkb e delle Monete di gioco.
//
// Nulla viene scritto: ne' la banca, ne' le Monete, ne' altri file sulla SD.
//
// Comandi:
//   X       invia una notifica di prova al menu HOME
//   A       (tenuto) riempie il mulino come il soffio, per chi non puo' soffiare
//   Y       azzera i due misuratori
//   START   esci
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "bank.h"
#include "draw.h"
#include "library.h"
#include "playcoins.h"
#include "probe.h"

#define TOP_W 400
#define BOT_W 320
#define SCR_H 240

// Legno e carta: palette provvisoria, la grafica vera arriva nella fase 8.
#define COL_WOOD    C2D_Color32(0x6e, 0x47, 0x26, 0xff)
#define COL_WOOD2   C2D_Color32(0x9a, 0x6a, 0x3f, 0xff)
#define COL_PAPER   C2D_Color32(0xff, 0xf8, 0xec, 0xff)
#define COL_INK     C2D_Color32(0x2b, 0x21, 0x18, 0xff)
#define COL_INK2    C2D_Color32(0x6b, 0x5a, 0x4a, 0xff)
#define COL_LEAF    C2D_Color32(0x3f, 0xae, 0x5a, 0xff)
#define COL_BERRY   C2D_Color32(0xe2, 0x45, 0x6a, 0xff)
#define COL_SUN     C2D_Color32(0xf2, 0xb7, 0x05, 0xff)
#define COL_TRACK   C2D_Color32(0xe8, 0xdc, 0xc6, 0xff)

typedef enum { ST_OK, ST_WARN, ST_FAIL } status_t;

static struct {
    probe_profile prof;
    probe_accel accel;
    probe_mic mic;
    probe_news news;
    bool is_cia;

    status_t bank_st;
    char bank_msg[96];
    status_t coins_st;
    char coins_msg[96];

    float tree;  // "Scuoti l'albero", 0..1
    float mill;  // "Soffia sul mulino", 0..1
    char toast[120];
    u64 toast_until;
} P;

static const char *const LANG_NAMES[] = {"giapponese", "inglese", "francese", "tedesco", "italiano", "spagnolo",
                                         "cinese semplificato", "coreano", "olandese", "portoghese", "russo",
                                         "cinese tradizionale"};

static void toast(const char *msg) {
    snprintf(P.toast, sizeof(P.toast), "%s", msg);
    P.toast_until = osGetTime() + 3500;
}

static bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

// Banca della Pokebanca, solo in lettura: stesso controllo che fara' la fattoria
// prima di ogni scambio (journal in corso, firma, versione e CRC).
static void check_bank(void) {
    if (file_exists(JOURNAL_PATH) || file_exists(SHOP_JOURNAL_PATH)) {
        P.bank_st = ST_WARN;
        snprintf(P.bank_msg, sizeof(P.bank_msg), "Pokébanca a metà di un'operazione: aprila prima");
        return;
    }
    bank b;
    memset(&b, 0, sizeof(b));
    bank_status bs = bank_load(&b, BANK_PATH);
    switch (bs) {
    case BANK_OK:
        P.bank_st = ST_OK;
        snprintf(P.bank_msg, sizeof(P.bank_msg), "%u box, %u Pokémon", b.box_count, bank_total(&b));
        break;
    case BANK_NEW:
        P.bank_st = ST_WARN;
        snprintf(P.bank_msg, sizeof(P.bank_msg), "banca.pkb assente: solo Pokémon interni");
        break;
    case BANK_ERR_CORRUPT:
        P.bank_st = ST_FAIL;
        snprintf(P.bank_msg, sizeof(P.bank_msg), "banca.pkb danneggiata: non si tocca");
        break;
    default:
        P.bank_st = ST_FAIL;
        snprintf(P.bank_msg, sizeof(P.bank_msg), "banca.pkb non leggibile");
        break;
    }
    bank_free(&b);
}

static void check_coins(void) {
    wallet w;
    uint16_t coins = 0;
    if (playcoins_open(&w) && wallet_read(&w, &coins)) {
        P.coins_st = ST_OK;
        snprintf(P.coins_msg, sizeof(P.coins_msg), "%u Monete di gioco", coins);
    } else {
        P.coins_st = ST_FAIL;
        snprintf(P.coins_msg, sizeof(P.coins_msg), "gamecoin.dat non accessibile");
    }
    playcoins_close();
}

static void send_test_notification(void) {
    char msg[256];
    if (P.prof.ok)
        snprintf(msg, sizeof(msg),
                 "Ciao %s! Questa è una notifica di prova della Pokéfattoria.\n"
                 "Più avanti qui leggerai quando i depositi saranno pieni.",
                 P.prof.name);
    else
        snprintf(msg, sizeof(msg), "Questa è una notifica di prova della Pokéfattoria.");
    if (probe_news_send(&P.news, "Pokéfattoria", msg)) toast("Notifica inviata: guarda nel menu HOME");
    else {
        char t[80];
        snprintf(t, sizeof(t), "Notifica rifiutata (0x%08lX)", (unsigned long)P.news.rc_last);
        toast(t);
    }
}

// --- Disegno --------------------------------------------------------------------

static u32 status_color(status_t s) {
    return s == ST_OK ? COL_LEAF : s == ST_WARN ? COL_SUN : COL_BERRY;
}

static void row(float y, status_t st, const char *label, const char *value) {
    draw_rrect(14, y + 4, 10, 10, 5, status_color(st));
    draw_text(32, y, 12, COL_INK, ALIGN_LEFT, 0, label);
    draw_text(150, y, 12, COL_INK2, ALIGN_LEFT, 236, value);
}

static void gauge(float x, float y, float w, const char *label, float v, u32 color) {
    draw_text(x, y, 12, COL_INK, ALIGN_LEFT, 0, label);
    draw_rrect(x, y + 18, w, 14, 7, COL_TRACK);
    if (v > 0.02f) draw_rrect(x, y + 18, w * (v > 1 ? 1 : v), 14, 7, color);
}

static void render_top(C3D_RenderTarget *t) {
    C2D_TargetClear(t, COL_WOOD);
    C2D_SceneBegin(t);
    draw_gradient_v(0, 0, TOP_W, 26, COL_WOOD2, COL_WOOD);
    draw_text(TOP_W / 2, 5, 14, COL_PAPER, ALIGN_CENTER, 0, "Pokéfattoria · prototipo fase 1");
    draw_panel(6, 32, TOP_W - 12, SCR_H - 38, 10, COL_PAPER, COL_WOOD2, 2);

    char buf[96];
    float y = 42;
    // Profilo
    if (P.prof.ok) snprintf(buf, sizeof(buf), "%s", P.prof.name);
    else snprintf(buf, sizeof(buf), "non leggibile (0x%08lX)", (unsigned long)P.prof.rc);
    row(y, P.prof.ok ? ST_OK : ST_FAIL, "Nome del 3DS", buf);
    y += 20;
    if (P.prof.birthday_ok) snprintf(buf, sizeof(buf), "%u/%u", P.prof.day, P.prof.month);
    else snprintf(buf, sizeof(buf), "non impostato: si userà la fondazione");
    row(y, P.prof.birthday_ok ? ST_OK : ST_WARN, "Compleanno", buf);
    y += 20;
    if (P.prof.lang_ok && P.prof.language < sizeof(LANG_NAMES) / sizeof(LANG_NAMES[0]))
        snprintf(buf, sizeof(buf), "%s → testi in %s", LANG_NAMES[P.prof.language],
                 P.prof.language == CFG_LANGUAGE_IT ? "italiano" : "inglese");
    else snprintf(buf, sizeof(buf), "non leggibile");
    row(y, P.prof.lang_ok ? ST_OK : ST_FAIL, "Lingua", buf);
    y += 20;

    // Servizi
    if (P.news.on)
        snprintf(buf, sizeof(buf), "%d inviate, %lu nel sistema%s", P.news.sent, (unsigned long)P.news.total,
                 P.news.rc_last ? " · ultimo errore" : "");
    else snprintf(buf, sizeof(buf), "servizio non disponibile (0x%08lX)", (unsigned long)P.news.rc_init);
    row(y, !P.news.on ? ST_FAIL : P.news.rc_last ? ST_WARN : P.news.sent ? ST_OK : ST_WARN, "Notifiche", buf);
    y += 20;
    if (P.accel.on) snprintf(buf, sizeof(buf), "x %d · y %d · z %d", P.accel.last.x, P.accel.last.y, P.accel.last.z);
    else snprintf(buf, sizeof(buf), "non attivo (0x%08lX)", (unsigned long)P.accel.rc);
    row(y, P.accel.on ? ST_OK : ST_FAIL, "Accelerometro", buf);
    y += 20;
    if (P.mic.on) snprintf(buf, sizeof(buf), "volume %d%%", (int)(P.mic.level * 100));
    else snprintf(buf, sizeof(buf), "non attivo (0x%08lX)", (unsigned long)P.mic.rc);
    row(y, P.mic.on ? ST_OK : ST_FAIL, "Microfono", buf);
    y += 20;

    // Collegamenti
    row(y, P.bank_st, "Pokébanca", P.bank_msg);
    y += 20;
    row(y, P.coins_st, "Monete di gioco", P.coins_msg);
    y += 20;
    row(y, P.is_cia ? ST_OK : ST_WARN, "Avvio", P.is_cia ? "da .cia" : "da .3dsx: le notifiche vanno provate dal .cia");

    if (P.toast[0] && osGetTime() < P.toast_until) {
        draw_rrect(20, SCR_H - 30, TOP_W - 40, 22, 11, COL_INK);
        draw_text(TOP_W / 2, SCR_H - 27, 12, COL_PAPER, ALIGN_CENTER, TOP_W - 60, P.toast);
    }
}

static void render_bottom(C3D_RenderTarget *t) {
    C2D_TargetClear(t, COL_WOOD);
    C2D_SceneBegin(t);
    draw_panel(6, 6, BOT_W - 12, SCR_H - 12, 10, COL_PAPER, COL_WOOD2, 2);

    gauge(18, 16, BOT_W - 36, "Scuoti l'albero: scuoti il 3DS", P.tree, COL_BERRY);
    gauge(18, 60, BOT_W - 36, "Soffia sul mulino: soffia o tieni " GLYPH_A, P.mill, COL_LEAF);
    char buf[48];
    snprintf(buf, sizeof(buf), "Scuotimento %d%%", (int)(P.accel.shake * 100));
    draw_text(18, 98, 11, COL_INK2, ALIGN_LEFT, 0, buf);
    snprintf(buf, sizeof(buf), "Soffio %d%%", (int)(P.mic.level * 100));
    draw_text(BOT_W - 18, 98, 11, COL_INK2, ALIGN_RIGHT, 0, buf);

    // Pulsante della notifica, anche col pennino.
    draw_panel(40, 128, BOT_W - 80, 40, 10, COL_WOOD2, COL_WOOD, 2);
    draw_text(BOT_W / 2, 139, 14, COL_PAPER, ALIGN_CENTER, 0, GLYPH_X " Invia una notifica di prova");

    draw_text(BOT_W / 2, 186, 11, COL_INK2, ALIGN_CENTER, 280, GLYPH_Y " azzera i misuratori · START esci");
    draw_text(BOT_W / 2, 204, 11, COL_INK2, ALIGN_CENTER, 280, "Nessun file viene modificato.");
}

int main(void) {
    romfsInit();
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    if (!draw_init()) svcBreak(USERBREAK_PANIC);

    P.is_cia = !envIsHomebrew();
    probe_profile_read(&P.prof);
    probe_accel_start(&P.accel);
    probe_mic_start(&P.mic);
    probe_news_start(&P.news);
    check_bank();
    check_coins();

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        if (down & KEY_START) break;

        probe_accel_update(&P.accel);
        probe_mic_update(&P.mic);

        // I misuratori si riempiono con l'impegno e calano piano se ci si ferma.
        P.tree += P.accel.shake > 0.15f ? P.accel.shake * 0.02f : -0.002f;
        float blow = (held & KEY_A) ? 0.5f : P.mic.level;
        P.mill += blow > 0.25f ? blow * 0.015f : -0.002f;
        if (P.tree < 0) P.tree = 0;
        if (P.tree > 1) P.tree = 1;
        if (P.mill < 0) P.mill = 0;
        if (P.mill > 1) P.mill = 1;
        if (down & KEY_Y) P.tree = P.mill = 0;

        bool tap_button = false;
        if (down & KEY_TOUCH) {
            touchPosition tp;
            hidTouchRead(&tp);
            tap_button = tp.px >= 40 && tp.px < BOT_W - 40 && tp.py >= 128 && tp.py < 168;
        }
        if ((down & KEY_X) || tap_button) send_test_notification();

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        draw_frame_begin();
        render_top(top);
        render_bottom(bot);
        C3D_FrameEnd(0);
    }

    probe_news_stop(&P.news);
    probe_mic_stop(&P.mic);
    probe_accel_stop(&P.accel);
    draw_exit();
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    romfsExit();
    return 0;
}
