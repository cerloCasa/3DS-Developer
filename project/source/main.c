// Pokebanca - squadra, box del PC, banca su SD e negozio.
//
// Interfaccia fedele al prototipo approvato (prototype/ui-fase2.html).
//
// Comandi:
//   Croce        sposta la selezione        A   prendi / posa il Pokemon
//   X            cambia vista (fino al Negozio) B annulla la presa / torna ai salvataggi
//   Y            evoluzioni e mosse future  L/R box precedente/successivo
//   SELECT       cerca fra PC e banca (nome o specie, cromatici, IV perfetti)
// Il nome del box della banca si cambia toccandolo.
//   START        esci
// Col pennino: trascina un Pokemon dentro la stessa vista, oppure tocca due
// volte un Pokemon per prenderlo, cambia vista e tocca il posto di arrivo.
#include <3ds.h>
#include <citro2d.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "draw.h"
#include "library.h"
#include "playcoins.h"
#include "savefile.h"

#define TOP_W 400
#define BOT_W 320
#define SCR_H 240

// Dimensioni del testo (altezza di riga = px * 1.25). Sul 3DS sotto i 10 px
// il font di sistema non si legge: 12 px corrisponde alla scala 0.5.
#define T_XS 10
#define T_S 11
#define T_M 12
#define T_L 14
#define T_XL 17

#define BAR_H 24 // barra in alto, su entrambi gli schermi
#define TAB_H 28 // schede in basso

typedef enum { SCR_SAVES, SCR_BROWSER } screen_t;
// VIEW_SEARCH resta fuori dal giro delle schede: si apre con SELECT.
typedef enum { VIEW_PARTY, VIEW_BOX, VIEW_BANK, VIEW_SHOP, VIEW_COUNT, VIEW_SEARCH = VIEW_COUNT } view_t;

static library g_lib;
static gamedata g_gd;
static bool g_gd_ok;
static session g_ses;
static bank g_bank;
static bool g_bank_ok; // false = banca.pkb danneggiata: non si tocca
static C3D_RenderTarget *g_top, *g_bot;

typedef struct {
    bool on;
    view_t view;
    unsigned box, slot;
} held_t;

// Trascinamento col pennino: parte quando il pennino esce dalla cella toccata.
typedef struct {
    bool down, dragging;
    unsigned slot;
    int x, y, hover;
} drag_t;

static struct {
    screen_t screen;
    unsigned save_cur, save_scroll;
    view_t view;
    unsigned box, bbox, cur, page; // box = box del PC, bbox = box della banca
    held_t held;                   // Pokemon "in mano"
    drag_t drag;
    char toast[120];
    u64 toast_until;
} S;

static const char *const STAT_NAMES[6] = {"PS", "Att", "Dif", "Vel", "AtSp", "DfSp"};

// Definite col negozio (shop_ui.inc).
static void shop_enter(void);
static void draw_egg(float x, float y, float w, float h);
static void top_shop(void);
static void shop_session_open(void);
static void top_search(void);
static void search_session_close(void);

static void toast(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(S.toast, sizeof(S.toast), fmt, ap);
    va_end(ap);
    S.toast_until = osGetTime() + 2500;
}

// --- Segmenti di testo colorati (es. glifo bianco + etichetta grigia) ----

typedef struct {
    const char *s;
    u32 color;
} seg;

static float segs_width(float px, const seg *v, int n) {
    float w = 0;
    for (int i = 0; i < n; i++) w += draw_text_width(px, v[i].s);
    return w;
}

static float draw_segs(float x, float y, float px, int align, const seg *v, int n) {
    float w = segs_width(px, v, n);
    if (align == ALIGN_CENTER) x -= w / 2;
    else if (align == ALIGN_RIGHT) x -= w;
    for (int i = 0; i < n; i++) x += draw_text(x, y, px, v[i].color, ALIGN_LEFT, 0, v[i].s);
    return w;
}

// y del testo centrato verticalmente in una fascia [top, top+h].
static float vcenter(float top, float h, float px) { return top + (h - px * 1.25f) / 2; }

// --- Dati correnti -------------------------------------------------------

static emblem_id game_emblem(game_id g) {
    switch (g) {
    case GAME_UNBOUND: return EMBLEM_UNBOUND;
    case GAME_EMERALD: return EMBLEM_EMERALD;
    case GAME_FIRERED: return EMBLEM_FIRERED;
    default: return EMBLEM_GENERIC;
    }
}

static const char *box_name(unsigned b, char *buf, size_t size) {
    if (b == UNBOUND_PRESET_BOX) snprintf(buf, size, "Preset");
    else snprintf(buf, size, "Box %u", b + 1);
    return buf;
}

static unsigned cur_box(void) { return S.view == VIEW_BANK ? S.bbox : S.box; }

static const mon_view *mon_at(view_t view, unsigned box, unsigned slot) {
    const mon_view *v = NULL;
    if (view == VIEW_PARTY) v = slot < g_ses.party_count ? &g_ses.party[slot] : NULL;
    else if (view == VIEW_BOX) v = box < LIB_BOXES && slot < UNBOUND_BOX_SLOTS ? &g_ses.boxes[box][slot] : NULL;
    else {
        const mon_view *b = session_bank_box(&g_ses, box);
        v = b && slot < BANK_SLOTS ? &b[slot] : NULL;
    }
    return v && v->m.present ? v : NULL;
}

static const mon_view *current_mon(void) { return mon_at(S.view, cur_box(), S.cur); }

static const char *bank_box_name(unsigned b) {
    return g_ses.bank && b < g_ses.bank->box_count ? g_ses.bank->boxes[b].name : "Banca";
}

static const char *mon_name(const mon_view *v) { return v->m.is_egg ? "Uovo" : v->m.nickname; }

static void draw_types_row(float cx, float y, const uint8_t t[2], type_icon_size size, float gap) {
    static const float PX[3] = {18, 14, 11};
    float s = PX[size];
    bool two = t[0] != t[1];
    float x = two ? cx - s - gap / 2 : cx - s / 2;
    draw_type_icon(x, y, t[0], size);
    if (two) draw_type_icon(x + s + gap, y, t[1], size);
}

// --- Schermo superiore -----------------------------------------------------

static void top_bar(const char *right_label, const char *glyph, const char *glyph_label) {
    draw_rect(0, 0, TOP_W, BAR_H, COL_BAR);
    draw_rect(0, BAR_H - 1, TOP_W, 1, COL_LINE);
    const save_entry *e = g_ses.entry;
    draw_emblem(8, 4, game_emblem(e->game), 14);
    seg left[] = {{game_name(e->game), COL_TEXT}, {" · ", COL_MUTED}, {g_ses.trainer, COL_MUTED}};
    draw_segs(27, vcenter(0, BAR_H, T_S), T_S, ALIGN_LEFT, left, 3);
    if (glyph) {
        char tail[48];
        snprintf(tail, sizeof(tail), " %s", glyph_label);
        seg right[] = {{right_label, COL_MUTED}, {" · ", COL_MUTED}, {glyph, COL_TEXT}, {tail, COL_MUTED}};
        draw_segs(TOP_W - 8, vcenter(0, BAR_H, T_S), T_S, ALIGN_RIGHT, right, 4);
    } else {
        draw_text(TOP_W - 8, vcenter(0, BAR_H, T_S), T_S, COL_MUTED, ALIGN_RIGHT, 0, right_label);
    }
}

