// --- Ricerca (fase 8) ---------------------------------------------------------------
//
// Incluso da main.c. SELECT apre la ricerca da Squadra, Box PC e Banca: prima i
// filtri, poi i risultati in pagine da 30. A su un risultato porta al suo box,
// con il cursore sopra, pronto per essere preso.

enum { SF_TEXT, SF_SHINY, SF_PERFECT, SF_WHERE, SF_GO, SF_COUNT };
#define SR_PAGE 30

static struct {
    bool results;
    unsigned cur, page;
    search_filter f;
    search_hit *hits;
    unsigned nhits, cap;
    mon_view views[SR_PAGE];
    bool view_ok[SR_PAGE];
    int views_page;
    view_t back;
} SR;

static const char *const WHERE_NAMES[SEARCH_WHERE_COUNT] = {"PC e banca", "Solo banca", "Solo PC"};

static unsigned sr_pages(void) { return SR.nhits ? (SR.nhits + SR_PAGE - 1) / SR_PAGE : 1; }

// Le schede della pagina si decodificano una volta sola (i tipi vengono dalla ROM).
static void sr_load_page(void) {
    if (SR.views_page == (int)SR.page) return;
    for (unsigned i = 0; i < SR_PAGE; i++) {
        unsigned k = SR.page * SR_PAGE + i;
        SR.view_ok[i] = k < SR.nhits && session_hit_view(&g_ses, &SR.hits[k], &SR.views[i]);
    }
    SR.views_page = (int)SR.page;
}

static const mon_view *sr_mon(unsigned i) {
    sr_load_page();
    return i < SR_PAGE && SR.view_ok[i] ? &SR.views[i] : NULL;
}

static void search_enter(void) {
    if (S.view != VIEW_SEARCH) SR.back = S.view;
    S.held.on = false;
    S.view = VIEW_SEARCH;
    SR.results = false;
    SR.cur = search_filter_empty(&SR.f) ? SF_TEXT : SF_GO;
}

static void search_leave(void) { set_view(SR.back); }

static void search_run(void) {
    unsigned cap = UNBOUND_BOX_COUNT * UNBOUND_BOX_SLOTS + (g_ses.bank ? g_ses.bank->box_count * BANK_SLOTS : 0);
    if (cap > SR.cap) {
        search_hit *h = realloc(SR.hits, cap * sizeof(*h));
        if (!h) {
            toast("Memoria insufficiente per la ricerca");
            return;
        }
        SR.hits = h;
        SR.cap = cap;
    }
    SR.nhits = session_search(&g_ses, &SR.f, SR.hits, SR.cap);
    if (SR.nhits > SR.cap) SR.nhits = SR.cap;
    SR.results = true;
    SR.page = 0;
    SR.cur = 0;
    SR.views_page = -1;
    S.page = 0;
}

static void search_jump(void) {
    unsigned k = SR.page * SR_PAGE + SR.cur;
    if (k >= SR.nhits || !sr_mon(SR.cur)) {
        toast("Slot vuoto");
        return;
    }
    const search_hit *h = &SR.hits[k];
    S.view = h->bank ? VIEW_BANK : VIEW_BOX;
    if (h->bank) S.bbox = h->box;
    else S.box = h->box;
    S.cur = h->slot;
}

static void search_edit_text(void) {
    SwkbdState kb;
    char buf[sizeof(SR.f.text)];
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, sizeof(buf) - 1);
    swkbdSetHintText(&kb, "Nome o specie (vuoto = tutti)");
    swkbdSetInitialText(&kb, SR.f.text);
    swkbdSetValidation(&kb, SWKBD_ANYTHING, 0, 0);
    if (swkbdInputText(&kb, buf, sizeof(buf)) == SWKBD_BUTTON_CONFIRM) snprintf(SR.f.text, sizeof(SR.f.text), "%s", buf);
}

static void search_change(unsigned row, int d) {
    switch (row) {
    case SF_SHINY: SR.f.shiny = !SR.f.shiny; break;
    case SF_PERFECT: SR.f.min_perfect = (uint8_t)((SR.f.min_perfect + 7 + d) % 7); break;
    case SF_WHERE: SR.f.where = (uint8_t)((SR.f.where + SEARCH_WHERE_COUNT + d) % SEARCH_WHERE_COUNT); break;
    default: break;
    }
}

static void search_choose(void) {
    if (SR.results) {
        search_jump();
        return;
    }
    if (SR.cur == SF_TEXT) search_edit_text();
    else if (SR.cur == SF_GO) search_run();
    else search_change(SR.cur, 1);
}

static void search_back(void) {
    if (SR.results) {
        SR.results = false;
        SR.cur = SF_GO;
    } else {
        search_leave();
    }
}

static void sr_change_page(int d) {
    unsigned n = sr_pages();
    SR.page = (unsigned)(((int)SR.page + d + (int)n) % (int)n);
}

