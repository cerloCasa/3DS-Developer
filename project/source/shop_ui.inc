// --- Negozio (fase 6) -----------------------------------------------------------
//
// Incluso da main.c: usa lo stato e le funzioni di disegno dell'app.
// Flusso fedele al prototipo: articolo -> Pokemon -> scelte -> conferma.
// La squadra resta fuori: il negozio lavora sui box del PC e della banca.

typedef enum { ST_ITEMS, ST_PICK, ST_STAT, ST_MOVE, ST_SLOT, ST_NATURE, ST_SPECIES, ST_GENDER, ST_CONFIRM } shop_step;

static const uint8_t FLOW[SI_COUNT][5] = {
    [SI_SELL] = {ST_PICK, ST_CONFIRM},
    [SI_EGG] = {ST_SPECIES, ST_GENDER, ST_NATURE, ST_CONFIRM},
    [SI_IV_UP] = {ST_PICK, ST_STAT, ST_CONFIRM},
    [SI_IV_DOWN] = {ST_PICK, ST_STAT, ST_CONFIRM},
    [SI_EV_UP] = {ST_PICK, ST_STAT, ST_CONFIRM},
    [SI_EV_DOWN] = {ST_PICK, ST_STAT, ST_CONFIRM},
    [SI_CANDY] = {ST_PICK, ST_CONFIRM},
    [SI_PACK] = {ST_PICK, ST_CONFIRM},
    [SI_MOVE] = {ST_PICK, ST_MOVE, ST_SLOT, ST_CONFIRM},
    [SI_NATURE] = {ST_PICK, ST_NATURE, ST_CONFIRM},
    [SI_SHINY] = {ST_PICK, ST_CONFIRM},
};

#define LEARN_MAX 96
#define PICK_BOXES UNBOUND_BOX_COUNT // box del PC nel negozio (il Preset e' in sola lettura)

static shop_cfg g_cfg;
static wallet g_wallet;
static bool g_wallet_ok;
static uint16_t g_coins;
static shop_ctx g_shop;

static struct {
    shop_step step;
    unsigned item, idx;  // articolo scelto e posizione nel suo flusso
    unsigned cur, scroll;
    int src;             // box mostrato nella scelta del Pokemon: 0..23 PC, poi banca
    // scelte
    bool picked;
    int psrc;
    unsigned pslot;
    uint8_t old[UNBOUND_BOX_SIZE];
    unsigned stat, nature, rep, egg_i;
    uint16_t move;
    char gender;
    uint16_t learn[LEARN_MAX];
    uint8_t learn_lv[LEARN_MAX];
    gbarom_move learn_info[LEARN_MAX];
    bool preview_ok;              // false = anteprima da ricalcolare
    uint8_t after[UNBOUND_BOX_SIZE]; // record dopo l'acquisto (passo di conferma)
    pke_levelup after_lu;
    bool learn_known[LEARN_MAX];
    unsigned nlearn;
    // griglia della scelta: quali Pokemon non possono usare l'articolo (cache)
    int bad_src, bad_item;
    bool bad[30];
    // elenco delle uova (dalla sessione)
    const egg_entry *eggs;
    unsigned neggs, eggs_unlocked;
} SH;

// --- Dati -----------------------------------------------------------------------

static bool src_bank(int src) { return src >= PICK_BOXES; }
static unsigned src_box(int src) { return src_bank(src) ? (unsigned)(src - PICK_BOXES) : (unsigned)src; }
static unsigned src_count(void) { return PICK_BOXES + (g_ses.bank ? g_ses.bank->box_count : 0); }

static const mon_view *src_mon(int src, unsigned slot) {
    return mon_at(src_bank(src) ? VIEW_BANK : VIEW_BOX, src_box(src), slot);
}

static bool src_raw(int src, unsigned slot, uint8_t *raw) {
    if (src_bank(src)) {
        if (!g_ses.bank || src_box(src) >= g_ses.bank->box_count || slot >= BANK_SLOTS) return false;
        const bank_slot *sl = &g_ses.bank->boxes[src_box(src)].slots[slot];
        if (!sl->present || sl->format != PK_FMT_UNBOUND_BOX) return false;
        memcpy(raw, sl->raw, UNBOUND_BOX_SIZE);
        return true;
    }
    return unbound_box_raw(&g_ses.save, src_box(src), slot, raw) && !unbound_box_slot_empty(raw);
}

static const char *src_name(int src, char *buf, size_t size) {
    if (src_bank(src)) snprintf(buf, size, "Banca · %s", bank_box_name(src_box(src)));
    else box_name(src_box(src), buf, size);
    return buf;
}

static void refresh_coins(void) {
    g_wallet_ok = g_wallet.load && wallet_read(&g_wallet, &g_coins);
    if (!g_wallet_ok) g_coins = 0;
}

static const char *monete(unsigned n) { return n == 1 ? "moneta" : "monete"; }

static const char *item_name(shop_item it, char *buf, size_t size) {
    switch (it) {
    case SI_SELL: return "Vendi";
    case SI_EGG: return "Uovo";
    case SI_IV_UP: return "IV +1";
    case SI_IV_DOWN: return "IV -1";
    case SI_EV_UP: snprintf(buf, size, "EV +%u", g_cfg.ev_amount); return buf;
    case SI_EV_DOWN: snprintf(buf, size, "EV -%u", g_cfg.ev_amount); return buf;
    case SI_CANDY: return "Caramella rara";
    case SI_PACK: snprintf(buf, size, "%u Caramelle", g_cfg.pack_count); return buf;
    case SI_MOVE: return "Mossa";
    case SI_NATURE: return "Natura";
    case SI_SHINY: return "Cromatico";
    default: return "?";
    }
}

static bool stat_item(shop_item it) { return it >= SI_IV_UP && it <= SI_EV_DOWN; }
static bool is_iv_item(shop_item it) { return it == SI_IV_UP || it == SI_IV_DOWN; }

static const egg_entry *cur_egg(void) { return SH.egg_i < SH.neggs ? &SH.eggs[SH.egg_i] : NULL; }

static unsigned egg_gender_threshold(unsigned species) {
    const gd_species *s = gd_species_get(&g_gd, species);
    return s ? s->gender : 255;
}

static const char *nature_fx(unsigned n, char *buf, size_t size) {
    static const char *const NS[5] = {"Att", "Dif", "Vel", "AtSp", "DfSp"};
    unsigned up = n / 5, dn = n % 5;
    if (up == dn) snprintf(buf, size, "neutra");
    else snprintf(buf, size, "+%s -%s", NS[up], NS[dn]);
    return buf;
}

// Applica l'articolo a una copia del record. lu: note sulle mosse (caramelle).
static pke_status apply_item(uint8_t *rec, shop_item it, unsigned stat, uint16_t move, unsigned rep, unsigned nature,
                             pke_levelup *lu) {
    pke_levelup tmp;
    if (!lu) lu = &tmp;
    switch (it) {
    case SI_IV_UP: return pke_iv(rec, stat, 1);
    case SI_IV_DOWN: return pke_iv(rec, stat, -1);
    case SI_EV_UP: return pke_ev(rec, stat, (int)g_cfg.ev_amount);
    case SI_EV_DOWN: return pke_ev(rec, stat, -(int)g_cfg.ev_amount);
    case SI_CANDY: return pke_level_up(rec, &g_gd, g_ses.has_rom ? &g_ses.rom : NULL, 1, lu);
    case SI_PACK: return pke_level_up(rec, &g_gd, g_ses.has_rom ? &g_ses.rom : NULL, g_cfg.pack_count, lu);
    case SI_MOVE: {
        uint16_t m[4];
        pke_moves(rec, m);
        unsigned slot = rep;
        for (unsigned k = 0; k < 4; k++)
            if (!m[k]) {
                slot = k;
                break;
            }
        return pke_set_move(rec, &g_ses.rom, slot, move);
    }
    case SI_NATURE: return pke_set_nature(rec, &g_gd, nature);
    case SI_SHINY: return pke_make_shiny(rec, &g_gd);
    default: return PKE_BAD_ARGS;
    }
}

// Mosse acquistabili con il livello a cui la specie le impara.
static void load_learnable(const uint8_t *rec) {
    SH.nlearn = g_ses.has_rom ? pke_learnable(rec, &g_ses.rom, SH.learn, LEARN_MAX) : 0;
    gbarom_learn ls[128];
    mon_view v;
    session_view_raw(&g_ses, rec, &v);
    unsigned n = g_ses.has_rom ? gbarom_learnset(&g_ses.rom, v.m.species, ls, 128) : 0;
    for (unsigned i = 0; i < SH.nlearn; i++) {
        SH.learn_known[i] = gbarom_move_info(&g_ses.rom, SH.learn[i], &SH.learn_info[i]);
        SH.learn_lv[i] = 0;
        for (unsigned j = 0; j < n; j++)
            if (ls[j].move == SH.learn[i]) {
                SH.learn_lv[i] = ls[j].level;
                break;
            }
    }
}

// Motivo per cui l'articolo non si puo' usare sul Pokemon (NULL = si puo').
static const char *unusable(shop_item it, int src, unsigned slot) {
    uint8_t r[UNBOUND_BOX_SIZE];
    if (!src_raw(src, slot, r)) return "Slot vuoto";
    if (it == SI_SELL) return NULL;
    if (pke_is_egg(r)) return "È un uovo: aspetta la schiusa";
    if (stat_item(it)) {
        for (unsigned s = 0; s < 6; s++) {
            uint8_t c[UNBOUND_BOX_SIZE];
            memcpy(c, r, sizeof(c));
            if (apply_item(c, it, s, 0, 0, 0, NULL) == PKE_OK) return NULL;
        }
        return it == SI_IV_UP ? "IV già tutti a 31" : it == SI_IV_DOWN ? "IV già tutti a 0"
             : it == SI_EV_UP ? "EV al massimo" : "Nessun EV da togliere";
    }
    if ((it == SI_CANDY || it == SI_PACK || it == SI_MOVE) && !g_ses.has_rom) return "Serve la ROM .gba";
    if ((it == SI_CANDY || it == SI_PACK) && pke_level(r, &g_gd) >= 100) return "Già al livello 100";
    if (it == SI_MOVE) {
        uint16_t tmp[LEARN_MAX];
        if (!pke_learnable(r, &g_ses.rom, tmp, LEARN_MAX)) return "Conosce già tutte le sue mosse";
    }
    if (it == SI_SHINY && pke_is_shiny(r)) return "È già cromatico";
    return NULL;
}

static unsigned price_now(void) {
    shop_item it = (shop_item)SH.item;
    if (it == SI_EGG) return cur_egg() ? shop_egg_price(&g_cfg, cur_egg()->family_bst) : 0;
    if (it == SI_SELL) {
        const mon_view *v = SH.picked ? src_mon(SH.psrc, SH.pslot) : NULL;
        return v ? session_sell_price(&g_ses, &g_cfg, &v->m).total : 0;
    }
    return shop_item_price(&g_cfg, it);
}