static void chip(float x, float y, const char *s, bool gold, int align) {
    float w = draw_text_width(T_XS, s) + 12;
    if (align == ALIGN_CENTER) x -= w / 2;
    draw_rrect(x, y, w, 16, 7, gold ? COL_CHIPG : COL_CHIP);
    draw_text(x + 6, vcenter(y, 16, T_XS), T_XS, gold ? COL_GOLD : COL_MUTED, ALIGN_LEFT, 0, s);
}

static void top_saves(void) {
    if (!g_lib.count) {
        draw_emblem(TOP_W / 2 - 48, 30, EMBLEM_GENERIC, 96);
        draw_text(TOP_W / 2, 140, T_XL, COL_TEXT, ALIGN_CENTER, 0, "Nessun salvataggio trovato");
        draw_text(TOP_W / 2, 168, T_M, COL_MUTED, ALIGN_CENTER, 384, "Metti i file .sav (con la ROM .gba accanto)");
        draw_text(TOP_W / 2, 186, T_M, COL_MUTED, ALIGN_CENTER, 384, "in sdmc:/pokedaisy/roms");
        return;
    }
    const save_entry *e = &g_lib.items[S.save_cur];
    float y = 14;
    draw_emblem(TOP_W / 2 - 48, y, game_emblem(e->game), 96);
    y += 100;
    draw_text(TOP_W / 2, y, T_XL, COL_TEXT, ALIGN_CENTER, 384, game_name(e->game));
    y += 25;
    draw_text(TOP_W / 2, y, T_S, COL_MUTED, ALIGN_CENTER, 384, e->file);
    y += 20;
    if (e->supported) {
        char a[40], b[24], c[24];
        snprintf(a, sizeof(a), "Allenatore %s", e->trainer);
        snprintf(b, sizeof(b), "%u in squadra", e->party_count);
        snprintf(c, sizeof(c), "%u nel PC", e->pc_count);
        float wa = draw_text_width(T_XS, a) + 12, wb = draw_text_width(T_XS, b) + 12, wc = draw_text_width(T_XS, c) + 12;
        float x = TOP_W / 2 - (wa + wb + wc + 12) / 2;
        chip(x, y, a, false, ALIGN_LEFT);
        chip(x + wa + 6, y, b, false, ALIGN_LEFT);
        chip(x + wa + wb + 12, y, c, false, ALIGN_LEFT);
        y += 22;
        if (!e->rom_ok)
            draw_text(TOP_W / 2, y, T_S, COL_GOLD, ALIGN_CENTER, 384,
                      e->rom_path[0] ? "ROM non riconosciuta: niente sprite né evoluzioni"
                                     : "ROM .gba non trovata accanto al salvataggio: niente sprite");
        y += 20;
        seg open[] = {{GLYPH_A, COL_TEXT}, {" Apri", COL_MUTED}};
        draw_segs(TOP_W / 2, y, T_L, ALIGN_CENTER, open, 2);
    } else {
        chip(TOP_W / 2, y, "Supporto previsto nella fase 7", true, ALIGN_CENTER);
        y += 24;
        draw_text(TOP_W / 2, y, T_M, COL_MUTED, ALIGN_CENTER, 0, "Non ancora supportato");
    }
}

#define FACT_H 17

static void facts_row(float x, float y, float w, const char *label, const char *value) {
    draw_text(x, y + 1, T_S, COL_MUTED, ALIGN_LEFT, 0, label);
    float lw = draw_text_width(T_S, label);
    draw_text(x + w, y + 1, T_S, COL_TEXT, ALIGN_RIGHT, w - lw - 6, value);
    draw_rect(x, y + FACT_H - 1, w, 1, COL_CELLBD);
}

#define MOVE_H 34

static void move_cell(float x, float y, float w, unsigned move) {
    const float h = MOVE_H;
    if (!move) {
        draw_panel(x, y, w, h, 4, COL_PANEL, COL_LINE, 1);
        draw_text(x + w / 2, vcenter(y, h, T_M), T_M, COL_EMPTY, ALIGN_CENTER, 0, "—");
        return;
    }
    gbarom_move mi;
    bool known = g_ses.has_rom && gbarom_move_info(&g_ses.rom, move, &mi);
    draw_panel(x, y, w, h, 4, COL_PANEL, COL_LINE, 1);
    draw_rrect(x, y, 4, h, 2, known ? draw_type_color(mi.type) : COL_LINE);
    draw_rect(x + 3, y + 1, 1, h - 2, COL_PANEL);
    draw_text(x + 7, y + 2, T_M, COL_TEXT, ALIGN_LEFT, w - 11, gd_move_name(&g_gd, move));
    if (!known) {
        draw_text(x + 7, y + 19, T_XS, COL_MUTED, ALIGN_LEFT, 0, "tipo sconosciuto");
        return;
    }
    static const char *const CAT[3] = {"Fis", "Spe", "Sta"};
    char info[40], pow[8];
    if (mi.power > 1) snprintf(pow, sizeof(pow), "%u", mi.power);
    else snprintf(pow, sizeof(pow), "—");
    snprintf(info, sizeof(info), "%s · %s · %uPP", mi.category < 3 ? CAT[mi.category] : "?", pow, mi.pp);
    draw_type_icon(x + 7, y + 19.5f, mi.type, ICON_TYPE11);
    draw_text(x + 22, y + 18.5f, T_XS, COL_MUTED, ALIGN_LEFT, w - 25, info);
}

static void sec_title(float x, float y, const char *s) { draw_text(x, y, T_XS, COL_TEAL, ALIGN_LEFT, 0, s); }

static void meter(float x, float y, float w, float frac, u32 color) {
    draw_rrect(x, y, w, 6, 3, COL_DEEP);
    if (frac > 1) frac = 1;
    if (frac > 0) draw_rrect(x, y, w * frac < 6 ? 6 : w * frac, 6, 3, color);
}