static void search_move(int dx, int dy) {
    if (!SR.results) {
        if (dy) SR.cur = (SR.cur + SF_COUNT + dy) % SF_COUNT;
        if (dx && SR.cur != SF_TEXT && SR.cur != SF_GO) search_change(SR.cur, dx);
        return;
    }
    int x = (int)(SR.cur % 6) + dx, y = (int)(SR.cur / 6) + dy;
    if (x < 0 || x >= 6) {
        sr_change_page(x < 0 ? -1 : 1);
        x = (x + 6) % 6;
    }
    y = (y + 5) % 5;
    SR.cur = (unsigned)(y * 6 + x);
}

// --- Disegno -------------------------------------------------------------------------

static const char *perfect_text(char *buf, size_t size) {
    if (!SR.f.min_perfect) snprintf(buf, size, "Qualsiasi");
    else if (SR.f.min_perfect == 6) snprintf(buf, size, "Tutti e 6");
    else snprintf(buf, size, "Almeno %u", SR.f.min_perfect);
    return buf;
}

static void hit_place(const search_hit *h, char *buf, size_t size) {
    char bn[16];
    if (h->bank) snprintf(buf, size, "Banca · %s, posto %u", bank_box_name(h->box), h->slot + 1);
    else snprintf(buf, size, "%s, posto %u", box_name(h->box, bn, sizeof(bn)), h->slot + 1);
}

static void top_search(void) {
    if (SR.results) {
        unsigned k = SR.page * SR_PAGE + SR.cur;
        const mon_view *v = k < SR.nhits ? sr_mon(SR.cur) : NULL;
        if (!v) {
            top_bar("Ricerca", NULL, NULL);
            draw_text(TOP_W / 2, 104, T_L, COL_MUTED, ALIGN_CENTER, 0,
                      SR.nhits ? "Slot vuoto" : "Nessun Pokémon trovato");
            if (!SR.nhits)
                draw_text(TOP_W / 2, 130, T_M, COL_MUTED, ALIGN_CENTER, 384, "Prova con meno filtri: B torna ai filtri.");
            return;
        }
        char where[64];
        hit_place(&SR.hits[k], where, sizeof(where));
        top_bar(where, GLYPH_Y, S.page ? "Scheda" : "Evoluzioni");
        if (S.page) evo_page(v);
        else top_card(v);
        return;
    }
    top_bar("Ricerca", NULL, NULL);
    const float x = 24, w = TOP_W - 48;
    draw_text(x, 40, T_XL, COL_TEXT, ALIGN_LEFT, w, "Cerca fra i tuoi Pokémon");
    float y = draw_wrap(x, 66, T_M, COL_MUTED, w,
                        "Nel PC e nella banca, anche nei box che non stai guardando. Scegli i filtri sotto e premi Cerca.");
    y += 10;
    static const char *const TIPS[] = {
        "Nome o specie: basta una parte, maiuscole e accenti non contano",
        "IV perfetti: quanti IV a 31 deve avere almeno",
        "Fra i risultati, A porta al box del Pokémon con il cursore sopra",
        "L e R cambiano pagina dei risultati",
    };
    for (unsigned i = 0; i < 4; i++) {
        draw_text(x + 2, y, T_S, COL_MUTED, ALIGN_LEFT, 0, "·");
        y = draw_wrap(x + 12, y, T_S, COL_TEXT, w - 12, TIPS[i]) + 3;
    }
}

#define SR_ROW_Y(i) (BAR_H + 8 + (i) * 34.0f)
#define SR_ROW_H 30

static void search_row_rect(unsigned i, float *x, float *y, float *w, float *h) {
    *x = 8, *w = BOT_W - 16, *y = SR_ROW_Y(i), *h = SR_ROW_H;
    if (i == SF_GO) *x = BOT_W / 2 - 70, *w = 140, *y += 4;
}