// Gli uova si chiedono alla sessione solo quando servono (scansione della ROM).
static void load_eggs(void) {
    if (SH.eggs) return;
    busy("Preparazione delle uova...");
    SH.eggs = session_egg_list(&g_ses, &SH.neggs);
    SH.eggs_unlocked = 0;
    for (unsigned i = 0; i < SH.neggs; i++) SH.eggs_unlocked += SH.eggs[i].unlocked_by != 0;
    S.toast[0] = 0;
}

// --- Passi ------------------------------------------------------------------------

static bool step_skipped(shop_step st) {
    if (st == ST_GENDER) {
        const egg_entry *e = cur_egg();
        unsigned g = e ? egg_gender_threshold(e->species) : 255;
        if (g == 255 || g == 0 || g == 254) {
            SH.gender = g == 255 ? 'N' : g == 0 ? 'M' : 'F';
            return true;
        }
        return false;
    }
    if (st == ST_SLOT) {
        uint16_t m[4];
        pke_moves(SH.old, m);
        return !SH.picked || !m[0] || !m[1] || !m[2] || !m[3];
    }
    return false;
}

static void enter_step(shop_step st) {
    SH.step = st;
    SH.scroll = 0;
    SH.cur = 0;
    if (st == ST_PICK) SH.cur = SH.picked ? SH.pslot : 0;
    if (st == ST_NATURE) {
        if (SH.item == SI_NATURE && SH.picked) {
            mon_view v;
            session_view_raw(&g_ses, SH.old, &v);
            SH.cur = pk_nature(&v.m);
        } else {
            SH.cur = SH.nature;
        }
    }
    if (st == ST_SPECIES) {
        SH.cur = SH.egg_i;
        SH.scroll = SH.cur / 6 > 2 ? SH.cur / 6 - 2 : 0;
    }
    if (st == ST_GENDER) SH.cur = SH.gender == 'F';
    if (st == ST_CONFIRM && SH.picked && SH.item != SI_SELL) {
        memcpy(SH.after, SH.old, sizeof(SH.after));
        memset(&SH.after_lu, 0, sizeof(SH.after_lu));
        apply_item(SH.after, (shop_item)SH.item, SH.stat, SH.move, SH.rep, SH.nature, &SH.after_lu);
    }
}

static void shop_next(void) {
    const uint8_t *f = FLOW[SH.item];
    do SH.idx++;
    while (f[SH.idx] != ST_CONFIRM && step_skipped((shop_step)f[SH.idx]));
    enter_step((shop_step)f[SH.idx]);
}

static void shop_reset(void) {
    SH.step = ST_ITEMS;
    SH.cur = SH.item;
    SH.picked = false;
}

static void shop_back(void) {
    if (SH.step == ST_ITEMS) {
        close_save();
        return;
    }
    const uint8_t *f = FLOW[SH.item];
    int i = (int)SH.idx - 1;
    while (i >= 0 && step_skipped((shop_step)f[i])) i--;
    if (i < 0) {
        shop_reset();
        return;
    }
    SH.idx = (unsigned)i;
    enter_step((shop_step)f[i]);
    if (SH.step == ST_PICK) {
        // Torna sul Pokemon scelto, da scegliere di nuovo.
        SH.picked = false;
        SH.src = SH.psrc;
        SH.cur = SH.pslot;
    }
}

static void shop_enter(void) {
    SH.bad_src = -1; // i box possono essere cambiati nelle altre viste
    refresh_coins();
    shop_reset();
}

// Geometria: numero di elementi e colonne del passo.
static void step_geom(unsigned *n, unsigned *cols) {
    *cols = 1;
    *n = 0;
    switch (SH.step) {
    case ST_ITEMS: *n = SI_COUNT, *cols = 3; break;
    case ST_PICK: *n = 30, *cols = 6; break;
    case ST_STAT: *n = 6, *cols = 3; break;
    case ST_NATURE: *n = 25, *cols = 5; break;
    case ST_SPECIES: *n = SH.neggs, *cols = 6; break;
    case ST_GENDER: *n = 2, *cols = 2; break;
    case ST_MOVE: *n = SH.nlearn, *cols = 2; break;
    case ST_SLOT: *n = 4, *cols = 2; break;
    default: break;
    }
}

static void change_src(int d) {
    int n = (int)src_count();
    SH.src = ((SH.src + d) % n + n) % n;
}

#define MOVE_ROWS 6
#define SPECIES_ROWS 5

static void keep_visible(void) {
    unsigned rows = SH.step == ST_MOVE ? MOVE_ROWS : SH.step == ST_SPECIES ? SPECIES_ROWS : 0;
    if (!rows) return;
    unsigned c = SH.step == ST_MOVE ? 2 : 6, row = SH.cur / c;
    if (row < SH.scroll) SH.scroll = row;
    if (row >= SH.scroll + rows) SH.scroll = row - rows + 1;
}

static void shop_move(int dx, int dy) {
    unsigned n, c;
    step_geom(&n, &c);
    if (!n) return;
    int rows = (int)((n + c - 1) / c);
    int x = (int)(SH.cur % c) + dx, y = (int)(SH.cur / c) + dy;
    if (SH.step == ST_PICK && (x < 0 || x >= (int)c)) change_src(x < 0 ? -1 : 1);
    x = (x + (int)c) % (int)c;
    y = (y + rows) % rows;
    unsigned i = (unsigned)(y * (int)c + x);
    SH.cur = i < n ? i : n - 1;
    keep_visible();
}

// --- Acquisto -----------------------------------------------------------------------

static void after_commit(bool bank, unsigned box, unsigned slot) {
    SH.bad_src = -1;
    SH.preview_ok = false;
    if (bank) session_bank_changed(&g_ses);
    else session_reload_box_slot(&g_ses, box, slot);
    refresh_coins();
}

static void shop_buy(void) {
    shop_item it = (shop_item)SH.item;
    char nm[24], who[PK_NAME_MAX];
    refresh_coins();
    if (!g_wallet_ok) {
        toast("Monete di gioco non accessibili");
        return;
    }
    shop_status st;
    unsigned price = price_now();
    if (it == SI_EGG) {
        const egg_entry *e = cur_egg();
        unsigned box, slot;
        if (!e) return;
        if (!unbound_pc_find_free(&g_ses.save, &box, &slot)) {
            toast("Il PC è pieno");
            return;
        }
        pke_trainer t;
        pke_trainer_from_save(&g_ses.save, &t);
        uint8_t rec[UNBOUND_BOX_SIZE];
        pke_status ps = pke_egg_build(rec, &g_gd, &g_ses.rom, &t, e->species, SH.gender, SH.nature,
                                      (uint32_t)svcGetSystemTick() ^ (uint32_t)osGetTime());
        if (ps != PKE_OK) {
            toast("%s", pke_status_str(ps));
            return;
        }
        busy("Salvataggio in corso...");
        st = shop_commit(&g_shop, false, box, slot, NULL, rec, -(int)price);
        S.toast[0] = 0;
        after_commit(false, box, slot);
        if (st == SHOP_OK) {
            char bn[16];
            toast("Uovo di %s nel %s, posto %u. -%u, ne restano %u", gd_species_name(&g_gd, e->species),
                  box_name(box, bn, sizeof(bn)), slot + 1, price, g_coins);
            shop_reset();
        } else {
            toast("%s", shop_status_str(&g_shop, st));
        }
        return;
    }

    bool bank = src_bank(SH.psrc);
    unsigned box = src_box(SH.psrc), slot = SH.pslot;
    const mon_view *v = src_mon(SH.psrc, slot);
    snprintf(who, sizeof(who), "%s", v ? mon_name(v) : "Pokémon");
    uint8_t neu[UNBOUND_BOX_SIZE];
    pke_levelup lu = {0};
    int delta;
    if (it == SI_SELL) {
        delta = (int)price;
    } else {
        memcpy(neu, SH.old, sizeof(neu));
        pke_status ps = apply_item(neu, it, SH.stat, SH.move, SH.rep, SH.nature, &lu);
        if (ps != PKE_OK) {
            toast("%s", pke_status_str(ps));
            return;
        }
        delta = -(int)price;
    }
    busy("Salvataggio in corso...");
    st = shop_commit(&g_shop, bank, box, slot, SH.old, it == SI_SELL ? NULL : neu, delta);
    S.toast[0] = 0;
    after_commit(bank, box, slot);
    if (st != SHOP_OK) {
        toast("%s", shop_status_str(&g_shop, st));
        if (st == SHOP_MON || st == SHOP_PENDING) shop_reset();
        return;
    }
    if (it == SI_SELL) toast("Venduto %s: +%u %s. Ora ne hai %u", who, price, monete(price), g_coins);
    else if (lu.nskipped)
        toast("%s su %s: fatto. %s: mosse piene, si compra con Mossa", item_name(it, nm, sizeof(nm)), who,
              gd_move_name(&g_gd, lu.skipped[0]));
    else toast("%s su %s: fatto. -%u, ne restano %u", item_name(it, nm, sizeof(nm)), who, price, g_coins);
    // Si resta sullo stesso Pokemon, pronti per il prossimo acquisto.
    SH.picked = false;
    SH.idx = 0;
    enter_step(ST_PICK);
    SH.src = bank ? PICK_BOXES + (int)box : (int)box;
    SH.cur = slot;
}