static void top_card(const mon_view *v) {
    const pk_mon *m = &v->m;
    // Colonna sinistra (160 px)
    const float cx = 86;
    if (m->is_egg) draw_egg(60, 30, 52, 64);
    else draw_mon(46, 22, 80, 80, (disc_inset){.1f, .1f, .1f}, m->species, v->types, v->shiny, MON_FRONT, v->species_name);

    const char *gsym = v->gender == 'M' ? " ♂" : v->gender == 'F' ? " ♀" : "";
    seg nick[] = {{mon_name(v), COL_TEXT}, {gsym, v->gender == 'M' ? COL_MALE : COL_FEMALE}};
    draw_segs(cx, 96, T_L, ALIGN_CENTER, nick, m->is_egg ? 1 : 2);

    char lv[48];
    snprintf(lv, sizeof(lv), "%s · Lv %u", v->species_name, v->level);
    seg sp[] = {{lv, COL_MUTED}, {" · cromatico", COL_GOLD}};
    draw_segs(cx, 115, T_S, ALIGN_CENTER, sp, v->shiny ? 2 : 1);

    draw_types_row(cx, 132, v->types, ICON_TYPE18, 4);

    const gd_species *s = gd_species_get(&g_gd, m->species);
    unsigned ability = s ? gd_species_ability(s, pk_ability_slot(m)) : 0;
    float y = 154;
    facts_row(8, y, 156, "Natura", pk_nature_name(pk_nature(m)));
    facts_row(8, y += FACT_H, 156, "Abilità", gd_ability_name(&g_gd, ability));
    facts_row(8, y += FACT_H, 156, "Strumento", m->item ? gd_item_name(&g_gd, m->item) : "-");
    facts_row(8, y += FACT_H, 156, "Ball", pk_ball_name(m->ball));
    facts_row(8, y += FACT_H, 156, "Allenatore", m->ot_name);

    // Colonna destra (218 px da x = 174)
    const float rx = 174, rw = 218;
    sec_title(rx, 27, "MOSSE");
    float mw = (rw - 4) / 2;
    for (int i = 0; i < 4; i++) move_cell(rx + (i % 2) * (mw + 4), 41 + (i / 2) * (MOVE_H + 3), mw, m->moves[i]);

    const float c1 = rx + 36, bw = 60, c2 = c1 + bw + 30;
    sec_title(rx, 116, "STATISTICHE");
    // Etichette sopra le colonne dei numeri: "STATISTICHE" occupa l'inizio della riga.
    draw_text(c1 + bw + 24, 116, T_XS, COL_MUTED, ALIGN_RIGHT, 0, "IV");
    draw_text(rx + rw, 116, T_XS, COL_MUTED, ALIGN_RIGHT, 0, "EV");
    // Natura Gen3: n / 5 = statistica potenziata, n % 5 = depotenziata (Att, Dif, Vel, AtSp, DfSp).
    // Se coincidono la natura e' bilanciata e le etichette restano bianche.
    const unsigned nat = pk_nature(m), up = 1 + nat / 5, down = 1 + nat % 5;
    for (int i = 0; i < 6; i++) {
        float ry = 130 + i * 14.5f;
        char n[8];
        u32 lc = up == down ? COL_TEXT : (unsigned)i == up ? COL_GREEN : (unsigned)i == down ? COL_RED : COL_TEXT;
        draw_text(rx, ry, T_S, lc, ALIGN_LEFT, 0, STAT_NAMES[i]);
        meter(c1, ry + 4.5f, bw, m->ivs[i] / 31.0f, COL_TEAL);
        snprintf(n, sizeof(n), "%u", m->ivs[i]);
        draw_text(c1 + bw + 24, ry, T_S, COL_MUTED, ALIGN_RIGHT, 0, n);
        meter(c2, ry + 4.5f, bw, m->evs[i] / 252.0f, COL_GOLD);
        snprintf(n, sizeof(n), "%u", m->evs[i]);
        draw_text(rx + rw, ry, T_S, COL_MUTED, ALIGN_RIGHT, 0, n);
    }

    char fr[24];
    snprintf(fr, sizeof(fr), "%u · specie #%u", m->friendship, m->species);
    facts_row(rx, 221, rw, "Amicizia", fr);
}

static void chevron(float x, float cy, u32 color) {
    C2D_DrawLine(x, cy - 4, color, x + 4, cy, color, 1.5f, 0);
    C2D_DrawLine(x + 4, cy, color, x, cy + 4, color, 1.5f, 0);
}

static void evo_page(const mon_view *v) {
    if (!g_ses.has_rom) {
        draw_text(TOP_W / 2, 104, T_M, COL_MUTED, ALIGN_CENTER, 0, "Evoluzioni e mosse arrivano dalla ROM:");
        draw_text(TOP_W / 2, 124, T_M, COL_MUTED, ALIGN_CENTER, 0, "metti il file .gba accanto al salvataggio");
        return;
    }
    family_member fam[FAMILY_MAX];
    unsigned nf = session_family(&g_ses, v->m.species, fam);

    sec_title(10, 28, "EVOLUZIONI");
    const float bx = 10, by = 42, bw = 380, bh = 84;
    draw_panel(bx, by, bw, bh, 6, COL_CELL, COL_CELLBD, 1);

    // Stadi: quanti membri e larghezza di ciascuno.
    unsigned count[3] = {0}, stages = 0;
    for (unsigned i = 0; i < nf; i++) {
        count[fam[i].stage]++;
        if (fam[i].stage + 1u > stages) stages = fam[i].stage + 1;
    }
    float sw[3];
    for (unsigned s = 0; s < stages; s++) {
        unsigned c = count[s];
        sw[s] = c <= 1 ? 76 : c <= 3 ? 104 : 4 * 66;
    }
    float total = 0;
    for (unsigned s = 0; s < stages; s++) total += sw[s] + (s ? 16 : 0);
    if (nf == 1) total += 90;
    float x = bx + (bw - total) / 2;
    for (unsigned s = 0; s < stages; s++) {
        if (s) {
            chevron(x + 6, by + bh / 2, COL_MUTED);
            x += 16;
        }
        unsigned c = count[s], k = 0;
        for (unsigned i = 0; i < nf; i++) {
            if (fam[i].stage != s) continue;
            const family_member *f = &fam[i];
            bool me = f->species == v->m.species;
            const gd_species *sp = gd_species_get(&g_gd, f->species);
            uint8_t t[2] = {0, 0};
            if (!gbarom_species_types(&g_ses.rom, f->species, t) && sp) t[0] = sp->types[0], t[1] = sp->types[1];
            const char *name = gd_species_name(&g_gd, f->species);
            if (c <= 1) {
                // Membro singolo: icona, nome e metodo in colonna.
                float mx = x, my = by + 4;
                if (me) draw_panel(mx, my, 76, bh - 8, 6, COL_ME, COL_GOLD, 1);
                draw_mon(mx + 22, my + 2, 32, 32, (disc_inset){.14f, .14f, .14f}, f->species, t, false, MON_ICON, name);
                draw_text(mx + 38, my + 36, T_S, COL_TEXT, ALIGN_CENTER, 72, name);
                if (f->how[0]) draw_text(mx + 38, my + 52, T_XS, COL_GOLD, ALIGN_CENTER, 74, f->how);
            } else {
                // Piu' membri: righe compatte (fino a 4 colonne).
                unsigned cols = c <= 3 ? 1 : 4, rows = (c + cols - 1) / cols;
                float cw = sw[s] / cols, rh = (bh - 8) / (rows < 3 ? 3 : rows);
                if (c > 3) rh = (bh - 8) / rows;
                float mx = x + (k % cols) * cw, my = by + 4 + (k / cols) * rh + (c <= 3 ? (3 - c) * rh / 2 : 0);
                if (me) draw_panel(mx, my, cw - 2, rh - 1, 5, COL_ME, COL_GOLD, 1);
                draw_mon(mx + 1, my + (rh - 22) / 2, 22, 22, (disc_inset){.14f, .14f, .14f}, f->species, t, false,
                         MON_ICON, name);
                if (c <= 3) {
                    draw_text(mx + 25, my + rh / 2 - 12.5f, T_XS, COL_TEXT, ALIGN_LEFT, cw - 28, name);
                    draw_text(mx + 25, my + rh / 2, T_XS, COL_GOLD, ALIGN_LEFT, cw - 28, f->how);
                } else {
                    draw_text(mx + 25, vcenter(my, rh, T_XS), T_XS, COL_TEXT, ALIGN_LEFT, cw - 28, name);
                }
            }
            k++;
        }
        x += sw[s];
    }
    if (nf == 1) draw_text(x + 10, vcenter(by, bh, T_M), T_M, COL_MUTED, ALIGN_LEFT, 0, "Non si evolve");

    sec_title(10, 132, "PROSSIME MOSSE PER LIVELLO");
    gbarom_learn ls[96];
    unsigned nl = gbarom_learnset(&g_ses.rom, v->m.species, ls, 96), shown = 0;
    const float lw = (380 - 8) / 2.0f;
    const float rh = 21;
    for (unsigned i = 0; i < nl && shown < 8; i++) {
        if (ls[i].level <= v->level) continue;
        float lx = 10 + (shown % 2) * (lw + 8), ly = 146 + (shown / 2) * (rh + 2.5f);
        gbarom_move mi;
        bool known = gbarom_move_info(&g_ses.rom, ls[i].move, &mi);
        draw_rrect(lx, ly, lw, rh, 4, COL_PANEL);
        draw_rrect(lx, ly, 4, rh, 2, known ? draw_type_color(mi.type) : COL_LINE);
        draw_rect(lx + 3, ly, 1, rh, COL_PANEL);
        char lv[12];
        snprintf(lv, sizeof(lv), "Lv %u", ls[i].level);
        draw_text(lx + 8, vcenter(ly, rh, T_XS), T_XS, COL_GOLD, ALIGN_LEFT, 0, lv);
        if (known) draw_type_icon(lx + 42, ly + 3.5f, mi.type, ICON_TYPE14);
        draw_text(lx + 61, vcenter(ly, rh, T_M), T_M, COL_TEXT, ALIGN_LEFT, lw - 90, gd_move_name(&g_gd, ls[i].move));
        if (known && mi.power > 1) {
            char p[8];
            snprintf(p, sizeof(p), "%u", mi.power);
            draw_text(lx + lw - 6, vcenter(ly, rh, T_XS), T_XS, COL_MUTED, ALIGN_RIGHT, 0, p);
        }
        shown++;
    }
    if (!shown)
        draw_text(TOP_W / 2, 160, T_M, COL_MUTED, ALIGN_CENTER, 0, "Ha già imparato tutte le mosse per livello");
}

