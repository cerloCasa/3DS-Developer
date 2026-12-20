// scr_minigame.c - i sei minigiochi sulla console (fase 8, blocco 5).
//
// Il premio lo decide core/minigame.c con un punteggio da 0 a 1; qui c'e' solo il
// gioco. Sono sempre facoltativi e ognuno si gioca una volta al giorno:
//   Scuoti l'albero   accelerometro (o tocchi sull'albero)
//   Mungitura         pennino: tirate verso il basso a ritmo, non troppo veloci
//   Tosatura          pennino: si passa sulla lana lungo il contorno
//   Pesca             lancio col pennino, poi si tira appena abbocca
//   Soffia sul mulino microfono (o A tenuto)
//   Spegni l'incendio microfono (o A tenuto), prima che finisca il tempo
// Uscire con B durante il gioco non conta come partita.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "lang.h"
#include "minigame.h"
#include "pixart.h"
#include "probe.h"

enum { PH_INTRO, PH_PLAY, PH_RESULT };
enum { FISH_CAST, FISH_WAIT, FISH_BITE, FISH_DONE };

#define SHEAR_TUFTS 24
#define FISH_ROUNDS 3
#define BLOW_LEVEL 0.22f

static struct {
    int kind, place, back;
    int phase;
    u64 t0, last;
    float t, dur;           // secondi passati e durata
    float score;
    bool blowing;
    probe_accel acc;
    probe_mic mic;
    mg_result result;
    mg_reward rew;
    // Scuoti
    float energy, sway;
    // Mungitura
    bool stroke_on;
    int stroke_y0;
    float last_stroke;
    int good, bad;
    // Tosatura
    bool cut[SHEAR_TUFTS];
    int cut_n;
    // Pesca
    int fish_state, round;
    float fish_at, fish_round[FISH_ROUNDS];
    int cast_y0;
    char fish_msg[48];
    // Mulino e incendio
    float blow_time, flame, angle;
} G;

static const float DURATION[MG_COUNT] = {8, 12, 12, 40, 10, 8};
static const char *const KEYS[MG_COUNT] = {"mg.0", "mg.1", "mg.2", "mg.3", "mg.4", "mg.5"};