static void shop_choose(void) {
    shop_item it = (shop_item)SH.item;
    switch (SH.step) {
    case ST_ITEMS: {
        shop_item p = (shop_item)SH.cur;
        char nm[24];
        if (!g_wallet_ok) {
            toast("Monete di gioco non accessibili");
            return;
        }
        if (p != SI_SELL && g_coins < shop_item_min_price(&g_cfg, p)) {
            toast("%s: servono almeno %u monete, ne hai %u", item_name(p, nm, sizeof(nm)),
                  shop_item_min_price(&g_cfg, p), g_coins);
            return;
        }
        if (p == SI_EGG) {
            unsigned b, s;
            if (!g_ses.has_rom) {
                toast("Le uova richiedono la ROM .gba accanto al salvataggio");
                return;
            }
            if (!unbound_pc_find_free(&g_ses.save, &b, &s)) {
                toast("Il PC è pieno: libera un posto prima di comprare un uovo");
                return;
            }
            load_eggs();
            if (!SH.neggs) {
                toast("Nessun uovo disponibile");
                return;
            }
        }
        SH.item = SH.cur;
        SH.picked = false;
        SH.idx = (unsigned)-1;
        if (FLOW[SH.item][0] == ST_PICK && SH.src >= (int)src_count()) SH.src = 0;
        shop_next();
        return;
    }
    case ST_PICK: {
        const char *why = unusable(it, SH.src, SH.cur);
        if (why) {
            toast("%s", why);
            return;
        }
        SH.picked = true;
        SH.preview_ok = false;
        SH.psrc = SH.src;
        SH.pslot = SH.cur;
        src_raw(SH.src, SH.cur, SH.old);
        if (it == SI_MOVE) load_learnable(SH.old);
        break;
    }
    case ST_STAT: {
        uint8_t c[UNBOUND_BOX_SIZE];
        memcpy(c, SH.old, sizeof(c));
        if (apply_item(c, it, SH.cur, 0, 0, 0, NULL) != PKE_OK) {
            toast("Su questa statistica non cambierebbe nulla");
            return;
        }
        SH.stat = SH.cur;
        break;
    }
    case ST_MOVE: SH.move = SH.learn[SH.cur]; break;
    case ST_SLOT: SH.rep = SH.cur; break;
    case ST_NATURE: {
        if (it == SI_NATURE) {
            mon_view v;
            session_view_raw(&g_ses, SH.old, &v);
            if (pk_nature(&v.m) == SH.cur) {
                toast("È già la sua natura");
                return;
            }
        }
        SH.nature = SH.cur;
        break;
    }
    case ST_SPECIES: {
        const egg_entry *e = &SH.eggs[SH.cur];
        if (!e->unlocked_by) {
            toast("Famiglia non ancora catturata: cattura un Pokémon di questa famiglia");
            return;
        }
        unsigned p = shop_egg_price(&g_cfg, e->family_bst);
        if (g_coins < p) {
            toast("Uovo di %s: servono %u monete, ne hai %u", gd_species_name(&g_gd, e->species), p, g_coins);
            return;
        }
        SH.egg_i = SH.cur;
        break;
    }
    case ST_GENDER: SH.gender = SH.cur ? 'F' : 'M'; break;
    case ST_CONFIRM: shop_buy(); return;
    }
    shop_next();
}

// --- Icone degli articoli (disegni originali con le primitive) ----------------------

static void draw_coin(float x, float y, float s) {
    float r = s / 2, cx = x + r, cy = y + r;
    C2D_DrawCircleSolid(cx, cy, 0, r, C2D_Color32(0x8a, 0x5a, 0x00, 0xff));
    C2D_DrawCircleSolid(cx, cy, 0, r * .86f, COL_GOLD);
    C2D_DrawCircleSolid(cx, cy, 0, r * .68f, C2D_Color32(0xc9, 0x93, 0x16, 0xff));
    C2D_DrawCircleSolid(cx, cy, 0, r * .58f, COL_GOLD);
    u32 paw = C2D_Color32(0x8a, 0x5a, 0x00, 0xff);
    C2D_DrawEllipseSolid(cx - r * .24f, cy + r * .02f, 0, r * .48f, r * .58f, paw);
    C2D_DrawCircleSolid(cx - r * .26f, cy - r * .27f, 0, r * .1f, paw);
    C2D_DrawCircleSolid(cx, cy - r * .36f, 0, r * .11f, paw);
    C2D_DrawCircleSolid(cx + r * .26f, cy - r * .27f, 0, r * .1f, paw);
}

static void draw_egg(float x, float y, float w, float h) {
    C2D_DrawEllipseSolid(x, y, 0, w, h, C2D_Color32(0x8a, 0x7a, 0x58, 0xff));
    C2D_DrawEllipseSolid(x + w * .04f, y + h * .03f, 0, w * .92f, h * .94f, C2D_Color32(0xf4, 0xec, 0xd6, 0xff));
    u32 g = C2D_Color32(0x7c, 0xc4, 0x7c, 0xff);
    C2D_DrawCircleSolid(x + w * .30f, y + h * .36f, 0, w * .11f, g);
    C2D_DrawCircleSolid(x + w * .66f, y + h * .58f, 0, w * .13f, g);
    C2D_DrawCircleSolid(x + w * .62f, y + h * .22f, 0, w * .07f, g);
    C2D_DrawCircleSolid(x + w * .30f, y + h * .72f, 0, w * .08f, g);
    C2D_DrawEllipseSolid(x + w * .2f, y + h * .1f, 0, w * .16f, h * .2f, C2D_Color32(0xff, 0xff, 0xff, 0x8c));
}

static void draw_badge(float x, float y, float s, u32 bg, const char *txt) {
    draw_rrect(x + s * .04f, y + s * .04f, s * .92f, s * .92f, s * .25f, bg);
    float px = s * (strlen(txt) > 2 ? .38f : .5f);
    draw_text(x + s / 2, y + s / 2 - px * .62f, px, COL_TEXT, ALIGN_CENTER, 0, txt);
}

static void draw_candy(float x, float y, float s, unsigned n) {
    u32 wrap = C2D_Color32(0xb4, 0x8a, 0xe8, 0xff), body = C2D_Color32(0x8f, 0x5a, 0xd8, 0xff);
    C2D_DrawTriangle(x + s * .06f, y + s * .31f, wrap, x + s * .31f, y + s * .5f, wrap, x + s * .06f, y + s * .69f, wrap, 0);
    C2D_DrawTriangle(x + s * .94f, y + s * .31f, wrap, x + s * .69f, y + s * .5f, wrap, x + s * .94f, y + s * .69f, wrap, 0);
    C2D_DrawEllipseSolid(x + s * .23f, y + s * .28f, 0, s * .54f, s * .44f, body);
    C2D_DrawEllipseSolid(x + s * .36f, y + s * .36f, 0, s * .26f, s * .08f, C2D_Color32(0xe3, 0xd0, 0xff, 0xff));
    if (n > 1) {
        C2D_DrawCircleSolid(x + s * .77f, y + s * .77f, 0, s * .22f, COL_GOLD);
        C2D_DrawCircleSolid(x + s * .77f, y + s * .77f, 0, s * .18f, COL_NAVY);
        char t[12];
        snprintf(t, sizeof(t), "%u", n);
        float px = s * .3f;
        draw_text(x + s * .77f, y + s * .77f - px * .62f, px, COL_GOLD, ALIGN_CENTER, 0, t);
    }
}

static void draw_scroll(float x, float y, float s) {
    draw_rrect(x + s * .17f, y + s * .1f, s * .66f, s * .8f, s * .08f, C2D_Color32(0x7a, 0x6a, 0x48, 0xff));
    draw_rrect(x + s * .2f, y + s * .13f, s * .6f, s * .74f, s * .06f, C2D_Color32(0xe8, 0xe2, 0xcf, 0xff));
    u32 l = C2D_Color32(0x7a, 0x6a, 0x48, 0xff);
    for (int i = 0; i < 3; i++)
        draw_rrect(x + s * .31f, y + s * (.31f + i * .17f), s * (i == 2 ? .24f : .38f), s * .06f, s * .03f, l);
}

static void draw_leaf(float x, float y, float s) {
    u32 c = C2D_Color32(0x4f, 0xae, 0x4f, 0xff), d = C2D_Color32(0x24, 0x5a, 0x24, 0xff);
    // Foglia a mandorla inclinata: due triangoli fra la punta in alto a destra e il picciolo.
    float ax = x + s * .86f, ay = y + s * .14f, bx = x + s * .16f, by = y + s * .84f;
    C2D_DrawTriangle(ax, ay, c, bx, by, c, x + s * .22f, y + s * .3f, c, 0);
    C2D_DrawTriangle(ax, ay, c, bx, by, c, x + s * .7f, y + s * .78f, c, 0);
    C2D_DrawLine(bx + s * .04f, by - s * .04f, d, ax - s * .1f, ay + s * .1f, d, s * .05f, 0);
}

static void draw_sparkle(float x, float y, float s) {
    float cx = x + s / 2, cy = y + s / 2, r = s * .46f, k = s * .12f;
    u32 c = COL_GOLD;
    C2D_DrawTriangle(cx, cy - r, c, cx - k, cy, c, cx + k, cy, c, 0);
    C2D_DrawTriangle(cx, cy + r, c, cx - k, cy, c, cx + k, cy, c, 0);
    C2D_DrawTriangle(cx - r, cy, c, cx, cy - k, c, cx, cy + k, c, 0);
    C2D_DrawTriangle(cx + r, cy, c, cx, cy - k, c, cx, cy + k, c, 0);
    C2D_DrawCircleSolid(x + s * .8f, y + s * .2f, 0, s * .07f, COL_TEXT);
}

static void draw_item_glyph(shop_item it, float x, float y, float s) {
    char t[8];
    switch (it) {
    case SI_SELL:
        draw_coin(x + s * .1f, y + s * .18f, s * .74f);
        C2D_DrawCircleSolid(x + s * .79f, y + s * .21f, 0, s * .19f, COL_GREEN);
        draw_rect(x + s * .79f - s * .09f, y + s * .21f - s * .03f, s * .18f, s * .06f, COL_TEXT);
        draw_rect(x + s * .79f - s * .03f, y + s * .21f - s * .09f, s * .06f, s * .18f, COL_TEXT);
        break;
    case SI_EGG: draw_egg(x + s * .14f, y + s * .02f, s * .72f, s * .96f); break;
    case SI_IV_UP: draw_badge(x, y, s, C2D_Color32(0x1f, 0xa3, 0xb8, 0xff), "+1"); break;
    case SI_IV_DOWN: draw_badge(x, y, s, C2D_Color32(0x14, 0x69, 0x7a, 0xff), "-1"); break;
    case SI_EV_UP:
        snprintf(t, sizeof(t), "+%u", g_cfg.ev_amount);
        draw_badge(x, y, s, C2D_Color32(0xc9, 0x8c, 0x12, 0xff), t);
        break;
    case SI_EV_DOWN:
        snprintf(t, sizeof(t), "-%u", g_cfg.ev_amount);
        draw_badge(x, y, s, C2D_Color32(0x7a, 0x5a, 0x10, 0xff), t);
        break;
    case SI_CANDY: draw_candy(x, y, s, 1); break;
    case SI_PACK: draw_candy(x, y, s, g_cfg.pack_count); break;
    case SI_MOVE: draw_scroll(x, y, s); break;
    case SI_NATURE: draw_leaf(x, y, s); break;
    case SI_SHINY: draw_sparkle(x, y, s); break;
    default: break;
    }
}

// Testo "[moneta] N": ritorna la larghezza.
static float coin_text(float x, float y, float px, u32 color, const char *s) {
    float cs = px * .95f;
    draw_coin(x, y + px * .17f, cs);
    return cs + 2 + draw_text(x + cs + 2, y, px, color, ALIGN_LEFT, 0, s);
}

static float coin_text_width(float px, const char *s) { return px * .95f + 2 + draw_text_width(px, s); }