static void top_browser(void) {
    if (S.view == VIEW_SHOP) {
        top_shop();
        return;
    }
    if (S.view == VIEW_SEARCH) {
        top_search();
        return;
    }
    char where[48];
    if (S.view == VIEW_PARTY) snprintf(where, sizeof(where), "Squadra");
    else if (S.view == VIEW_BOX) box_name(S.box, where, sizeof(where));
    else snprintf(where, sizeof(where), "Banca · %s", bank_box_name(S.bbox));

    const mon_view *v = current_mon();
    if (!v) {
        top_bar(where, NULL, NULL);
        if (S.view == VIEW_BANK && !g_ses.bank) {
            draw_text(TOP_W / 2, 100, T_L, COL_GOLD, ALIGN_CENTER, 384, "Banca non disponibile");
            draw_text(TOP_W / 2, 128, T_M, COL_MUTED, ALIGN_CENTER, 384, "Il file " BANK_PATH " è danneggiato:");
            draw_text(TOP_W / 2, 146, T_M, COL_MUTED, ALIGN_CENTER, 384, "la Pokébanca non lo modifica. Ripristina un backup.");
            return;
        }
        draw_text(TOP_W / 2, 104, T_L, COL_MUTED, ALIGN_CENTER, 0, "Slot vuoto");
        if (S.view != VIEW_PARTY) {
            draw_text(TOP_W / 2, 140, T_M, COL_MUTED, ALIGN_CENTER, 384, "Prima di usare la banca salva nel gioco.");
            draw_text(TOP_W / 2, 158, T_M, COL_MUTED, ALIGN_CENTER, 384,
                      "Dopo gli spostamenti non caricare stati salvati dell'emulatore.");
        }
        return;
    }
    top_bar(where, GLYPH_Y, S.page ? "Scheda" : "Evoluzioni");
    if (S.page) evo_page(v);
    else top_card(v);
}

static void draw_toast(void) {
    if (!S.toast[0] || osGetTime() > S.toast_until) return;
    float w = draw_text_width(T_M, S.toast) + 20;
    if (w > TOP_W - 12) w = TOP_W - 12;
    draw_panel(TOP_W / 2 - w / 2, 208, w, 26, 7, COL_PANEL2, COL_GOLD, 1);
    draw_text(TOP_W / 2, vcenter(208, 26, T_M), T_M, COL_TEXT, ALIGN_CENTER, w - 14, S.toast);
}

// --- Schermo inferiore -----------------------------------------------------

static void bot_bar_c(const char *title, const char *right, u32 right_color) {
    draw_rect(0, 0, BOT_W, BAR_H, COL_BAR);
    draw_rect(0, BAR_H - 1, BOT_W, 1, COL_LINE);
    float rw = draw_text(BOT_W - 8, vcenter(0, BAR_H, T_S), T_S, right_color, ALIGN_RIGHT, 170, right);
    draw_text(8, vcenter(0, BAR_H, T_M), T_M, COL_TEXT, ALIGN_LEFT, BOT_W - rw - 26, title);
}

static void bot_bar(const char *title, const char *right) { bot_bar_c(title, right, COL_MUTED); }

typedef struct {
    float x, w;
} tab_rect;

// Schede in basso: pesi come nel prototipo (Esci 0.8, le altre 1).
#define TABS_MAX 5
static unsigned tab_layout(bool browser, tab_rect out[TABS_MAX]) {
    unsigned n = browser ? TABS_MAX : 2;
    float weights[TABS_MAX] = {browser ? 0.8f : 1, 1, 1, 1, 1}, sum = 0;
    for (unsigned i = 0; i < n; i++) sum += weights[i];
    float x = 0;
    for (unsigned i = 0; i < n; i++) {
        out[i].x = x;
        out[i].w = BOT_W * weights[i] / sum;
        x += out[i].w;
    }
    return n;
}

static void draw_tabs(void) {
    const float y = SCR_H - TAB_H;
    draw_rect(0, y, BOT_W, TAB_H, COL_DEEP);
    draw_rect(0, y, BOT_W, 1, COL_LINE);
    tab_rect t[TABS_MAX];
    bool browser = S.screen == SCR_BROWSER;
    unsigned n = tab_layout(browser, t);
    for (unsigned i = 0; i < n; i++) {
        bool on = browser ? (i > 0 && S.view == (view_t)(i - 1)) : i == 0;
        if (on) {
            draw_rect(t[i].x, y + 1, t[i].w, TAB_H - 1, COL_PANEL);
            draw_rect(t[i].x, y + 1, t[i].w, 2, COL_TEAL);
        }
        if (i + 1 < n) draw_rect(t[i].x + t[i].w - 1, y + 1, 1, TAB_H - 1, COL_LINE);
        float cx = t[i].x + t[i].w / 2, ty = vcenter(y + 1, TAB_H - 1, T_M);
        u32 c = on ? COL_TEXT : COL_MUTED;
        if (!browser) {
            seg a[] = {{GLYPH_A, COL_TEXT}, {" Apri", c}};
            seg b[] = {{GLYPH_DPAD, COL_TEXT}, {" Scegli", c}};
            draw_segs(cx, ty, T_M, ALIGN_CENTER, i == 0 ? a : b, 2);
            continue;
        }
        if (i == 0) {
            seg e[] = {{GLYPH_B, COL_TEXT}, {" Esci", c}};
            draw_segs(cx, ty, T_M, ALIGN_CENTER, e, 2);
        } else {
            static const char *const NAMES[] = {"", "Squadra", "Box PC", "Banca", "Negozio"};
            draw_text(cx, ty, T_M, c, ALIGN_CENTER, t[i].w - 4, NAMES[i]);
        }
    }
}