static float frand(void) { return (float)rand() / (float)RAND_MAX; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// --- Apertura e scelta -------------------------------------------------------------------------

void minigame_open(int kind, int place) {
    memset(&G, 0, sizeof(G));
    G.kind = kind;
    G.place = kind == MG_FIRE ? place : minigame_place(&A.fd, (minigame_kind)kind);
    G.back = A.scr == SCR_MINIGAME ? SCR_HOME : A.scr;
    G.phase = PH_INTRO;
    G.flame = 1;
    app_go(SCR_MINIGAME);
}

static int g_menu_kinds[MG_COUNT];
static int g_menu_place;

static void menu_done(int choice, void *ctx) {
    (void)ctx;
    if (choice < 0 || choice >= MG_COUNT) return;
    minigame_open(g_menu_kinds[choice], g_menu_place);
}

static void toast_result(mg_result r) {
    char key[12];
    snprintf(key, sizeof(key), "mgr.%d", (int)r);
    ui_toast("%s", T(key));
}

// Minigiochi del luogo p (Pascolo: due). true se ce n'e' almeno uno.
bool minigame_for_place(int p, bool open) {
    unsigned n = 0;
    bool en[MG_COUNT];
    const char *items[MG_COUNT];
    for (int k = 0; k < MG_COUNT; k++) {
        bool here = k == MG_FIRE ? A.fd.places[p].kind == PLACE_LAB && A.f.places[p].broken
                                 : minigame_place(&A.fd, (minigame_kind)k) == p;
        if (!here) continue;
        if (k == MG_SHEAR && A.f.places[p].level < 3) continue;
        g_menu_kinds[n] = k;
        en[n] = minigame_can_play(&A.f, &A.fd, (minigame_kind)k, p, A.f.last_seen) == MG_OK;
        items[n] = T(KEYS[k]);
        n++;
    }
    if (!n || !open) return n > 0;
    g_menu_place = p;
    if (n == 1) {
        mg_result r = minigame_can_play(&A.f, &A.fd, (minigame_kind)g_menu_kinds[0], p, A.f.last_seen);
        if (r == MG_OK) minigame_open(g_menu_kinds[0], p);
        else toast_result(r);
        return true;
    }
    ui_menu(T("mg.title"), items, n, en, menu_done, NULL);
    return true;
}

// --- Gioco -------------------------------------------------------------------------------------

static void start_play(void) {
    mg_result r = minigame_can_play(&A.f, &A.fd, (minigame_kind)G.kind, G.place, A.f.last_seen);
    if (r != MG_OK) {
        toast_result(r);
        return;
    }
    G.phase = PH_PLAY;
    G.t0 = G.last = osGetTime();
    G.t = 0;
    G.dur = DURATION[G.kind];
    G.last_stroke = -10;
    G.fish_state = FISH_CAST;
    if (G.kind == MG_SHAKE) probe_accel_start(&G.acc);
    if (G.kind == MG_BLOW || G.kind == MG_FIRE) probe_mic_start(&G.mic);
}

static void stop_sensors(void) {
    if (G.acc.on) probe_accel_stop(&G.acc);
    if (G.mic.on || G.mic.buf) probe_mic_stop(&G.mic);
}

static void finish(void) {
    stop_sensors();
    switch (G.kind) {
    case MG_SHAKE: G.score = G.energy / 4.0f; break;
    case MG_MILK: G.score = ((float)G.good - (float)G.bad * 0.5f) / 10.0f; break;
    case MG_SHEAR: G.score = (float)G.cut_n / SHEAR_TUFTS; break;
    case MG_FISH: {
        float s = 0;
        for (int k = 0; k < FISH_ROUNDS; k++) s += G.fish_round[k];
        G.score = s / FISH_ROUNDS;
        break;
    }
    case MG_BLOW: G.score = G.blow_time / 6.0f; break;
    default: G.score = 1 - G.flame; break;
    }
    G.score = clamp01(G.score);
    G.result = minigame_play(&A.f, &A.fd, (minigame_kind)G.kind, G.place, G.score, A.f.last_seen, &G.rew);
    if (G.result == MG_OK) app_changed(true);
    G.phase = PH_RESULT;
}

static void play_shake(float dt) {
    probe_accel_update(&G.acc);
    float s = G.acc.on ? G.acc.shake : 0;
    G.energy += s * dt;
    if (IN.tdown && IN.tx > 80 && IN.tx < 240 && IN.ty > 50) { // un tocco sull'albero: ~27 tocchi = pieno
        G.energy += 0.15f;
        s += 0.8f;
    }
    G.sway = G.sway * 0.85f + s * 0.15f;
}

static void stroke_end(float t) {
    float gap = t - G.last_stroke;
    if (gap < 0.45f) G.bad++;
    else G.good++;
    G.last_stroke = t;
}

static void play_milk(void) {
    if (IN.tdown) {
        G.stroke_on = true;
        G.stroke_y0 = IN.ty;
    }
    if (G.stroke_on && IN.theld && IN.ty - G.stroke_y0 >= 40) {
        G.stroke_on = false;
        stroke_end(G.t);
    }
    if (IN.tup) G.stroke_on = false;
    if (IN.down & (KEY_A | KEY_DOWN)) stroke_end(G.t);
}

static void tuft_pos(int k, float *x, float *y) {
    float a = (float)k / SHEAR_TUFTS * 6.2832f;
    *x = BOT_W / 2 + cosf(a) * 110;
    *y = 128 + sinf(a) * 70;
}

static void play_shear(void) {
    if (!IN.theld) return;
    for (int k = 0; k < SHEAR_TUFTS; k++) {
        if (G.cut[k]) continue;
        float x, y;
        tuft_pos(k, &x, &y);
        float dx = IN.tx - x, dy = IN.ty - y;
        if (dx * dx + dy * dy < 16 * 16) {
            G.cut[k] = true;
            G.cut_n++;
        }
    }
    if (G.cut_n == SHEAR_TUFTS) G.t = G.dur;
}

static void fish_next(float s, const char *msg) {
    G.fish_round[G.round] = s;
    snprintf(G.fish_msg, sizeof(G.fish_msg), "%s", T(msg));
    if (++G.round >= FISH_ROUNDS) G.t = G.dur;
    G.fish_state = FISH_CAST;
}

static void play_fish(void) {
    bool pull = (IN.down & KEY_A) || IN.tdown;
    switch (G.fish_state) {
    case FISH_CAST:
        // Lancio: si trascina verso l'alto e si lascia (o A).
        if (IN.tdown) G.cast_y0 = IN.ty;
        if ((IN.tup && G.cast_y0 - IN.ty > 30) || (IN.down & KEY_A)) {
            G.fish_state = FISH_WAIT;
            G.fish_at = G.t + 1.5f + frand() * 2.5f;
            G.fish_msg[0] = 0;
        }
        break;
    case FISH_WAIT:
        if (pull) fish_next(0, "mg.fish_early");
        else if (G.t >= G.fish_at) G.fish_state = FISH_BITE;
        break;
    case FISH_BITE: {
        float rt = G.t - G.fish_at;
        if (rt > 0.8f) fish_next(0, "mg.fish_missed");
        else if (pull) fish_next(clamp01(1.15f - rt), rt < 0.35f ? "mg.fish_great" : "mg.fish_ok");
        break;
    }
    default: break;
    }
}

static void play_blow(float dt) {
    probe_mic_update(&G.mic);
    G.blowing = (G.mic.on && G.mic.level > BLOW_LEVEL) || (IN.held & KEY_A);
    if (G.kind == MG_BLOW) {
        if (G.blowing) G.blow_time += dt;
        G.angle += dt * (G.blowing ? 9.0f : 1.0f);
    } else {
        G.flame += G.blowing ? -dt * 0.22f : dt * 0.04f;
        if (G.flame > 1) G.flame = 1;
        if (G.flame <= 0) {
            G.flame = 0;
            G.t = G.dur;
        }
    }
}

void minigame_input(void) {
    if (G.phase == PH_INTRO) {
        if (IN.down & KEY_B) app_go(G.back);
        else if (IN.down & KEY_A) start_play();
        return;
    }
    if (G.phase == PH_RESULT) {
        if (IN.down & (KEY_A | KEY_B)) app_go(G.back);
        return;
    }
    if (IN.down & KEY_B) {
        stop_sensors();
        ui_toast("%s", T("mg.aborted"));
        app_go(G.back);
        return;
    }
    u64 now = osGetTime();
    float dt = (float)(now - G.last) / 1000.0f;
    if (dt > 0.1f) dt = 0.1f;
    G.last = now;
    G.t += dt;
    switch (G.kind) {
    case MG_SHAKE: play_shake(dt); break;
    case MG_MILK: play_milk(); break;
    case MG_SHEAR: play_shear(); break;
    case MG_FISH: play_fish(); break;
    default: play_blow(dt); break;
    }
    if (G.t >= G.dur) finish();
}

// --- Disegno: schermo superiore ------------------------------------------------------------------

static void draw_tree(float cx, float base, float sway) {
    float lean = sinf(G.t * 14) * sway * 10;
    draw_rect(cx - 6, base - 60, 12, 60, COL_WOOD);
    C2D_DrawCircleSolid(cx + lean, base - 92, 0, 46, COL_LEAF2);
    C2D_DrawCircleSolid(cx - 24 + lean, base - 80, 0, 30, COL_LEAF);
    C2D_DrawCircleSolid(cx + 26 + lean, base - 84, 0, 28, COL_LEAF);
    int res = fd_res_find(&A.fd, "ghicocche");
    // Frutti: quelli sull'albero calano man mano che il punteggio sale.
    int fallen = (int)(clamp01(G.energy / 4.0f) * 10);
    for (int k = 0; k < 10; k++) {
        float fx = cx - 40 + (k * 37) % 84 + lean, fy = base - 120 + (k * 23) % 56;
        if (k < fallen) {
            fx = cx - 60 + k * 13;
            fy = base - 10;
        }
        if (!pixart_res(res, fx, fy, 16)) C2D_DrawCircleSolid(fx + 8, fy + 8, 0, 6, COL_SUN);
    }
}

static void draw_windmill(float cx, float cy) {
    draw_rect(cx - 5, cy, 10, 100, COL_PAPER2);
    for (int k = 0; k < 4; k++) {
        float a = G.angle + k * 1.5708f;
        float x1 = cx + cosf(a) * 70, y1 = cy + sinf(a) * 70;
        float x2 = cx + cosf(a + 0.25f) * 62, y2 = cy + sinf(a + 0.25f) * 62;
        C2D_DrawTriangle(cx, cy, COL_PAPER, x1, y1, COL_PAPER, x2, y2, COL_PAPER2, 0);
    }
    C2D_DrawCircleSolid(cx, cy, 0, 6, COL_WOOD);
}

static void draw_fire(float cx, float base) {
    pixart_place(G.place, cx - 48, base - 96, 96);
    float s = G.flame;
    for (int k = 0; k < 5; k++) {
        float fx = cx - 40 + k * 20, h = (30 + 20 * sinf(G.t * 9 + k)) * s + 4 * s;
        C2D_DrawTriangle(fx - 12 * s, base - 40, COL_BERRY, fx + 12 * s, base - 40, COL_BERRY, fx, base - 40 - h * 1.6f,
                         COL_SUN, 0);
    }
}

static void draw_lake(void) {
    draw_rect(0, 90, TOP_W, SCR_H - 90, COL_WATER);
    draw_rect(0, 86, TOP_W, 6, COL_PATH);
    if (G.fish_state == FISH_WAIT || G.fish_state == FISH_BITE) {
        float bob = G.fish_state == FISH_BITE ? sinf(G.t * 40) * 4 : sinf(G.t * 3) * 1.5f;
        C2D_DrawLine(60, 30, COL_INK, 220, 150 + bob, COL_INK, 1, 0);
        C2D_DrawCircleSolid(220, 150 + bob, 0, 6, COL_BERRY);
        C2D_DrawCircleSolid(220, 146 + bob, 0, 4, COL_PAPER);
        if (G.fish_state == FISH_BITE) draw_text(220, 100, 30, COL_BERRY, ALIGN_CENTER, 0, "!");
    }
    char buf[48];
    snprintf(buf, sizeof(buf), T("mg.round"), G.round < FISH_ROUNDS ? G.round + 1 : FISH_ROUNDS, FISH_ROUNDS);
    draw_text(TOP_W - 14, 34, 12, COL_INK, ALIGN_RIGHT, 0, buf);
    if (G.fish_msg[0]) draw_text(TOP_W / 2, 50, 14, COL_INK, ALIGN_CENTER, 0, G.fish_msg);
}

static void draw_pail(float x, float y, float level) {
    draw_panel(x, y, 90, 80, 8, COL_TRACK, COL_WOOD, 2);
    float h = 70 * clamp01(level);
    draw_rect(x + 6, y + 74 - h, 78, h, COL_PAPER);
}

void minigame_top(void) {
    ui_wood_bg();
    draw_rect(0, 0, TOP_W, SCR_H, COL_SKY);
    draw_rect(0, SCR_H - 40, TOP_W, 40, COL_GRASS2);
    draw_text(TOP_W / 2, 6, 16, COL_INK, ALIGN_CENTER, 0, T(KEYS[G.kind]));
    if (G.phase == PH_PLAY) {
        float left = G.dur - G.t;
        if (G.kind != MG_FISH) ui_bar(20, 28, TOP_W - 40, 6, left / G.dur, left < 3 ? COL_BERRY : COL_SUN);
    }
    switch (G.kind) {
    case MG_SHAKE: draw_tree(TOP_W / 2, SCR_H - 30, G.sway); break;
    case MG_MILK: draw_pail(TOP_W / 2 - 45, SCR_H - 110, (float)G.good / 10.0f); break;
    case MG_SHEAR: {
        int res = fd_res_find(&A.fd, "lana");
        for (int k = 0; k < G.cut_n; k++) pixart_res(res, 40 + (k % 12) * 27, SCR_H - 90 + (k / 12) * 26, 24);
        break;
    }
    case MG_FISH: draw_lake(); break;
    case MG_BLOW: draw_windmill(TOP_W / 2, 90); break;
    default: draw_fire(TOP_W / 2, SCR_H - 30); break;
    }
    if (G.phase == PH_RESULT) {
        ui_paper(60, 70, TOP_W - 120, 90);
        char buf[64];
        snprintf(buf, sizeof(buf), T("mg.score"), (int)(G.score * 100 + 0.5f));
        draw_text(TOP_W / 2, 84, 16, COL_INK, ALIGN_CENTER, 0, buf);
        ui_stars(TOP_W / 2 - 20, 112, G.score >= 0.9f ? 3 : G.score >= 0.6f ? 2 : G.score > 0.2f ? 1 : 0);
    }
}

// --- Disegno: schermo inferiore ------------------------------------------------------------------

static void reward_lines(const mg_reward *r, float y) {
    char buf[64];
    bool any = false;
    for (int k = 0; k < 2; k++) {
        if (r->res[k] < 0 || !r->qty[k]) continue;
        ui_res_icon(30, y, 18, &A.fd, r->res[k]);
        snprintf(buf, sizeof(buf), "%u %s", (unsigned)r->qty[k], res_name(r->res[k]));
        draw_text(54, y + 2, 12, COL_INK, ALIGN_LEFT, BOT_W - 80, buf);
        y += 22;
        any = true;
    }
    if (r->friendship) {
        snprintf(buf, sizeof(buf), T("mg.friendship"), r->friendship);
        draw_text(30, y + 2, 12, COL_INK, ALIGN_LEFT, 0, buf);
        y += 22;
        any = true;
    }
    if (r->repaired) {
        draw_text(30, y + 2, 12, COL_LEAF2, ALIGN_LEFT, 0, T("mg.repaired"));
        any = true;
    }
    if (!any) draw_text(30, y + 2, 12, COL_INK2, ALIGN_LEFT, 0, T("mg.nothing"));
}

static void bottom_play(void) {
    char buf[64];
    switch (G.kind) {
    case MG_SHAKE:
        ui_paper(80, 50, 160, 150);
        draw_text(BOT_W / 2, 110, 12, COL_INK2, ALIGN_CENTER, 140, T(G.acc.on ? "mg.shake_now" : "mg.shake_tap"));
        break;
    case MG_MILK:
        // Due "maniglie" da tirare verso il basso: nessuna figura, solo la presa.
        for (int k = 0; k < 2; k++) {
            float x = BOT_W / 2 - 50 + k * 70;
            bool pulled = G.stroke_on && IN.theld && fabsf(IN.tx - (x + 15)) < 40;
            draw_panel(x, 60 + (pulled ? IN.ty - G.stroke_y0 : 0) * 0.5f, 30, 70, 14, COL_BERRY, COL_INK, 2);
        }
        snprintf(buf, sizeof(buf), T("mg.milk_count"), G.good, G.bad);
        draw_text(BOT_W / 2, 190, 12, COL_PAPER, ALIGN_CENTER, 0, buf);
        if (G.t - G.last_stroke < 0.4f && G.bad) draw_text(BOT_W / 2, 210, 11, COL_SUN, ALIGN_CENTER, 0, T("mg.milk_slow"));
        break;
    case MG_SHEAR:
        C2D_DrawEllipseSolid(BOT_W / 2 - 100, 68, 0, 200, 120, COL_PAPER2);
        for (int k = 0; k < SHEAR_TUFTS; k++) {
            float x, y;
            tuft_pos(k, &x, &y);
            if (!G.cut[k]) C2D_DrawCircleSolid(x, y, 0, 12, COL_PAPER);
            else C2D_DrawCircleSolid(x, y, 0, 4, COL_PAPER2);
        }
        snprintf(buf, sizeof(buf), "%d/%d", G.cut_n, SHEAR_TUFTS);
        draw_text(BOT_W / 2, 120, 14, COL_INK, ALIGN_CENTER, 0, buf);
        break;
    case MG_FISH:
        ui_paper(20, 60, BOT_W - 40, 120);
        draw_text(BOT_W / 2, 100, 12, COL_INK, ALIGN_CENTER, BOT_W - 60,
                  T(G.fish_state == FISH_CAST ? "mg.fish_cast" : G.fish_state == FISH_WAIT ? "mg.fish_wait" : "mg.fish_pull"));
        break;
    default:
        ui_paper(20, 60, BOT_W - 40, 120);
        draw_text(BOT_W / 2, 84, 12, COL_INK, ALIGN_CENTER, BOT_W - 60, T(G.mic.on ? "mg.blow_now" : "mg.blow_a"));
        ui_bar(40, 120, BOT_W - 80, 10, G.mic.on ? G.mic.level : (G.blowing ? 1.0f : 0.0f), G.blowing ? COL_LEAF : COL_DISABLED);
        if (G.kind == MG_BLOW) ui_bar(40, 140, BOT_W - 80, 6, clamp01(G.blow_time / 6.0f), COL_SUN);
        else ui_bar(40, 140, BOT_W - 80, 6, G.flame, COL_BERRY);
        break;
    }
    draw_text(BOT_W / 2, SCR_H - 16, 10, COL_PAPER, ALIGN_CENTER, 0, T("mg.quit"));
}

void minigame_bottom(void) {
    ui_wood_bg();
    draw_status_bar();
    draw_section_title(T(KEYS[G.kind]));
    if (G.phase == PH_PLAY) {
        bottom_play();
        return;
    }
    ui_paper(8, BAR_H + 26, BOT_W - 16, 150);
    if (G.phase == PH_INTRO) {
        char key[16];
        snprintf(key, sizeof(key), "mgh.%d", G.kind);
        float h = ui_text_wrap(20, BAR_H + 34, BOT_W - 40, 11, COL_INK, T(key));
        draw_text(20, BAR_H + 42 + h, 11, COL_INK2, ALIGN_LEFT, 0, T("mg.best"));
        mg_reward best;
        minigame_reward(&A.f, &A.fd, (minigame_kind)G.kind, G.place, 1.0f, A.f.last_seen, &best);
        reward_lines(&best, BAR_H + 58 + h);
        if (ui_button_tap(BOT_W / 2 - 60, SCR_H - 36, 120, 28, T("mg.start"), true, true)) start_play();
        return;
    }
    if (G.result != MG_OK) {
        char key[12];
        snprintf(key, sizeof(key), "mgr.%d", (int)G.result);
        ui_text_wrap(20, BAR_H + 40, BOT_W - 40, 12, COL_BERRY, T(key));
    } else {
        draw_text(20, BAR_H + 34, 12, COL_INK, ALIGN_LEFT, 0, T("mg.got"));
        reward_lines(&G.rew, BAR_H + 56);
    }
    if (ui_button_tap(BOT_W / 2 - 60, SCR_H - 36, 120, 28, T("away.ok"), true, true)) app_go(G.back);
}

// Uscita dall'app durante il gioco: spegne microfono e accelerometro.
void minigame_leave(void) { stop_sensors(); }