// Testo a capo sulle parole. Ritorna la y dopo l'ultima riga.
static float draw_wrap(float x, float y, float px, u32 color, float max_w, const char *s) {
    char line[160];
    size_t n = 0;
    const char *p = s;
    while (*p) {
        const char *w = p;
        while (*p && *p != ' ') p++;
        size_t wl = (size_t)(p - w);
        char cand[160];
        snprintf(cand, sizeof(cand), "%.*s%s%.*s", (int)n, line, n ? " " : "", (int)wl, w);
        if (n && draw_text_width(px, cand) > max_w) {
            draw_text(x, y, px, color, ALIGN_LEFT, max_w, line);
            y += px * 1.25f;
            snprintf(line, sizeof(line), "%.*s", (int)wl, w);
        } else {
            snprintf(line, sizeof(line), "%s", cand);
        }
        n = strlen(line);
        while (*p == ' ') p++;
    }
    if (n) {
        draw_text(x, y, px, color, ALIGN_LEFT, max_w, line);
        y += px * 1.25f;
    }
    return y;
}

// --- Schermo superiore -----------------------------------------------------------------

// Barra superiore: salvataggio a sinistra, "Negozio · [moneta] N" a destra,
// con un'etichetta facoltativa (anteprima, motivo per cui non si puo' usare...).
static void shop_top_bar(const char *chip_text, bool gold) {
    top_bar("", NULL, NULL);
    float ty = vcenter(0, BAR_H, T_S), x = TOP_W - 8;
    if (g_wallet_ok) {
        char num[8];
        snprintf(num, sizeof(num), "%u", g_coins);
        x -= coin_text_width(T_S, num);
        coin_text(x, ty, T_S, COL_GOLD, num);
        x -= draw_text(x, ty, T_S, COL_MUTED, ALIGN_RIGHT, 0, "Negozio · ");
    } else {
        x -= draw_text(x, ty, T_S, COL_RED, ALIGN_RIGHT, 0, "Monete di gioco non accessibili");
    }
    if (chip_text) {
        float cw = draw_text_width(T_XS, chip_text) + 12;
        chip(x - 6 - cw, 4, chip_text, gold, ALIGN_LEFT);
    }
}

static void wallet_row(float y, bool tip) {
    const float x = 16, w = TOP_W - 32;
    char t[80];
    if (!g_wallet_ok) {
        draw_text(x, y, T_S, COL_RED, ALIGN_LEFT, w, "Monete di gioco non accessibili");
        return;
    }
    draw_coin(x, y + 1, 12);
    snprintf(t, sizeof(t), "%u/%u%s", g_coins, COINS_MAX, tip ? " · camminando ne guadagni fino a 10 al giorno" : "");
    float tw = draw_text_width(T_S, t);
    meter(x + 18, y + 4.5f, w - 18 - tw - 10, g_coins / (float)COINS_MAX, COL_GOLD);
    draw_text(x + w, y, T_S, COL_MUTED, ALIGN_RIGHT, 0, t);
}

static void tiers_text(const uint16_t *prices, char *out, size_t size) {
    size_t n = 0;
    out[0] = 0;
    for (unsigned i = 0; i <= g_cfg.nlimits && n < size; i++) {
        char r[24];
        if (i == 0) snprintf(r, sizeof(r), "<%u", g_cfg.limits[0]);
        else if (i == g_cfg.nlimits) snprintf(r, sizeof(r), ">=%u", g_cfg.limits[i - 1]);
        else snprintf(r, sizeof(r), "%u-%u", g_cfg.limits[i - 1], g_cfg.limits[i] - 1);
        n += snprintf(out + n, size - n, "%s%s → %u", i ? " · " : "", r, prices[i]);
    }
}

static unsigned item_text(shop_item it, const char **desc, char rules[4][200]) {
    unsigned n = 0;
    char tt[100];
    switch (it) {
    case SI_SELL:
        *desc = "Vendi un Pokémon del PC o della banca: esce per sempre e le monete entrano subito.";
        tiers_text(g_cfg.sell, tt, sizeof(tt));
        snprintf(rules[n++], 200, "Base dal totale delle statistiche: %s", tt);
        snprintf(rules[n++], 200, "+%u ogni %u IV perfetti · +%u se cromatico", g_cfg.bonus_iv, g_cfg.iv_every,
                 g_cfg.bonus_shiny);
        snprintf(rules[n++], 200, "Non dalla squadra");
        snprintf(rules[n++], 200, "Bloccata se supereresti %u monete", COINS_MAX);
        break;
    case SI_EGG:
        *desc = "Scegli specie, genere e natura. Tutto il resto si compra dopo la schiusa.";
        tiers_text(g_cfg.egg, tt, sizeof(tt));
        snprintf(rules[n++], 200, "Prezzo dall'evoluzione più forte: %s", tt);
        snprintf(rules[n++], 200, "IV casuali, EV a zero, mai cromatico");
        snprintf(rules[n++], 200, "Va nel primo posto libero del PC");
        break;
    case SI_IV_UP: *desc = "Alza di 1 l'IV di una statistica."; snprintf(rules[n++], 200, "Massimo 31"); break;
    case SI_IV_DOWN:
        *desc = "Abbassa di 1 l'IV di una statistica.";
        snprintf(rules[n++], 200, "Minimo 0");
        snprintf(rules[n++], 200, "Utile per la Velocità bassa o l'Attacco minimo");
        break;
    case SI_EV_UP:
        *desc = "Aggiunge EV a una statistica.";
        snprintf(rules[n++], 200, "+%u, massimo 252 per statistica e 510 in totale", g_cfg.ev_amount);
        break;
    case SI_EV_DOWN:
        *desc = "Toglie EV da una statistica.";
        snprintf(rules[n++], 200, "-%u, minimo 0", g_cfg.ev_amount);
        snprintf(rules[n++], 200, "Per ridistribuire gli EV");
        break;
    case SI_CANDY:
        *desc = "Il Pokémon sale di 1 livello.";
        snprintf(rules[n++], 200, "Impara le mosse di quel livello se ha posti liberi");
        snprintf(rules[n++], 200, "Le evoluzioni avvengono nel gioco, come sempre");
        break;
    case SI_PACK: {
        static char d[64];
        snprintf(d, sizeof(d), "Il Pokémon sale di %u livelli, fino a 100.", g_cfg.pack_count);
        *desc = d;
        unsigned single = g_cfg.pack_count * g_cfg.candy;
        if (g_cfg.pack < single)
            snprintf(rules[n++], 200, "Risparmi %u monete rispetto a %u Caramelle rare", single - g_cfg.pack,
                     g_cfg.pack_count);
        else snprintf(rules[n++], 200, "Costa come %u Caramelle rare comprate una alla volta, o di più", g_cfg.pack_count);
        break;
    }
    case SI_MOVE:
        *desc = "Insegna una mossa che la specie impara salendo di livello, anche di un livello già passato o non "
                "ancora raggiunto.";
        snprintf(rules[n++], 200, "Se le mosse sono 4, scegli quale dimenticare");
        break;
    case SI_NATURE:
        *desc = "Cambia la natura.";
        snprintf(rules[n++], 200, "Genere, abilità e cromatico restano uguali");
        break;
    case SI_SHINY:
        *desc = "Rende cromatico il Pokémon.";
        snprintf(rules[n++], 200, "Natura, genere e abilità restano uguali");
        break;
    default: *desc = ""; break;
    }
    return n;
}

static void top_item(shop_item it) {
    shop_top_bar(NULL, false);
    draw_item_glyph(it, 23, BAR_H + 14, 76);
    const float x = 120, w = TOP_W - x - 16;
    char nm[24], t[48];
    float y = BAR_H + 10;
    draw_text(x, y, T_XL + 3, COL_TEXT, ALIGN_LEFT, w, item_name(it, nm, sizeof(nm)));
    y += 28;
    if (it == SI_SELL) {
        unsigned mn = 0xFFFF;
        for (unsigned i = 0; i <= g_cfg.nlimits; i++)
            if (g_cfg.sell[i] < mn) mn = g_cfg.sell[i];
        snprintf(t, sizeof(t), "Ricevi da %u a %u monete", mn, shop_sell_max(&g_cfg));
        draw_text(x, y, T_L, COL_GREEN, ALIGN_LEFT, w, t);
    } else if (it == SI_EGG) {
        char a[8], b[8];
        snprintf(a, sizeof(a), "%u", shop_egg_min(&g_cfg));
        snprintf(b, sizeof(b), "%u", shop_egg_max(&g_cfg));
        float xx = x + draw_text(x, y, T_L, COL_TEXT, ALIGN_LEFT, 0, "Da ");
        xx += coin_text(xx, y, T_L, COL_GOLD, a);
        xx += draw_text(xx, y, T_L, COL_TEXT, ALIGN_LEFT, 0, " a ");
        coin_text(xx, y, T_L, COL_GOLD, b);
    } else {
        snprintf(t, sizeof(t), "%u", shop_item_price(&g_cfg, it));
        float xx = x + draw_text(x, y, T_L, COL_TEXT, ALIGN_LEFT, 0, "Prezzo ");
        coin_text(xx, y, T_L, COL_GOLD, t);
    }
    y += 22;
    const char *desc;
    char rules[4][200];
    unsigned nr = item_text(it, &desc, rules);
    y = draw_wrap(x, y, T_S, COL_MUTED, w, desc) + 4;
    for (unsigned i = 0; i < nr; i++) {
        draw_text(x + 2, y, T_S, COL_MUTED, ALIGN_LEFT, 0, "·");
        y = draw_wrap(x + 12, y, T_S, COL_TEXT, w - 12, rules[i]) + 2;
    }
    if (it != SI_SELL && g_wallet_ok && g_coins < shop_item_min_price(&g_cfg, it))
        draw_text(x, y + 2, T_S, COL_RED, ALIGN_LEFT, w, "Non hai abbastanza monete.");
    wallet_row(SCR_H - 22, true);
}