#define SAVE_ITEM_H 54
#define SAVE_LIST_Y (BAR_H + 6)
#define SAVE_VISIBLE 3

static void bot_saves(void) {
    char right[32];
    snprintf(right, sizeof(right), "%u trovati", g_lib.count);
    bot_bar("Salvataggi trovati", g_lib.count ? right : "sdmc:/pokedaisy/roms");
    for (unsigned k = 0; k < SAVE_VISIBLE; k++) {
        unsigned i = S.save_scroll + k;
        if (i >= g_lib.count) break;
        const save_entry *e = &g_lib.items[i];
        float x = 6, y = SAVE_LIST_Y + k * (SAVE_ITEM_H + 5), w = BOT_W - 12;
        bool sel = i == S.save_cur;
        if (sel) draw_panel(x, y, w, SAVE_ITEM_H, 6, COL_PANEL2, COL_GOLD, 2);
        else draw_panel(x, y, w, SAVE_ITEM_H, 6, COL_PANEL, COL_LINE, 1);
        draw_emblem(x + 8, y + 12, game_emblem(e->game), 30);
        draw_text(x + 46, y + 4, T_M, COL_TEXT, ALIGN_LEFT, w - 54, game_name(e->game));
        draw_text(x + 46, y + 21, T_XS, COL_MUTED, ALIGN_LEFT, w - 54, e->file);
        char info[96];
        if (e->supported)
            snprintf(info, sizeof(info), "%s · %u in squadra · %u nel PC%s", e->trainer, e->party_count, e->pc_count,
                     e->rom_ok ? "" : " · senza ROM");
        else snprintf(info, sizeof(info), "Supporto previsto nella fase 7");
        draw_text(x + 46, y + 35, T_XS, COL_MUTED, ALIGN_LEFT, w - 54, info);
        if (!e->supported) draw_rrect(x, y, w, SAVE_ITEM_H, 6, C2D_Color32(0x16, 0x20, 0x3f, 0x80));
    }
    if (!g_lib.count)
        draw_text(BOT_W / 2, 106, T_M, COL_MUTED, ALIGN_CENTER, 304, "Nessun salvataggio Pokémon Gen 3 trovato");
}

#define PCARD_W ((BOT_W - 16 - 5) / 2.0f)
#define PCARD_H 56
#define PCARD_Y(i) (BAR_H + 5 + ((i) / 2) * (PCARD_H + 5))
#define CELL_W ((BOT_W - 16 - 15) / 6.0f)
#define CELL_H 29
#define GRID_Y (BAR_H + 26)
#define CELL_Y(i) (GRID_Y + ((i) / 6) * (CELL_H + 3))

static void bot_party(void) {
    char right[8];
    snprintf(right, sizeof(right), "%u/6", g_ses.party_count);
    bot_bar("Squadra", right);
    for (unsigned i = 0; i < 6; i++) {
        float x = 8 + (i % 2) * (PCARD_W + 5), y = PCARD_Y(i);
        const mon_view *v = i < g_ses.party_count && g_ses.party[i].m.present ? &g_ses.party[i] : NULL;
        if (!v) {
            draw_panel(x, y, PCARD_W, PCARD_H, 6, COL_CELL, COL_CELLBD, 1);
            draw_text(x + PCARD_W / 2, vcenter(y, PCARD_H, T_M), T_M, COL_EMPTY, ALIGN_CENTER, 0, "vuoto");
            continue;
        }
        bool cur = i == S.cur;
        if (cur) draw_panel(x, y, PCARD_W, PCARD_H, 6, COL_PANEL2, COL_GOLD, 2);
        else draw_panel(x, y, PCARD_W, PCARD_H, 6, COL_PANEL, COL_LINE, 1);
        draw_mon(x + 7, y + 12, 32, 32, (disc_inset){.14f, .14f, .14f}, v->m.species, v->types, v->shiny, MON_ICON,
                 v->species_name);
        draw_text(x + 45, y + 9, T_M, COL_TEXT, ALIGN_LEFT, PCARD_W - 50, mon_name(v));
        char lv[12];
        snprintf(lv, sizeof(lv), "Lv %u", v->level);
        float lw = draw_text(x + 45, y + 30, T_S, COL_MUTED, ALIGN_LEFT, 0, lv);
        float tx = x + 45 + lw + 5;
        draw_type_icon(tx, y + 30, v->types[0], ICON_TYPE14);
        if (v->types[1] != v->types[0]) draw_type_icon(tx + 17, y + 30, v->types[1], ICON_TYPE14);
    }
}

#define HDR_Y (BAR_H + 3)
#define HDR_H 20

// Barra destra: Pokemon in mano, se c'e', altrimenti `fallback`.
static void grid_bar(const char *title, const char *fallback) {
    if (S.held.on) {
        const mon_view *h = mon_at(S.held.view, S.held.box, S.held.slot);
        char r[48];
        snprintf(r, sizeof(r), "In mano: %s", h ? mon_name(h) : "?");
        bot_bar_c(title, r, COL_GOLD);
    } else {
        bot_bar(title, fallback);
    }
}

// Intestazione: L  nome  n/30  R
static void grid_header(const char *name, unsigned count) {
    char cnt[12];
    draw_panel(6, HDR_Y, 32, HDR_H, 5, COL_PANEL, COL_LINE, 1);
    draw_text(22, vcenter(HDR_Y, HDR_H, T_M), T_M, COL_TEXT, ALIGN_CENTER, 0, GLYPH_L);
    draw_panel(BOT_W - 38, HDR_Y, 32, HDR_H, 5, COL_PANEL, COL_LINE, 1);
    draw_text(BOT_W - 22, vcenter(HDR_Y, HDR_H, T_M), T_M, COL_TEXT, ALIGN_CENTER, 0, GLYPH_R);
    snprintf(cnt, sizeof(cnt), "  %u/30", count);
    float cw = draw_text_width(T_S, cnt), nw = draw_text_width(T_L, name);
    if (nw > 200 - cw) nw = 200 - cw;
    float nx = BOT_W / 2 - (nw + cw) / 2;
    draw_text(nx, vcenter(HDR_Y, HDR_H, T_L), T_L, COL_TEXT, ALIGN_LEFT, nw, name);
    draw_text(nx + nw, vcenter(HDR_Y, HDR_H, T_L) + 3, T_S, COL_MUTED, ALIGN_LEFT, 0, cnt);
}