static void bot_search_filters(void) {
    bot_bar("Ricerca", WHERE_NAMES[SR.f.where]);
    static const char *const LABELS[SF_COUNT] = {"Nome o specie", "Cromatici", "IV perfetti", "Dove", ""};
    for (unsigned i = 0; i < SF_COUNT; i++) {
        float x, y, w, h;
        search_row_rect(i, &x, &y, &w, &h);
        bool cur = i == SR.cur;
        if (i == SF_GO) {
            draw_panel(x, y, w, h, 8, cur ? COL_PANEL2 : COL_PANEL, cur ? COL_GOLD : COL_LINE, cur ? 2 : 1);
            seg s[] = {{GLYPH_A, COL_TEXT}, {" Cerca", COL_TEXT}};
            draw_segs(x + w / 2, vcenter(y, h, T_L), T_L, ALIGN_CENTER, s, 2);
            continue;
        }
        if (cur) draw_panel(x, y, w, h, 6, COL_PANEL2, COL_GOLD, 2);
        else draw_panel(x, y, w, h, 6, COL_PANEL, COL_LINE, 1);
        draw_text(x + 10, vcenter(y, h, T_M), T_M, COL_MUTED, ALIGN_LEFT, 0, LABELS[i]);
        char v[40];
        const char *val = v;
        u32 col = COL_TEXT;
        switch (i) {
        case SF_TEXT:
            if (SR.f.text[0]) val = SR.f.text;
            else val = "Tutti", col = COL_MUTED;
            break;
        case SF_SHINY: val = SR.f.shiny ? "Solo cromatici" : "Tutti"; break;
        case SF_PERFECT: perfect_text(v, sizeof(v)); break;
        case SF_WHERE: val = WHERE_NAMES[SR.f.where]; break;
        }
        float vx = x + w - 10;
        if (i != SF_TEXT) {
            // Frecce: si cambia con sinistra/destra o toccando la riga.
            C2D_DrawLine(vx - 4, y + h / 2 - 4, COL_MUTED, vx, y + h / 2, COL_MUTED, 1.5f, 0);
            C2D_DrawLine(vx, y + h / 2, COL_MUTED, vx - 4, y + h / 2 + 4, COL_MUTED, 1.5f, 0);
            vx -= 12;
        }
        draw_text(vx, vcenter(y, h, T_M), T_M, col, ALIGN_RIGHT, 170, val);
    }
}

static void bot_search_results(void) {
    char right[24], name[24];
    snprintf(right, sizeof(right), "%u trovati", SR.nhits);
    bot_bar("Risultati", right);
    snprintf(name, sizeof(name), "Pagina %u di %u", SR.page + 1, sr_pages());
    unsigned on_page = SR.nhits > SR.page * SR_PAGE ? SR.nhits - SR.page * SR_PAGE : 0;
    grid_header(name, on_page > SR_PAGE ? SR_PAGE : on_page);
    for (unsigned i = 0; i < SR_PAGE; i++) {
        float x, y;
        cell_xy(i, &x, &y);
        if (i == SR.cur) draw_panel(x, y, CELL_W, CELL_H, 5, COL_CELL, COL_GOLD, 2);
        else draw_panel(x, y, CELL_W, CELL_H, 5, COL_CELL, COL_CELLBD, 1);
        const mon_view *v = sr_mon(i);
        if (!v) continue;
        grid_icon(x + CELL_W / 2 - 16, y - 5, v);
        if (!v->m.is_egg) {
            char lv[8];
            snprintf(lv, sizeof(lv), "%u", v->level);
            draw_text(x + CELL_W - 3, y + CELL_H - 13, T_XS, COL_MUTED, ALIGN_RIGHT, 0, lv);
        }
        // Segno della banca: un punto dorato in basso a sinistra.
        if (SR.hits[SR.page * SR_PAGE + i].bank) C2D_DrawCircleSolid(x + 5, y + CELL_H - 5, 0, 2.5f, COL_GOLD);
    }
    if (!SR.nhits) draw_text(BOT_W / 2, 110, T_M, COL_MUTED, ALIGN_CENTER, 0, "Nessun Pokémon trovato");
}

static void bot_search(void) {
    if (SR.results) bot_search_results();
    else bot_search_filters();
}

static const char *search_action(void) {
    if (SR.results) return " Vai";
    return SR.cur == SF_TEXT ? " Scrivi" : SR.cur == SF_GO ? " Cerca" : " Cambia";
}

static void search_touch(int tx, int ty) {
    if (SR.results) {
        int hh = header_hit(tx, ty);
        if (hh == -1 || hh == 1) {
            sr_change_page(hh);
            return;
        }
        int i = grid_hit(tx, ty);
        if (i < 0) return;
        if ((unsigned)i == SR.cur) search_jump();
        else SR.cur = (unsigned)i;
        return;
    }
    for (unsigned i = 0; i < SF_COUNT; i++) {
        float x, y, w, h;
        search_row_rect(i, &x, &y, &w, &h);
        if (tx < x || tx >= x + w || ty < y || ty >= y + h) continue;
        SR.cur = i;
        search_choose(); // un tocco basta: cambia il valore o apre la tastiera
        return;
    }
}

static void search_keys(u32 down, u32 rep) {
    if (rep & KEY_UP) search_move(0, -1);
    if (rep & KEY_DOWN) search_move(0, 1);
    if (rep & KEY_LEFT) search_move(-1, 0);
    if (rep & KEY_RIGHT) search_move(1, 0);
    if (SR.results && (rep & (KEY_L | KEY_R))) sr_change_page(rep & KEY_L ? -1 : 1);
    if (SR.results && (down & KEY_Y)) S.page = !S.page;
    if (down & KEY_A) search_choose();
    else if (down & KEY_B) search_back();
    else if (down & KEY_SELECT) search_leave();
}

static void search_session_close(void) {
    free(SR.hits);
    search_filter keep = SR.f; // i filtri restano fra un salvataggio e l'altro
    memset(&SR, 0, sizeof(SR));
    SR.f = keep;
    SR.views_page = -1;
}