static void top_species(const egg_entry *e) {
    shop_top_bar(NULL, false);
    const float hx = 16, x = 120, w = TOP_W - x - 16;
    const char *name = gd_species_name(&g_gd, e->species);
    const uint8_t *t = e->types;
    float y = BAR_H + 10;
    if (!e->unlocked_by) {
        draw_rrect(hx + 6, y + 4, 80, 80, 40, C2D_Color32(0xff, 0xff, 0xff, 0x10));
        draw_mon_dark(hx + 6, y + 4, 80, 80, e->species, MON_FRONT);
        draw_text(x, y, T_XL + 3, COL_TEXT, ALIGN_LEFT, w, "???");
        y += 30;
        draw_text(x, y, T_S, COL_MUTED, ALIGN_LEFT, w, "Non ancora catturato.");
        draw_wrap(x, y + 18, T_S, COL_MUTED, w,
                  "Cattura nel gioco un Pokémon di questa famiglia: appena risulta catturato nel Pokédex, l'uovo si "
                  "sblocca qui.");
        wallet_row(SCR_H - 22, false);
        return;
    }
    unsigned price = shop_egg_price(&g_cfg, e->family_bst);
    draw_mon(hx + 6, y + 4, 80, 80, (disc_inset){.1f, .1f, .1f}, e->species, t, false, MON_FRONT, name);
    char p[8];
    snprintf(p, sizeof(p), "%u", price);
    float pw = coin_text_width(T_XL, p);
    coin_text(hx + 46 - pw / 2, y + 90, T_XL, COL_GOLD, p);
    if (g_coins < price) draw_text(hx + 46, y + 114, T_XS, COL_RED, ALIGN_CENTER, 0, "monete insufficienti");

    char h[48];
    snprintf(h, sizeof(h), "Uovo di %s", name);
    draw_text(x, y, T_XL + 3, COL_TEXT, ALIGN_LEFT, w, h);
    y += 28;
    bool two = t[0] != t[1];
    draw_type_icon(x, y, t[0], ICON_TYPE18);
    if (two) draw_type_icon(x + 22, y, t[1], ICON_TYPE18);
    y += 22;
    char why[64];
    snprintf(why, sizeof(why), "Sbloccato da: %s", gd_species_name(&g_gd, e->unlocked_by));
    draw_text(x, y, T_S, COL_MUTED, ALIGN_LEFT, w, why);
    y += 18;
    gbarom_breeding b;
    if (gbarom_species_breeding(&g_ses.rom, e->species, &b)) {
        unsigned tot = 0;
        for (int i = 0; i < 6; i++) {
            char n[8];
            tot += b.base[i];
            draw_text(x, y, T_S, COL_MUTED, ALIGN_LEFT, 0, STAT_NAMES[i]);
            u32 c = b.base[i] < 60 ? C2D_Color32(0xe8, 0x74, 0x3b, 0xff) : b.base[i] < 90 ? COL_GOLD : COL_GREEN;
            meter(x + 40, y + 4.5f, w - 74, b.base[i] / 160.0f, c);
            snprintf(n, sizeof(n), "%u", b.base[i]);
            draw_text(x + w, y, T_S, COL_TEXT, ALIGN_RIGHT, 0, n);
            y += 14;
        }
        char n[8];
        snprintf(n, sizeof(n), "%u", tot);
        draw_text(x, y, T_S, COL_MUTED, ALIGN_LEFT, 0, "Totale");
        draw_text(x + w, y, T_S, COL_TEXT, ALIGN_RIGHT, 0, n);
    }
    wallet_row(SCR_H - 22, false);
}

// Scheda dell'uovo in anteprima (genere e natura sotto il cursore).
static void top_egg(char gender, unsigned nature) {
    shop_top_bar("anteprima", true);
    const egg_entry *e = cur_egg();
    if (!e) return;
    static uint8_t rec[UNBOUND_BOX_SIZE];
    static unsigned rec_sp;
    if (rec_sp != e->species) {
        // Solo per le mosse iniziali: genere e natura non le cambiano.
        pke_trainer tr;
        pke_trainer_from_save(&g_ses.save, &tr);
        unsigned g = egg_gender_threshold(e->species);
        char gg = g == 255 ? 'N' : g == 254 ? 'F' : 'M';
        if (pke_egg_build(rec, &g_gd, &g_ses.rom, &tr, e->species, gg, 0, 1) != PKE_OK) memset(rec, 0, sizeof(rec));
        rec_sp = e->species;
    }
    const char *sp = gd_species_name(&g_gd, e->species);
    const uint8_t *t = e->types;
    const float cx = 86;
    draw_egg(cx - 26, 30, 52, 64);
    draw_text(cx, 98, T_L, COL_TEXT, ALIGN_CENTER, 0, "Uovo");
    char d[40];
    snprintf(d, sizeof(d), "di %s", sp);
    draw_text(cx, 117, T_S, COL_MUTED, ALIGN_CENTER, 150, d);
    draw_types_row(cx, 134, t, ICON_TYPE18, 4);
    char nf[24];
    float y = 158;
    facts_row(8, y, 156, "Genere", gender == 'M' ? "♂ Maschio" : gender == 'F' ? "♀ Femmina" : "Senza genere");
    facts_row(8, y += FACT_H, 156, "Natura", pk_nature_name(nature));
    facts_row(8, y += FACT_H, 156, "Effetto", nature_fx(nature, nf, sizeof(nf)));
    facts_row(8, y += FACT_H, 156, "Ball", pk_ball_name(3));

    const float rx = 174, rw = 218;
    sec_title(rx, 27, "MOSSE ALLA SCHIUSA");
    uint16_t m[4];
    pke_moves(rec, m);
    float mw = (rw - 4) / 2;
    for (int i = 0; i < 4; i++) move_cell(rx + (i % 2) * (mw + 4), 41 + (i / 2) * (MOVE_H + 3), mw, m[i]);
    sec_title(rx, 116, "ALLA SCHIUSA");
    y = 130;
    facts_row(rx, y, rw, "IV", "casuali, si vedono dopo");
    facts_row(rx, y += FACT_H, rw, "EV", "0");
    facts_row(rx, y += FACT_H, rw, "Abilità", "normale, casuale");
    facts_row(rx, y += FACT_H, rw, "Cromatico", "no, si compra dopo");
    draw_text(rx + rw / 2, 214, T_S, COL_MUTED, ALIGN_CENTER, rw, "Si schiude camminando nel gioco.");
}

// Pokemon scelto con l'acquisto applicato, usando la scelta sotto il cursore.
static void preview_view(mon_view *v) {
    // Memo: la ROM sta sulla SD, non si rilegge a ogni fotogramma.
    static unsigned key[9] = {~0u};
    static mon_view memo;
    unsigned k[9] = {SH.step, SH.cur, SH.item, SH.stat, SH.nature, SH.rep, SH.move, (unsigned)SH.psrc, SH.pslot};
    if (memcmp(k, key, sizeof(k)) == 0 && SH.preview_ok) {
        *v = memo;
        return;
    }
    memcpy(key, k, sizeof(k));
    SH.preview_ok = true;
    shop_item it = (shop_item)SH.item;
    uint8_t c[UNBOUND_BOX_SIZE];
    memcpy(c, SH.old, sizeof(c));
    unsigned stat = SH.stat, nature = SH.nature, rep = SH.rep;
    uint16_t move = SH.move;
    bool apply = true;
    if (SH.step == ST_STAT) stat = SH.cur;
    else if (SH.step == ST_NATURE) nature = SH.cur;
    else if (SH.step == ST_MOVE) move = SH.nlearn ? SH.learn[SH.cur] : 0, rep = 0;
    else if (SH.step == ST_SLOT) rep = SH.cur;
    else if (SH.step != ST_CONFIRM) apply = false;
    if (SH.step == ST_MOVE && !step_skipped(ST_SLOT)) apply = false; // lo slot si sceglie dopo
    if (apply) {
        uint8_t keep[UNBOUND_BOX_SIZE];
        memcpy(keep, c, sizeof(c));
        if (apply_item(c, it, stat, move, rep, nature, NULL) != PKE_OK) memcpy(c, keep, sizeof(c));
    }
    session_view_raw(&g_ses, c, v);
    memo = *v;
}

// Testo a capo per parole dentro `max_w`: righe di al massimo `cap` byte.
// Se non basta `max_lines`, l'ultima riga finisce con "…".
static unsigned wrap_text(const char *s, float px, float max_w, char (*lines)[160], unsigned max_lines) {
    unsigned n = 0;
    const size_t cap = sizeof(lines[0]);
    while (*s && n < max_lines) {
        char *ln = lines[n];
        size_t len = 0;
        ln[0] = '\0';
        while (*s == ' ') s++;
        while (*s) {
            const char *e = s;
            while (*e && *e != ' ') e++;
            size_t wl = (size_t)(e - s), add = wl + (len ? 1 : 0);
            if (len + add + 1 > cap) break;
            char tmp[160];
            memcpy(tmp, ln, len);
            if (len) tmp[len] = ' ';
            memcpy(tmp + len + (len ? 1 : 0), s, wl);
            tmp[len + add] = '\0';
            if (len && draw_text_width(px, tmp) > max_w) break;
            memcpy(ln, tmp, len + add + 1);
            len += add;
            s = e;
            while (*s == ' ') s++;
        }
        if (!len) break; // parola troppo lunga per il buffer: si lascia stare
        n++;
    }
    if (*s && n) {
        char *ln = lines[n - 1];
        size_t len = strlen(ln);
        if (len + 4 > sizeof(lines[0])) len = sizeof(lines[0]) - 4;
        memcpy(ln + len, "…", 4);
    }
    return n;
}

// Scheda della mossa sotto il cursore, sopra l'anteprima del Pokemon.
static void top_move_overlay(unsigned move, const gbarom_move *mi, bool known) {
    // Memo: la descrizione sta nella ROM sulla SD, non si rilegge a ogni fotogramma.
    static unsigned desc_move = ~0u;
    static char desc[256];
    static bool has_desc;
    if (desc_move != move) {
        desc_move = move;
        has_desc = g_ses.has_rom && gbarom_move_desc(&g_ses.rom, move, desc, sizeof(desc));
    }

    const float x = 12, y = 108, w = TOP_W - 24, h = 126;
    draw_rect(0, BAR_H, TOP_W, SCR_H - BAR_H, C2D_Color32(0x0b, 0x11, 0x26, 0x90));
    draw_panel(x, y, w, h, 6, COL_PANEL, COL_GOLD, 1.5f);
    draw_text(x + 10, y + 9, T_L, COL_TEXT, ALIGN_LEFT, w - 20, gd_move_name(&g_gd, move));

    const float cy = y + 34;
    if (known) {
        static const char *const CAT[3] = {"Fisica", "Speciale", "Stato"};
        // Larghezze delle colonne (somma = w - 20): tipo e categoria hanno l'icona.
        static const float CW[5] = {84, 92, 66, 70, 44};
        char pow[12], acc[8], pp[8];
        if (mi->power > 1) snprintf(pow, sizeof(pow), "%u", mi->power);
        else snprintf(pow, sizeof(pow), "%s", mi->power == 1 ? "Variabile" : "—");
        // Precisione 0 = la mossa non manca mai.
        if (mi->accuracy) snprintf(acc, sizeof(acc), "%u%%", mi->accuracy);
        else snprintf(acc, sizeof(acc), "%s", "—");
        snprintf(pp, sizeof(pp), "%u", mi->pp);
        const char *lab[5] = {"Tipo", "Categoria", "Potenza", "Precisione", "PP"};
        const char *val[5] = {pk_type_name(mi->type), mi->category < 3 ? CAT[mi->category] : "?", pow, acc, pp};
        float cx = x + 10;
        for (int i = 0; i < 5; i++) {
            float cw = CW[i], vx = cx;
            draw_text(cx, cy, T_XS, COL_MUTED, ALIGN_LEFT, cw - 4, lab[i]);
            // Tipo e categoria: icona e nome.
            if (i == 0) draw_type_icon(cx, cy + 12, mi->type, ICON_TYPE18), vx += 22;
            if (i == 1 && mi->category < 3) draw_category_icon(cx, cy + 12, mi->category), vx += 22;
            draw_text(vx, cy + 14, T_M, COL_TEXT, ALIGN_LEFT, cw - 4 - (vx - cx), val[i]);
            cx += cw;
        }
    } else {
        draw_text(x + 10, cy + 6, T_S, COL_MUTED, ALIGN_LEFT, w - 20, "Dati della mossa non disponibili");
    }
    draw_rect(x + 10, y + 71, w - 20, 1, COL_LINE);

    if (!has_desc) {
        draw_text(x + 10, y + 79, T_S, COL_MUTED, ALIGN_LEFT, w - 20, "Nessuna descrizione.");
        return;
    }
    char lines[3][160];
    unsigned n = wrap_text(desc, T_S, w - 20, lines, 3);
    for (unsigned i = 0; i < n; i++) draw_text(x + 10, y + 77 + i * 14.5f, T_S, COL_TEXT, ALIGN_LEFT, w - 20, lines[i]);
}