static void cell_xy(unsigned i, float *x, float *y) {
    *x = 8 + (i % 6) * (CELL_W + 3);
    *y = CELL_Y(i);
}

static void grid_icon(float x, float y, const mon_view *v) {
    if (v->m.is_egg) {
        draw_egg(x + 7, y + 6, 18, 22);
        return;
    }
    draw_mon(x, y, 32, 32, (disc_inset){.22f, .18f, .06f}, v->m.species, v->types, v->shiny, MON_ICON,
             v->species_name);
}

static void draw_grid(view_t view, unsigned box, const mon_view *cells) {
    bool src_here = S.held.on && S.held.view == view && S.held.box == box;
    for (unsigned i = 0; i < 30; i++) {
        float x, y;
        cell_xy(i, &x, &y);
        bool cur = i == S.cur;
        if (cur) draw_panel(x, y, CELL_W, CELL_H, 5, COL_CELL, COL_GOLD, 2);
        else draw_panel(x, y, CELL_W, CELL_H, 5, COL_CELL, COL_CELLBD, 1);
        const mon_view *v = cells ? &cells[i] : NULL;
        if (!v || !v->m.present) continue;
        bool lifted = src_here && S.held.slot == i;
        grid_icon(x + CELL_W / 2 - 16, y - 5, v);
        char lv[8];
        snprintf(lv, sizeof(lv), "%u", v->level);
        draw_text(x + CELL_W - 3, y + CELL_H - 13, T_XS, COL_MUTED, ALIGN_RIGHT, 0, lv);
        if (lifted) draw_rrect(x, y, CELL_W, CELL_H, 5, C2D_Color32(0x16, 0x20, 0x3f, 0xB0));
    }
    // Pokemon in mano: sopra il cursore, o sotto il pennino durante il trascinamento.
    const mon_view *h = S.held.on ? mon_at(S.held.view, S.held.box, S.held.slot) : NULL;
    if (h) {
        if (S.drag.dragging) {
            grid_icon(S.drag.x - 16, S.drag.y - 20, h);
        } else {
            float x, y;
            cell_xy(S.cur, &x, &y);
            draw_rrect(x + CELL_W / 2 - 13, y - 13, 26, 8, 4, C2D_Color32(0, 0, 0, 0x50));
            grid_icon(x + CELL_W / 2 - 16, y - 24, h);
        }
    }
}

static void bot_box(void) {
    char right[24], name[16];
    snprintf(right, sizeof(right), "%u di %u", S.box + 1, LIB_BOXES);
    grid_bar("Box del PC", right);
    box_name(S.box, name, sizeof(name));
    grid_header(name, session_box_count(&g_ses, S.box));
    draw_grid(VIEW_BOX, S.box, g_ses.boxes[S.box]);
}

static void bot_bank(void) {
    if (!g_ses.bank) {
        bot_bar("Banca", "non disponibile");
        draw_vault(BOT_W / 2 - 16, 60);
        draw_text(BOT_W / 2, 104, T_L, COL_TEXT, ALIGN_CENTER, 0, "banca.pkb danneggiata");
        draw_text(BOT_W / 2, 132, T_M, COL_MUTED, ALIGN_CENTER, 304, "Il file non viene modificato.");
        draw_text(BOT_W / 2, 149, T_M, COL_MUTED, ALIGN_CENTER, 304, "I backup sono in " BACKUP_DIR);
        return;
    }
    char right[48];
    snprintf(right, sizeof(right), "%u di %u · %u Pokémon", S.bbox + 1, g_ses.bank->box_count,
             bank_total(g_ses.bank));
    grid_bar("Banca", right);
    grid_header(bank_box_name(S.bbox), bank_box_count(g_ses.bank, S.bbox));
    draw_grid(VIEW_BANK, S.bbox, session_bank_box(&g_ses, S.bbox));
}

// --- Input -----------------------------------------------------------------

static unsigned slots_in_view(void) {
    return S.view == VIEW_PARTY ? 6 : S.view == VIEW_BOX ? 30 : g_ses.bank ? BANK_SLOTS : 0;
}
static unsigned cols_in_view(void) { return S.view == VIEW_PARTY ? 2 : 6; }

static void set_view(view_t v) {
    S.view = v;
    S.cur = 0;
    if (v == VIEW_SHOP) {
        S.held.on = false; // il negozio non sposta Pokemon
        shop_enter();
    }
}

static void change_box(int d) {
    if (S.view == VIEW_BOX) S.box = (S.box + LIB_BOXES + d) % LIB_BOXES;
    else if (S.view == VIEW_BANK && g_ses.bank) {
        unsigned n = g_ses.bank->box_count;
        S.bbox = (S.bbox + n + d) % n;
    }
}

static void move_cursor(int dx, int dy) {
    unsigned n = slots_in_view();
    if (!n) return;
    int c = cols_in_view(), r = n / c;
    int x = S.cur % c + dx, y = S.cur / c + dy;
    bool boxed = S.view != VIEW_PARTY;
    if (boxed && x < 0) {
        change_box(-1);
        x = c - 1;
    } else if (boxed && x >= c) {
        change_box(1);
        x = 0;
    }
    x = (x + c) % c;
    y = (y + r) % r;
    S.cur = y * c + x;
}

static void render_frame(C3D_RenderTarget *top, C3D_RenderTarget *bot);

static void open_save(unsigned i, C3D_RenderTarget *top, C3D_RenderTarget *bot) {
    const save_entry *e = &g_lib.items[i];
    if (!e->supported) {
        toast("%s: supporto previsto nella fase 7", game_name(e->game));
        return;
    }
    if (!g_gd_ok) {
        toast("Dati del gioco mancanti nella romfs");
        return;
    }
    // Un fotogramma di attesa: l'apertura legge salvataggio e tabelle della ROM.
    snprintf(S.toast, sizeof(S.toast), "Apertura di %s...", e->file);
    S.toast_until = osGetTime() + 60000;
    render_frame(top, bot);
    if (!session_open(&g_ses, e, &g_gd, g_bank_ok ? &g_bank : NULL)) {
        toast("Impossibile leggere il salvataggio");
        return;
    }
    S.toast[0] = 0;
    shop_session_open();
    draw_set_rom(g_ses.has_rom ? &g_ses.rom : NULL);
    S.screen = SCR_BROWSER;
    S.page = 0;
    set_view(VIEW_PARTY);
}

static void close_save(void) {
    g_lib.items[S.save_cur].pc_count = session_pc_count(&g_ses);
    S.held.on = false;
    S.drag.down = S.drag.dragging = false;
    draw_set_rom(NULL);
    search_session_close();
    session_close(&g_ses);
    S.screen = SCR_SAVES;
}

// --- Spostamenti --------------------------------------------------------------

static void busy(const char *msg) {
    snprintf(S.toast, sizeof(S.toast), "%s", msg);
    S.toast_until = osGetTime() + 60000;
    render_frame(g_top, g_bot);
}

// La banca ha sempre un box vuoto in fondo: i box sono illimitati.
static void ensure_spare_bank_box(void) {
    bank *b = g_ses.bank;
    if (b && bank_box_count(b, b->box_count - 1) && bank_add_box(b)) xfer_save_bank(&g_ses.xfer);
}