static void top_shop(void) {
    shop_item it = (shop_item)SH.item;
    if (!g_ses.bank) {
        shop_top_bar(NULL, false);
        draw_text(TOP_W / 2, 100, T_L, COL_GOLD, ALIGN_CENTER, 384, "Negozio non disponibile");
        draw_text(TOP_W / 2, 128, T_M, COL_MUTED, ALIGN_CENTER, 384, "banca.pkb è danneggiata: ripristina un backup.");
        return;
    }
    if (SH.step == ST_ITEMS) {
        top_item((shop_item)SH.cur);
        return;
    }
    if (it == SI_EGG) {
        if (SH.step == ST_SPECIES) {
            if (SH.cur < SH.neggs) top_species(&SH.eggs[SH.cur]);
            return;
        }
        char g = SH.step == ST_GENDER ? (SH.cur ? 'F' : 'M') : SH.gender;
        top_egg(g, SH.step == ST_NATURE ? SH.cur : SH.nature);
        return;
    }
    if (SH.step == ST_PICK) {
        const mon_view *v = src_mon(SH.src, SH.cur);
        if (!v) {
            shop_top_bar(NULL, false);
            draw_text(TOP_W / 2, 104, T_L, COL_MUTED, ALIGN_CENTER, 0, "Slot vuoto");
            return;
        }
        const char *why = SH.bad_src == SH.src && SH.bad_item == (int)it && !SH.bad[SH.cur]
                        ? NULL : unusable(it, SH.src, SH.cur);
        char worth[24];
        if (!why && it == SI_SELL) snprintf(worth, sizeof(worth), "vale %u", session_sell_price(&g_ses, &g_cfg, &v->m).total);
        shop_top_bar(why ? why : it == SI_SELL ? worth : NULL, why != NULL);
        top_card(v);
        return;
    }
    if (it == SI_SELL) {
        const mon_view *v = src_mon(SH.psrc, SH.pslot);
        shop_top_bar("in vendita", true);
        if (v) top_card(v);
        return;
    }
    mon_view pv;
    preview_view(&pv);
    shop_top_bar("anteprima", true);
    if (pv.m.present) top_card(&pv);
    if (SH.step == ST_MOVE && SH.cur < SH.nlearn)
        top_move_overlay(SH.learn[SH.cur], &SH.learn_info[SH.cur], SH.learn_known[SH.cur]);
}

// --- Schermo inferiore ---------------------------------------------------------------

static void shop_bar(const char *title) {
    char r[16];
    if (g_wallet_ok) snprintf(r, sizeof(r), "%u / %u", g_coins, COINS_MAX);
    else snprintf(r, sizeof(r), "monete ?");
    bot_bar(title, r);
    float w = draw_text_width(T_S, r);
    draw_coin(BOT_W - 8 - w - 14, vcenter(0, BAR_H, T_S) + 2, 11);
}

static void subhead(const char *left, const char *right) {
    draw_text(8, vcenter(BAR_H, 24, T_S), T_S, COL_TEXT, ALIGN_LEFT, 180, left);
    draw_text(BOT_W - 8, vcenter(BAR_H, 24, T_S), T_S, COL_MUTED, ALIGN_RIGHT, 130, right);
}

static void opt_panel(float x, float y, float w, float h, bool cur, bool off) {
    if (cur) draw_panel(x, y, w, h, 6, COL_PANEL2, COL_GOLD, 2);
    else draw_panel(x, y, w, h, 6, COL_PANEL, COL_LINE, 1);
    (void)off;
}

static void dim(float x, float y, float w, float h, float r, u8 a) {
    draw_rrect(x, y, w, h, r, C2D_Color32(0x16, 0x20, 0x3f, a));
}

// Rettangolo dell'elemento i nel passo corrente (coordinate dello schermo inferiore).
static bool opt_rect(unsigned i, float *x, float *y, float *w, float *h) {
    switch (SH.step) {
    case ST_ITEMS:
        *w = (BOT_W - 10 - 8) / 3.0f, *h = (SCR_H - BAR_H - TAB_H - 10 - 12) / 4.0f;
        *x = 5 + (i % 3) * (*w + 4), *y = BAR_H + 5 + (i / 3) * (*h + 4);
        return true;
    case ST_PICK: cell_xy(i, x, y), *w = CELL_W, *h = CELL_H; return true;
    case ST_SPECIES: {
        unsigned row = i / 6;
        if (row < SH.scroll || row >= SH.scroll + SPECIES_ROWS) return false;
        cell_xy(i - SH.scroll * 6, x, y), *w = CELL_W, *h = CELL_H;
        return true;
    }
    case ST_STAT:
        *w = (BOT_W - 12 - 8) / 3.0f, *h = (156 - 4) / 2.0f;
        *x = 6 + (i % 3) * (*w + 4), *y = 50 + (i / 3) * (*h + 4);
        return true;
    case ST_NATURE:
        *w = (BOT_W - 12 - 8) / 5.0f, *h = (156 - 8) / 5.0f;
        *x = 6 + (i % 5) * (*w + 2), *y = 50 + (i / 5) * (*h + 2);
        return true;
    case ST_GENDER:
        *w = (BOT_W - 12 - 4) / 2.0f, *h = 100;
        *x = 6 + i * (*w + 4), *y = 70;
        return true;
    case ST_SLOT:
        *w = (BOT_W - 12 - 4) / 2.0f, *h = MOVE_H + 8;
        *x = 6 + (i % 2) * (*w + 4), *y = 54 + (i / 2) * (*h + 6);
        return true;
    case ST_MOVE: {
        unsigned row = i / 2;
        if (row < SH.scroll || row >= SH.scroll + MOVE_ROWS) return false;
        *w = (BOT_W - 12 - 6) / 2.0f, *h = 21;
        *x = 6 + (i % 2) * (*w + 6), *y = 50 + (row - SH.scroll) * 23;
        return true;
    }
    default: return false;
    }
}

static void bot_items(void) {
    shop_bar("Negozio");
    for (unsigned i = 0; i < SI_COUNT; i++) {
        float x, y, w, h;
        opt_rect(i, &x, &y, &w, &h);
        shop_item it = (shop_item)i;
        opt_panel(x, y, w, h, i == SH.cur, false);
        draw_item_glyph(it, x + 5, y + (h - 24) / 2, 24);
        char nm[24], p[16];
        draw_text(x + 33, y + h / 2 - 15, T_M, COL_TEXT, ALIGN_LEFT, w - 36, item_name(it, nm, sizeof(nm)));
        float py = y + h / 2 + 1;
        if (it == SI_SELL) {
            draw_text(x + 33, py, T_XS, COL_GREEN, ALIGN_LEFT, 0, "+ monete");
        } else {
            if (it == SI_EGG) snprintf(p, sizeof(p), "%u-%u", shop_egg_min(&g_cfg), shop_egg_max(&g_cfg));
            else snprintf(p, sizeof(p), "%u", shop_item_price(&g_cfg, it));
            coin_text(x + 33, py, T_XS, COL_MUTED, p);
        }
        bool off = !g_wallet_ok || (it != SI_SELL && g_coins < shop_item_min_price(&g_cfg, it));
        if (off) dim(x, y, w, h, 6, 0x90);
    }
}

static void bot_pick(void) {
    char nm[24], t[48], name[48];
    shop_item it = (shop_item)SH.item;
    snprintf(t, sizeof(t), "%s · scegli il Pokémon", item_name(it, nm, sizeof(nm)));
    shop_bar(t);
    if (SH.bad_src != SH.src || SH.bad_item != (int)it) {
        for (unsigned i = 0; i < 30; i++) SH.bad[i] = src_mon(SH.src, i) && unusable(it, SH.src, i);
        SH.bad_src = SH.src;
        SH.bad_item = (int)it;
    }
    unsigned count = src_bank(SH.src) ? bank_box_count(g_ses.bank, src_box(SH.src)) : session_box_count(&g_ses, SH.src);
    grid_header(src_name(SH.src, name, sizeof(name)), count);
    for (unsigned i = 0; i < 30; i++) {
        float x, y;
        cell_xy(i, &x, &y);
        if (i == SH.cur) draw_panel(x, y, CELL_W, CELL_H, 5, COL_CELL, COL_GOLD, 2);
        else draw_panel(x, y, CELL_W, CELL_H, 5, COL_CELL, COL_CELLBD, 1);
        const mon_view *v = src_mon(SH.src, i);
        if (!v) continue;
        grid_icon(x + CELL_W / 2 - 16, y - 5, v);
        if (!v->m.is_egg) {
            char lv[8];
            snprintf(lv, sizeof(lv), "%u", v->level);
            draw_text(x + CELL_W - 3, y + CELL_H - 13, T_XS, COL_MUTED, ALIGN_RIGHT, 0, lv);
        }
        if (SH.bad[i]) dim(x, y, CELL_W, CELL_H, 5, 0xB0);
    }
}

static void who_text(char *out, size_t size) {
    mon_view v;
    session_view_raw(&g_ses, SH.old, &v);
    snprintf(out, size, "%s · Lv %u", mon_name(&v), v.level);
}