static void drop_at(view_t view, unsigned box, unsigned slot) {
    held_t h = S.held;
    if (h.view == view && h.box == box && h.slot == slot) {
        S.held.on = false; // posato dov'era
        return;
    }
    if (view == VIEW_PARTY) {
        toast("La squadra si gestisce nel gioco");
        return;
    }
    if (view == VIEW_BOX && box == UNBOUND_PRESET_BOX) {
        toast("Il Preset è in sola lettura");
        return;
    }
    if (h.view != view && mon_at(view, box, slot)) {
        toast("Posto occupato: scegline uno vuoto");
        return;
    }
    const mon_view *m = mon_at(h.view, h.box, h.slot);
    char name[PK_NAME_MAX];
    snprintf(name, sizeof(name), "%s", m ? mon_name(m) : "Pokémon");
    xfer_status st;
    const char *done;
    busy("Salvataggio in corso...");
    if (h.view == VIEW_BOX && view == VIEW_BOX) {
        st = xfer_move_pc(&g_ses.xfer, h.box, h.slot, box, slot);
        done = NULL;
    } else if (h.view == VIEW_BANK && view == VIEW_BANK) {
        st = xfer_move_bank(&g_ses.xfer, h.box, h.slot, box, slot);
        done = NULL;
    } else if (h.view == VIEW_BOX) {
        st = xfer_deposit(&g_ses.xfer, h.box, h.slot, box, slot);
        done = "depositato nella banca";
    } else {
        st = xfer_withdraw(&g_ses.xfer, h.box, h.slot, box, slot);
        done = "prelevato nel box";
    }
    S.toast[0] = 0;
    if (h.view == VIEW_BOX) session_reload_box_slot(&g_ses, h.box, h.slot);
    if (view == VIEW_BOX) session_reload_box_slot(&g_ses, box, slot);
    session_bank_changed(&g_ses);
    if (st == XFER_OK) {
        S.held.on = false;
        ensure_spare_bank_box();
        if (done) toast("%s %s", name, done);
    } else {
        if (st == XFER_ERR_PENDING || st == XFER_ERR_CHANGED || st == XFER_ERR_CHECKSUM) S.held.on = false;
        toast("%s", xfer_status_str(st));
    }
}

static void pick(void) {
    if (S.view == VIEW_PARTY) {
        toast(current_mon() ? "La squadra si gestisce nel gioco" : "Slot vuoto");
        return;
    }
    if (!g_ses.bank) {
        toast("Banca non disponibile: banca.pkb danneggiata");
        return;
    }
    if (S.held.on) {
        drop_at(S.view, cur_box(), S.cur);
        return;
    }
    if (!current_mon()) {
        toast("Slot vuoto");
        return;
    }
    if (S.view == VIEW_BOX && S.box == UNBOUND_PRESET_BOX) {
        toast("Il Preset è in sola lettura");
        return;
    }
    S.held = (held_t){true, S.view, cur_box(), S.cur};
}

static void rename_bank_box(void) {
    if (S.view != VIEW_BANK || !g_ses.bank) return;
    SwkbdState kb;
    char buf[BANK_NAME_MAX];
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, 14);
    swkbdSetHintText(&kb, "Nome del box");
    swkbdSetInitialText(&kb, g_ses.bank->boxes[S.bbox].name);
    swkbdSetValidation(&kb, SWKBD_NOTBLANK_NOTEMPTY, 0, 0);
    if (swkbdInputText(&kb, buf, sizeof(buf)) != SWKBD_BUTTON_CONFIRM) return;
    bank_rename_box(g_ses.bank, S.bbox, buf);
    if (xfer_save_bank(&g_ses.xfer) != XFER_OK) toast("Scrittura della banca non riuscita");
}

static void ensure_save_visible(void) {
    if (S.save_cur < S.save_scroll) S.save_scroll = S.save_cur;
    if (S.save_cur >= S.save_scroll + SAVE_VISIBLE) S.save_scroll = S.save_cur - SAVE_VISIBLE + 1;
}

static void touch_saves(int tx, int ty, C3D_RenderTarget *top, C3D_RenderTarget *bot) {
    if (ty < SAVE_LIST_Y || ty >= SCR_H - TAB_H) return;
    unsigned k = (ty - SAVE_LIST_Y) / (SAVE_ITEM_H + 5);
    if ((ty - SAVE_LIST_Y) % (SAVE_ITEM_H + 5) >= SAVE_ITEM_H || k >= SAVE_VISIBLE) return;
    unsigned i = S.save_scroll + k;
    if (i >= g_lib.count || tx < 6 || tx > BOT_W - 6) return;
    if (i == S.save_cur) open_save(i, top, bot);
    else S.save_cur = i;
}

static int grid_hit(int tx, int ty) {
    for (unsigned i = 0; i < 30; i++) {
        float x, y;
        cell_xy(i, &x, &y);
        if (tx >= x && tx < x + CELL_W && ty >= y && ty < y + CELL_H) return (int)i;
    }
    return -1;
}

// -1 / +1 frecce del box, 2 nome, 0 niente.
static int header_hit(int tx, int ty) {
    if (ty < BAR_H || ty >= GRID_Y - 2) return 0;
    return tx < 48 ? -1 : tx > BOT_W - 48 ? 1 : 2;
}

#include "shop_ui.inc"
#include "search_ui.inc"

static void touch_down(int tx, int ty) {
    if (ty >= SCR_H - TAB_H && S.view == VIEW_SEARCH) {
        if (tx < BOT_W / 2) search_back();
        else search_choose();
        return;
    }
    if (ty >= SCR_H - TAB_H && shop_action_tabs()) {
        if (tx < BOT_W / 2) shop_back();
        else shop_choose();
        return;
    }
    if (ty >= SCR_H - TAB_H) {
        tab_rect t[TABS_MAX];
        unsigned n = tab_layout(true, t);
        for (unsigned i = 0; i < n; i++) {
            if (tx < t[i].x || tx >= t[i].x + t[i].w) continue;
            if (i == 0) close_save();
            else if (S.view != (view_t)(i - 1)) set_view((view_t)(i - 1));
        }
        return;
    }
    if (S.view == VIEW_SHOP) {
        shop_touch(tx, ty);
        return;
    }
    if (S.view == VIEW_SEARCH) {
        search_touch(tx, ty);
        return;
    }
    if (S.view == VIEW_PARTY) {
        for (unsigned i = 0; i < 6; i++) {
            float x = 8 + (i % 2) * (PCARD_W + 5), y = PCARD_Y(i);
            if (tx >= x && tx < x + PCARD_W && ty >= y && ty < y + PCARD_H) S.cur = i;
        }
        return;
    }
    int hh = header_hit(tx, ty);
    if (hh == 2) rename_bank_box();
    else if (hh) change_box(hh);
    if (hh) return;
    int i = grid_hit(tx, ty);
    if (i < 0) return;
    bool again = (unsigned)i == S.cur;
    S.cur = (unsigned)i;
    if (S.held.on) {
        drop_at(S.view, cur_box(), S.cur); // tocco sul posto di arrivo
    } else if (current_mon()) {
        if (again) pick(); // secondo tocco: prende senza trascinare
        else S.drag = (drag_t){.down = true, .slot = (unsigned)i, .x = tx, .y = ty};
    }
}