static void bot_stat(void) {
    char nm[24], who[48];
    shop_item it = (shop_item)SH.item;
    shop_bar(item_name(it, nm, sizeof(nm)));
    who_text(who, sizeof(who));
    subhead(who, "Scegli la statistica");
    mon_view before;
    session_view_raw(&g_ses, SH.old, &before);
    bool iv = is_iv_item(it);
    unsigned evtot = 0;
    for (int s = 0; s < 6; s++) evtot += before.m.evs[s];
    for (unsigned i = 0; i < 6; i++) {
        float x, y, w, h;
        opt_rect(i, &x, &y, &w, &h);
        uint8_t c[UNBOUND_BOX_SIZE];
        memcpy(c, SH.old, sizeof(c));
        bool ok = apply_item(c, it, i, 0, 0, 0, NULL) == PKE_OK;
        opt_panel(x, y, w, h, i == SH.cur, !ok);
        draw_text(x + w / 2, y + h / 2 - 18, T_L, COL_TEXT, ALIGN_CENTER, w - 6, STAT_NAMES[i]);
        unsigned b = iv ? before.m.ivs[i] : before.m.evs[i];
        char v[32];
        if (ok) {
            mon_view after;
            session_view_raw(&g_ses, c, &after);
            unsigned a = iv ? after.m.ivs[i] : after.m.evs[i];
            snprintf(v, sizeof(v), "%s %u → ", iv ? "IV" : "EV", b);
            float vw = draw_text_width(T_S, v);
            char an[8];
            snprintf(an, sizeof(an), "%u", a);
            float aw = draw_text_width(T_S, an);
            float vx = x + w / 2 - (vw + aw) / 2;
            draw_text(vx, y + h / 2 + 2, T_S, COL_MUTED, ALIGN_LEFT, 0, v);
            draw_text(vx + vw, y + h / 2 + 2, T_S, COL_GOLD, ALIGN_LEFT, 0, an);
        } else {
            snprintf(v, sizeof(v), "%s %u", iv ? "IV" : "EV", b);
            draw_text(x + w / 2, y + h / 2 + 2, T_S, COL_MUTED, ALIGN_CENTER, 0, v);
            dim(x, y, w, h, 6, 0xA0);
        }
    }
    if (!iv) {
        char t[32];
        snprintf(t, sizeof(t), "EV totali %u/510", evtot);
        draw_text(BOT_W - 8, SCR_H - TAB_H - 18, T_XS, COL_MUTED, ALIGN_RIGHT, 0, t);
    }
}

static void bot_move(void) {
    char nm[24], who[48], r[32];
    shop_bar(item_name((shop_item)SH.item, nm, sizeof(nm)));
    who_text(who, sizeof(who));
    snprintf(r, sizeof(r), "Scegli la mossa · %u", SH.nlearn);
    subhead(who, r);
    for (unsigned i = 0; i < SH.nlearn; i++) {
        float x, y, w, h;
        if (!opt_rect(i, &x, &y, &w, &h)) continue;
        const gbarom_move mi = SH.learn_info[i];
        bool known = SH.learn_known[i];
        if (i == SH.cur) draw_panel(x, y, w, h, 4, COL_PANEL2, COL_GOLD, 1);
        else draw_rrect(x, y, w, h, 4, COL_PANEL);
        draw_rrect(x, y, 3, h, 1.5f, known ? draw_type_color(mi.type) : COL_LINE);
        char lv[12];
        if (SH.learn_lv[i] <= 1) snprintf(lv, sizeof(lv), "Inizio");
        else snprintf(lv, sizeof(lv), "Lv %u", SH.learn_lv[i]);
        draw_text(x + 6, vcenter(y, h, T_XS), T_XS, COL_GOLD, ALIGN_LEFT, 0, lv);
        if (known) draw_type_icon(x + 40, y + 5, mi.type, ICON_TYPE11);
        draw_text(x + 54, vcenter(y, h, T_S), T_S, COL_TEXT, ALIGN_LEFT, w - 58, gd_move_name(&g_gd, SH.learn[i]));
    }
    if (SH.nlearn > MOVE_ROWS * 2) {
        seg s[] = {{GLYPH_DPAD, COL_TEXT}, {" altre mosse", COL_MUTED}};
        draw_segs(BOT_W - 8, SCR_H - TAB_H - 18, T_XS, ALIGN_RIGHT, s, 2);
    }
}

static void bot_slot(void) {
    char nm[24], l[64];
    shop_bar(item_name((shop_item)SH.item, nm, sizeof(nm)));
    snprintf(l, sizeof(l), "Impara %s", gd_move_name(&g_gd, SH.move));
    subhead(l, "Quale mossa dimentica?");
    uint16_t m[4];
    pke_moves(SH.old, m);
    for (unsigned i = 0; i < 4; i++) {
        float x, y, w, h;
        opt_rect(i, &x, &y, &w, &h);
        opt_panel(x, y, w, h, i == SH.cur, false);
        move_cell(x + 4, y + 4, w - 8, m[i]);
    }
}

static void bot_nature(void) {
    char nm[24], left[48];
    shop_item it = (shop_item)SH.item;
    shop_bar(item_name(it, nm, sizeof(nm)));
    int curn = -1;
    if (it == SI_EGG) {
        snprintf(left, sizeof(left), "Uovo di %s", cur_egg() ? gd_species_name(&g_gd, cur_egg()->species) : "?");
    } else {
        who_text(left, sizeof(left));
        mon_view v;
        session_view_raw(&g_ses, SH.old, &v);
        curn = pk_nature(&v.m);
    }
    subhead(left, "Scegli la natura");
    for (unsigned i = 0; i < 25; i++) {
        float x, y, w, h;
        opt_rect(i, &x, &y, &w, &h);
        opt_panel(x, y, w, h, i == SH.cur, false);
        char fx[24];
        draw_text(x + w / 2, y + 2, T_XS, COL_TEXT, ALIGN_CENTER, w - 4, pk_nature_name(i));
        draw_text(x + w / 2, y + 15, T_XS, COL_MUTED, ALIGN_CENTER, w - 4,
                  (int)i == curn ? "attuale" : nature_fx(i, fx, sizeof(fx)));
        if ((int)i == curn) dim(x, y, w, h, 6, 0xA0);
    }
}

static void bot_species(void) {
    char l[48];
    shop_bar("Uovo · scegli la specie");
    snprintf(l, sizeof(l), "Famiglie catturate · %u/%u", SH.eggs_unlocked, SH.neggs);
    subhead(l, "Prezzo per famiglia");
    for (unsigned i = 0; i < SH.neggs; i++) {
        float x, y, w, h;
        if (!opt_rect(i, &x, &y, &w, &h)) continue;
        const egg_entry *e = &SH.eggs[i];
        if (i == SH.cur) draw_panel(x, y, w, h, 5, COL_CELL, COL_GOLD, 2);
        else draw_panel(x, y, w, h, 5, COL_CELL, COL_CELLBD, 1);
        if (e->unlocked_by) {
            draw_mon(x + w / 2 - 16, y - 5, 32, 32, (disc_inset){.22f, .18f, .06f}, e->species, e->types, false, MON_ICON,
                     gd_species_name(&g_gd, e->species));
            unsigned p = shop_egg_price(&g_cfg, e->family_bst);
            char ps[8];
            snprintf(ps, sizeof(ps), "%u", p);
            float pw = coin_text_width(T_XS, ps);
            coin_text(x + w - 2 - pw, y + h - 13, T_XS, COL_GOLD, ps);
            if (g_coins < p) dim(x, y, w, h, 5, 0xA0);
        } else {
            draw_mon_dark(x + w / 2 - 16, y - 5, 32, 32, e->species, MON_ICON);
            draw_lock(x + w - 12, y + h - 12);
        }
    }
    if (SH.neggs > SPECIES_ROWS * 6) {
        char s[40];
        snprintf(s, sizeof(s), "%u-%u di %u", SH.scroll * 6 + 1,
                 (SH.scroll + SPECIES_ROWS) * 6 < SH.neggs ? (SH.scroll + SPECIES_ROWS) * 6 : SH.neggs, SH.neggs);
        draw_text(BOT_W / 2, SCR_H - TAB_H - 15, T_XS, COL_MUTED, ALIGN_CENTER, 0, s);
    }
}

static void bot_gender(void) {
    char l[48];
    shop_bar("Uovo · scegli il genere");
    snprintf(l, sizeof(l), "Uovo di %s", cur_egg() ? gd_species_name(&g_gd, cur_egg()->species) : "?");
    subhead(l, "");
    for (unsigned i = 0; i < 2; i++) {
        float x, y, w, h;
        opt_rect(i, &x, &y, &w, &h);
        opt_panel(x, y, w, h, i == SH.cur, false);
        draw_text(x + w / 2, y + 22, 26, i ? COL_FEMALE : COL_MALE, ALIGN_CENTER, 0, i ? "♀" : "♂");
        draw_text(x + w / 2, y + 62, T_L, COL_TEXT, ALIGN_CENTER, 0, i ? "Femmina" : "Maschio");
    }
}