static void touch_move(int tx, int ty) {
    if (!S.drag.down) return;
    S.drag.x = tx;
    S.drag.y = ty;
    int i = grid_hit(tx, ty);
    if (!S.drag.dragging && i != (int)S.drag.slot) {
        // Il pennino esce dalla cella: inizia il trascinamento.
        S.cur = S.drag.slot;
        pick();
        S.drag.dragging = S.held.on;
        if (!S.drag.dragging) S.drag.down = false;
    }
    if (!S.drag.dragging) return;
    if (i >= 0) S.cur = (unsigned)i;
    // Fermo sulle frecce L/R: cambia box ogni mezzo secondo.
    int hh = header_hit(tx, ty);
    if (hh == -1 || hh == 1) {
        if (++S.drag.hover % 30 == 1) change_box(hh);
    } else {
        S.drag.hover = 0;
    }
}

static void touch_up(void) {
    if (S.drag.dragging) {
        int i = grid_hit(S.drag.x, S.drag.y);
        if (i >= 0) {
            S.drag.dragging = false; // l'icona torna sopra il cursore mentre si salva
            S.cur = (unsigned)i;
            drop_at(S.view, cur_box(), S.cur);
        } else {
            S.held.on = false; // lasciato fuori dalla griglia: annulla
        }
    }
    S.drag.down = S.drag.dragging = false;
}

// --- Ciclo principale ------------------------------------------------------

static void render_frame(C3D_RenderTarget *top, C3D_RenderTarget *bot) {
    draw_frame_begin();
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

    C2D_TargetClear(top, COL_NAVY2);
    C2D_SceneBegin(top);
    draw_gradient_v(0, 0, TOP_W, SCR_H, COL_NAVY, COL_NAVY2);
    if (S.screen == SCR_SAVES) top_saves();
    else top_browser();
    draw_toast();

    C2D_TargetClear(bot, COL_NAVY2);
    C2D_SceneBegin(bot);
    draw_gradient_v(0, 0, BOT_W, SCR_H, COL_NAVY, COL_NAVY2);
    if (S.screen == SCR_SAVES) bot_saves();
    else if (S.view == VIEW_PARTY) bot_party();
    else if (S.view == VIEW_BOX) bot_box();
    else if (S.view == VIEW_BANK) bot_bank();
    else if (S.view == VIEW_SHOP) bot_shop();
    else bot_search();
    if (S.screen == SCR_BROWSER && S.view == VIEW_SEARCH) draw_action_tabs(search_action());
    else if (shop_action_tabs()) draw_shop_tabs();
    else draw_tabs();

    C3D_FrameEnd(0);
}

static void loading_frame(C3D_RenderTarget *top, C3D_RenderTarget *bot, const char *msg) {
    draw_frame_begin();
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TargetClear(top, COL_NAVY2);
    C2D_SceneBegin(top);
    draw_gradient_v(0, 0, TOP_W, SCR_H, COL_NAVY, COL_NAVY2);
    draw_emblem(TOP_W / 2 - 48, 50, EMBLEM_GENERIC, 96);
    draw_text(TOP_W / 2, 156, T_XL, COL_TEXT, ALIGN_CENTER, 0, "Pokébanca");
    draw_text(TOP_W / 2, 184, T_M, COL_MUTED, ALIGN_CENTER, 384, msg);
    C2D_TargetClear(bot, COL_NAVY2);
    C2D_SceneBegin(bot);
    draw_gradient_v(0, 0, BOT_W, SCR_H, COL_NAVY, COL_NAVY2);
    C3D_FrameEnd(0);
}

int main(void) {
    romfsInit();
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 4);
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    g_top = top;
    g_bot = bot;
    if (!draw_init()) svcBreak(USERBREAK_PANIC);

    loading_frame(top, bot, "Ricerca dei salvataggi sulla SD...");
    g_gd_ok = gamedata_load(&g_gd, "romfs:/data/unbound");
    savefile_mkdirs(POKEBANCA_DIR);
    // Uno spostamento interrotto (batteria, crash) si completa o si annulla qui,
    // prima di leggere salvataggi e banca.
    char rec[160];
    recover_result rr = xfer_recover(JOURNAL_PATH, BANK_PATH, rec, sizeof(rec));
    char shop_msg[200];
    shop_startup(shop_msg, sizeof(shop_msg));
    bank_status bs = bank_load(&g_bank, BANK_PATH);
    g_bank_ok = bs == BANK_OK || bs == BANK_NEW;
    library_scan(&g_lib);
    if (rr != RECOVER_NONE) toast("%s", rec);
    else if (!g_bank_ok) toast("banca.pkb danneggiata: la banca è disattivata");
    else if (shop_msg[0]) toast("%s", shop_msg);
    hidSetRepeatParameters(18, 6);

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), rep = hidKeysDownRepeat();
        if (down & KEY_START) break;

        if (S.screen == SCR_SAVES) {
            if (g_lib.count) {
                if (rep & KEY_UP) S.save_cur = (S.save_cur + g_lib.count - 1) % g_lib.count;
                if (rep & KEY_DOWN) S.save_cur = (S.save_cur + 1) % g_lib.count;
                ensure_save_visible();
                if (down & KEY_A) open_save(S.save_cur, top, bot);
            }
            if (down & KEY_TOUCH) {
                touchPosition tp;
                hidTouchRead(&tp);
                touch_saves(tp.px, tp.py, top, bot);
            }
        } else if (S.view == VIEW_SHOP || S.view == VIEW_SEARCH) {
            if (S.view == VIEW_SHOP) shop_keys(down, rep);
            else search_keys(down, rep);
            if (down & KEY_TOUCH) {
                touchPosition tp;
                hidTouchRead(&tp);
                touch_down(tp.px, tp.py);
            }
        } else {
            if (rep & KEY_UP) move_cursor(0, -1);
            if (rep & KEY_DOWN) move_cursor(0, 1);
            if (rep & KEY_LEFT) move_cursor(-1, 0);
            if (rep & KEY_RIGHT) move_cursor(1, 0);
            if (rep & KEY_L) change_box(-1);
            if (rep & KEY_R) change_box(1);
            if (down & KEY_Y) S.page = !S.page;
            if (down & KEY_X) set_view((S.view + 1) % VIEW_COUNT);
            if (down & KEY_SELECT) search_enter();
            if (down & KEY_A) pick();
            u32 held_keys = hidKeysHeld();
            if (down & KEY_TOUCH) {
                touchPosition tp;
                hidTouchRead(&tp);
                touch_down(tp.px, tp.py);
            } else if (held_keys & KEY_TOUCH) {
                touchPosition tp;
                hidTouchRead(&tp);
                touch_move(tp.px, tp.py);
            }
            if (hidKeysUp() & KEY_TOUCH) touch_up();
            if (down & KEY_B) {
                if (S.held.on) S.held.on = false; // annulla la presa
                else close_save();
            }
        }
        render_frame(top, bot);
    }

    if (S.screen == SCR_BROWSER) close_save();
    playcoins_close();
    bank_free(&g_bank);
    if (g_gd_ok) gamedata_free(&g_gd);
    draw_exit();
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    romfsExit();
    return 0;
}