static void bot_confirm(void) {
    shop_item it = (shop_item)SH.item;
    shop_bar("Conferma");
    const float x = 12, y = 30, w = BOT_W - 24, h = SCR_H - 34 - 30;
    draw_panel(x, y, w, h, 8, COL_PANEL, COL_GOLD, 1);
    float ty = y + 7, lx = x + 10, lw = w - 20;
    char t[96], nm[24];
    unsigned price = price_now();
    if (it == SI_SELL) {
        const mon_view *v = src_mon(SH.psrc, SH.pslot);
        if (!v) return;
        shop_sell_price p = session_sell_price(&g_ses, &g_cfg, &v->m);
        char sn[48];
        snprintf(t, sizeof(t), "Vendi %s?", mon_name(v));
        draw_text(lx, ty, T_L, COL_TEXT, ALIGN_LEFT, lw, t);
        ty += 22;
        if (v->m.is_egg) snprintf(t, sizeof(t), "Uovo · %s, posto %u", src_name(SH.psrc, sn, sizeof(sn)), SH.pslot + 1);
        else snprintf(t, sizeof(t), "Lv %u · %s, posto %u", v->level, src_name(SH.psrc, sn, sizeof(sn)), SH.pslot + 1);
        draw_text(lx, ty, T_M, COL_MUTED, ALIGN_LEFT, lw, t);
        ty += 17;
        snprintf(t, sizeof(t), "Base %u · IV perfetti +%u · cromatico +%u", p.base, p.ivb, p.shiny);
        draw_text(lx, ty, T_M, COL_MUTED, ALIGN_LEFT, lw, t);
        ty += 17;
        ty = draw_wrap(lx, ty, T_M, COL_RED, lw, "Esce dal salvataggio per sempre: non si può annullare.");
        if (g_coins + p.total > COINS_MAX) {
            snprintf(t, sizeof(t), "Avresti %u monete: il limite è %u, vendita bloccata.", g_coins + p.total, COINS_MAX);
            draw_wrap(lx, ty, T_M, COL_RED, lw, t);
        }
        float fy = y + h - 26;
        draw_rect(lx, fy, lw, 1, COL_LINE);
        float xx = lx + draw_text(lx, fy + 6, T_M, COL_TEXT, ALIGN_LEFT, 0, "Ricevi ");
        snprintf(t, sizeof(t), "+%u", p.total);
        draw_text(xx, fy + 6, T_M, COL_GREEN, ALIGN_LEFT, 0, t);
        unsigned after = g_coins + p.total > COINS_MAX ? COINS_MAX : g_coins + p.total;
        snprintf(t, sizeof(t), "%u", after);
        float aw = coin_text_width(T_M, t);
        coin_text(lx + lw - aw, fy + 6, T_M, COL_GOLD, t);
        draw_text(lx + lw - aw - 4, fy + 6, T_M, COL_TEXT, ALIGN_RIGHT, 0, "Avrai");
        return;
    }
    if (it == SI_EGG) {
        const egg_entry *e = cur_egg();
        unsigned b, s;
        bool free = unbound_pc_find_free(&g_ses.save, &b, &s);
        char fx[24], bn[16];
        snprintf(t, sizeof(t), "Uovo di %s", e ? gd_species_name(&g_gd, e->species) : "?");
        draw_text(lx, ty, T_L, COL_TEXT, ALIGN_LEFT, lw, t);
        ty += 22;
        const char *g = SH.gender == 'M' ? "♂ maschio" : SH.gender == 'F' ? "♀ femmina" : "senza genere";
        snprintf(t, sizeof(t), "%s · %s (%s)", g, pk_nature_name(SH.nature), nature_fx(SH.nature, fx, sizeof(fx)));
        draw_text(lx, ty, T_L, COL_TEXT, ALIGN_LEFT, lw, t);
        ty += 22;
        draw_text(lx, ty, T_M, COL_MUTED, ALIGN_LEFT, lw, "IV casuali · EV 0 · abilità normale · non cromatico");
        ty += 17;
        if (free) snprintf(t, sizeof(t), "Va nel %s, posto %u", box_name(b, bn, sizeof(bn)), s + 1);
        else snprintf(t, sizeof(t), "Il PC è pieno");
        draw_text(lx, ty, T_M, free ? COL_MUTED : COL_RED, ALIGN_LEFT, lw, t);
        ty += 17;
    } else {
        mon_view before, after;
        session_view_raw(&g_ses, SH.old, &before);
        session_view_raw(&g_ses, SH.after, &after);
        const pke_levelup lu = SH.after_lu;
        snprintf(t, sizeof(t), "%s su %s", item_name(it, nm, sizeof(nm)), mon_name(&before));
        draw_text(lx, ty, T_L, COL_TEXT, ALIGN_LEFT, lw, t);
        ty += 22;
        char big[64], small[96] = "";
        if (stat_item(it)) {
            bool iv = is_iv_item(it);
            snprintf(big, sizeof(big), "%s: %s %u → %u", STAT_NAMES[SH.stat], iv ? "IV" : "EV",
                     iv ? before.m.ivs[SH.stat] : before.m.evs[SH.stat], iv ? after.m.ivs[SH.stat] : after.m.evs[SH.stat]);
        } else if (it == SI_CANDY || it == SI_PACK) {
            snprintf(big, sizeof(big), "Lv %u → %u", before.level, after.level);
            size_t n = 0;
            for (unsigned i = 0; i < lu.nlearned && n < sizeof(small); i++)
                n += snprintf(small + n, sizeof(small) - n, "%sImpara %s", n ? " · " : "", gd_move_name(&g_gd, lu.learned[i]));
            for (unsigned i = 0; i < lu.nskipped && n < sizeof(small); i++)
                n += snprintf(small + n, sizeof(small) - n, "%s%s: mosse piene", n ? " · " : "",
                              gd_move_name(&g_gd, lu.skipped[i]));
        } else if (it == SI_MOVE) {
            snprintf(big, sizeof(big), "Impara %s", gd_move_name(&g_gd, SH.move));
            uint16_t m[4];
            pke_moves(SH.old, m);
            if (m[0] && m[1] && m[2] && m[3]) snprintf(small, sizeof(small), "Dimentica %s", gd_move_name(&g_gd, m[SH.rep]));
            else snprintf(small, sizeof(small), "Va in uno slot libero");
        } else if (it == SI_NATURE) {
            char fx[24];
            snprintf(big, sizeof(big), "%s → %s", pk_nature_name(pk_nature(&before.m)), pk_nature_name(SH.nature));
            snprintf(small, sizeof(small), "%s · genere e abilità invariati", nature_fx(SH.nature, fx, sizeof(fx)));
        } else {
            snprintf(big, sizeof(big), "Diventa cromatico");
            snprintf(small, sizeof(small), "Natura, genere e abilità invariati");
        }
        draw_text(lx, ty, T_L, COL_GOLD, ALIGN_LEFT, lw, big);
        ty += 22;
        if (small[0]) ty = draw_wrap(lx, ty, T_M, COL_MUTED, lw, small);
    }
    if (g_coins < price) draw_text(lx, ty, T_M, COL_RED, ALIGN_LEFT, lw, "Non hai abbastanza monete.");
    float fy = y + h - 26;
    draw_rect(lx, fy, lw, 1, COL_LINE);
    float xx = lx + draw_text(lx, fy + 6, T_M, COL_TEXT, ALIGN_LEFT, 0, "Costo ");
    snprintf(t, sizeof(t), "%u", price);
    coin_text(xx, fy + 6, T_M, COL_GOLD, t);
    snprintf(t, sizeof(t), "%u", g_coins >= price ? g_coins - price : 0);
    float aw = coin_text_width(T_M, t);
    coin_text(lx + lw - aw, fy + 6, T_M, COL_GOLD, t);
    draw_text(lx + lw - aw - 4, fy + 6, T_M, COL_TEXT, ALIGN_RIGHT, 0, "Resteranno");
}

static void bot_shop(void) {
    if (!g_ses.bank) {
        shop_bar("Negozio");
        draw_text(BOT_W / 2, 104, T_L, COL_TEXT, ALIGN_CENTER, 0, "banca.pkb danneggiata");
        draw_text(BOT_W / 2, 132, T_M, COL_MUTED, ALIGN_CENTER, 304, "Il negozio resta chiuso finché");
        draw_text(BOT_W / 2, 149, T_M, COL_MUTED, ALIGN_CENTER, 304, "la banca non è di nuovo leggibile.");
        return;
    }
    switch (SH.step) {
    case ST_ITEMS: bot_items(); break;
    case ST_PICK: bot_pick(); break;
    case ST_STAT: bot_stat(); break;
    case ST_MOVE: bot_move(); break;
    case ST_SLOT: bot_slot(); break;
    case ST_NATURE: bot_nature(); break;
    case ST_SPECIES: bot_species(); break;
    case ST_GENDER: bot_gender(); break;
    case ST_CONFIRM: bot_confirm(); break;
    }
}

// Schede del negozio dopo la scelta dell'articolo: Indietro e l'azione.
static bool shop_action_tabs(void) { return S.screen == SCR_BROWSER && S.view == VIEW_SHOP && SH.step != ST_ITEMS; }

// Due schede: B Indietro e A con l'azione del passo (negozio e ricerca).
static void draw_action_tabs(const char *a) {
    const float y = SCR_H - TAB_H, hw = BOT_W / 2.0f;
    draw_rect(0, y, BOT_W, TAB_H, COL_DEEP);
    draw_rect(0, y, BOT_W, 1, COL_LINE);
    draw_rect(hw, y + 1, hw, TAB_H - 1, COL_PANEL);
    draw_rect(hw, y + 1, hw, 2, COL_TEAL);
    draw_rect(hw - 1, y + 1, 1, TAB_H - 1, COL_LINE);
    seg b[] = {{GLYPH_B, COL_TEXT}, {" Indietro", COL_MUTED}};
    seg s[] = {{GLYPH_A, COL_TEXT}, {a, COL_TEXT}};
    float ty = vcenter(y + 1, TAB_H - 1, T_M);
    draw_segs(hw / 2, ty, T_M, ALIGN_CENTER, b, 2);
    draw_segs(hw + hw / 2, ty, T_M, ALIGN_CENTER, s, 2);
}

static void draw_shop_tabs(void) {
    shop_item it = (shop_item)SH.item;
    draw_action_tabs(SH.step != ST_CONFIRM ? (SH.step == ST_SLOT ? " Dimentica" : " Scegli")
                     : it == SI_SELL ? " Vendi" : " Compra");
}

static void shop_touch(int tx, int ty) {
    if (!g_ses.bank) return;
    if (SH.step == ST_PICK) {
        int hh = header_hit(tx, ty);
        if (hh == -1 || hh == 1) {
            change_src(hh);
            return;
        }
    }
    unsigned n, c;
    step_geom(&n, &c);
    for (unsigned i = 0; i < n; i++) {
        float x, y, w, h;
        if (!opt_rect(i, &x, &y, &w, &h)) continue;
        if (tx < x || tx >= x + w || ty < y || ty >= y + h) continue;
        if (SH.cur == i) shop_choose();
        else SH.cur = i;
        return;
    }
}

static void shop_keys(u32 down, u32 rep) {
    if (!g_ses.bank) {
        if (down & KEY_B) close_save();
        if (down & KEY_X) set_view(VIEW_PARTY);
        return;
    }
    if (rep & KEY_UP) shop_move(0, -1);
    if (rep & KEY_DOWN) shop_move(0, 1);
    if (rep & KEY_LEFT) shop_move(-1, 0);
    if (rep & KEY_RIGHT) shop_move(1, 0);
    if (SH.step == ST_PICK && (rep & (KEY_L | KEY_R))) change_src(rep & KEY_L ? -1 : 1);
    if (down & KEY_A) shop_choose();
    else if (down & KEY_B) shop_back();
    else if ((down & KEY_X) && SH.step == ST_ITEMS) set_view(VIEW_PARTY);
}

// All'avvio: Monete di gioco, prezzi e acquisti interrotti.
static void shop_startup(char *msg, size_t size) {
    msg[0] = 0;
    shop_msgs m;
    bool sd = shop_cfg_load(&g_cfg, SHOP_INI_SD, &m);
    if (!sd) shop_cfg_load(&g_cfg, SHOP_INI_ROMFS, &m);
    if (sd && m.nwarn) {
        for (unsigned i = 0; i < m.n; i++)
            if (m.warn[i]) {
                snprintf(msg, size, "negozio.ini: %s", m.text[i]);
                break;
            }
    } else if (sd && m.n) {
        snprintf(msg, size, "negozio.ini: %s", m.text[0]);
    }
    playcoins_open(&g_wallet);
    refresh_coins();
    char rec[160];
    recover_result rr = shop_recover(SHOP_JOURNAL_PATH, BANK_PATH, &g_wallet, rec, sizeof(rec));
    if (rr != RECOVER_NONE) snprintf(msg, size, "%s", rec);
    refresh_coins();
}

static void shop_session_open(void) {
    memset(&SH, 0, sizeof(SH));
    SH.step = ST_ITEMS;
    SH.bad_src = -1;
    g_shop = (shop_ctx){.x = &g_ses.xfer, .w = &g_wallet, .journal_path = SHOP_JOURNAL_PATH, .backup_dir = BACKUP_DIR};
    refresh_coins();
}
