#include "shop.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "savefile.h"
#include "unbound.h"

// --- Configurazione ------------------------------------------------------------

void shop_cfg_default(shop_cfg *c) {
    static const shop_cfg D = {
        .nlimits = 3, .limits = {400, 500, 580},
        .sell = {1, 2, 3, 8}, .iv_every = 3, .bonus_iv = 1, .bonus_shiny = 10,
        .egg = {6, 10, 20, 40},
        .iv = 1, .ev = 1, .ev_amount = 10, .candy = 2, .pack = 8, .pack_count = 5, .move = 4, .nature = 10, .shiny = 60,
    };
    *c = D;
}

static void msg_add(shop_msgs *m, bool warn, const char *fmt, ...) {
    if (!m) return;
    m->nwarn += warn; // contato anche se il testo non ci sta piu'
    if (m->n >= SHOP_MSG_MAX) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m->text[m->n], sizeof(m->text[0]), fmt, ap);
    va_end(ap);
    m->warn[m->n++] = warn;
}

typedef enum { T_INT, T_POS, T_LIST } vtype;
typedef struct {
    const char *sec, *key;
    vtype type;
    unsigned *u;      // T_INT / T_POS
    uint16_t *list;   // T_LIST
    unsigned *count;  // T_LIST
} field;

static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
    return s;
}

static bool all_digits(const char *s) {
    if (!*s || strlen(s) > 6) return false;
    for (; *s; s++)
        if (!isdigit((unsigned char)*s)) return false;
    return true;
}

// Cerca [sec] key = valore nel testo; ritorna il valore (copiato in out) o NULL.
static const char *ini_get(const char *text, const char *sec, const char *key, char *out, size_t out_size) {
    char cur[32] = "";
    const char *p = text;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[256];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        p = nl ? nl + 1 : p + strlen(p);
        char *c = strpbrk(line, ";#");
        if (c) *c = '\0';
        char *l = trim(line);
        if (!*l) continue;
        size_t ll = strlen(l);
        if (l[0] == '[' && l[ll - 1] == ']') {
            l[ll - 1] = '\0';
            snprintf(cur, sizeof(cur), "%s", trim(l + 1));
            for (char *q = cur; *q; q++) *q = (char)tolower((unsigned char)*q);
            continue;
        }
        char *eq = strchr(l, '=');
        if (!eq || eq == l) continue;
        *eq = '\0';
        char *k = trim(l);
        for (char *q = k; *q; q++) *q = (char)tolower((unsigned char)*q);
        if (strcmp(cur, sec) == 0 && strcmp(k, key) == 0) {
            snprintf(out, out_size, "%s", trim(eq + 1));
            return out;
        }
    }
    return NULL;
}

static bool parse_list(const char *v, uint16_t *list, unsigned *count) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", v);
    unsigned n = 0;
    uint16_t tmp[SHOP_TIERS_MAX];
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        char *t = trim(tok);
        if (!all_digits(t) || n >= SHOP_TIERS_MAX) return false;
        long x = strtol(t, NULL, 10);
        if (x > 65535) return false;
        tmp[n++] = (uint16_t)x;
    }
    if (!n) return false;
    memcpy(list, tmp, n * sizeof(tmp[0]));
    *count = n;
    return true;
}

void shop_cfg_parse(shop_cfg *c, const char *text, shop_msgs *m) {
    shop_cfg_default(c);
    shop_cfg def = *c;
    unsigned nsell = 4, negg = 4;
    if (m) memset(m, 0, sizeof(*m));
    field F[] = {
        {"fasce", "limiti", T_LIST, NULL, c->limits, &c->nlimits},
        {"vendita", "fasce", T_LIST, NULL, c->sell, &nsell},
        {"vendita", "iv_perfetti_ogni", T_POS, &c->iv_every, NULL, NULL},
        {"vendita", "bonus_iv", T_INT, &c->bonus_iv, NULL, NULL},
        {"vendita", "bonus_cromatico", T_INT, &c->bonus_shiny, NULL, NULL},
        {"uovo", "fasce", T_LIST, NULL, c->egg, &negg},
        {"strumenti", "iv", T_INT, &c->iv, NULL, NULL},
        {"strumenti", "ev", T_INT, &c->ev, NULL, NULL},
        {"strumenti", "ev_quanti", T_POS, &c->ev_amount, NULL, NULL},
        {"strumenti", "caramella", T_INT, &c->candy, NULL, NULL},
        {"strumenti", "pacco_caramelle", T_INT, &c->pack, NULL, NULL},
        {"strumenti", "pacco_quante", T_POS, &c->pack_count, NULL, NULL},
        {"strumenti", "mossa", T_INT, &c->move, NULL, NULL},
        {"strumenti", "natura", T_INT, &c->nature, NULL, NULL},
        {"strumenti", "cromatico", T_INT, &c->shiny, NULL, NULL},
    };
    for (size_t i = 0; i < sizeof(F) / sizeof(F[0]); i++) {
        char v[200];
        if (!ini_get(text, F[i].sec, F[i].key, v, sizeof(v))) {
            msg_add(m, false, "%s.%s mancante: uso il predefinito", F[i].sec, F[i].key);
            continue;
        }
        bool ok;
        if (F[i].type == T_LIST) {
            ok = parse_list(v, F[i].list, F[i].count);
        } else {
            ok = all_digits(v) && (F[i].type != T_POS || atoi(v) >= 1);
            if (ok) *F[i].u = (unsigned)atoi(v);
        }
        if (!ok) msg_add(m, false, "%s.%s = \"%.40s\" non valido: uso il predefinito", F[i].sec, F[i].key, v);
    }
    // Coerenza delle fasce: da 1 a 7 limiti crescenti, liste dei prezzi con un valore in piu'.
    bool bad = c->nlimits < 1 || c->nlimits > SHOP_LIMITS_MAX || nsell != c->nlimits + 1 || negg != c->nlimits + 1;
    for (unsigned i = 1; !bad && i < c->nlimits; i++) bad = c->limits[i] <= c->limits[i - 1];
    if (bad) {
        msg_add(m, false, "Fasce incoerenti: uso le fasce predefinite");
        c->nlimits = def.nlimits;
        memcpy(c->limits, def.limits, sizeof(def.limits));
        memcpy(c->sell, def.sell, sizeof(def.sell));
        memcpy(c->egg, def.egg, sizeof(def.egg));
    }
    // Anti-sfruttamento: comprare e rivendere non deve mai far guadagnare monete.
    unsigned ivmax = (6 / c->iv_every) * c->bonus_iv;
    for (unsigned t = 0; t <= c->nlimits; t++) {
        unsigned best = 0;
        for (unsigned k = 0; k <= t; k++)
            if (c->sell[k] > best) best = c->sell[k];
        best += ivmax;
        if (c->egg[t] <= best)
            msg_add(m, true, "Uovo in fascia %u a %u, ma si rivende fino a %u: monete infinite", t + 1, c->egg[t], best);
    }
    if (c->bonus_iv && c->iv * c->iv_every <= c->bonus_iv)
        msg_add(m, true, "%u IV +1 costano %u e fanno guadagnare %u in vendita", c->iv_every, c->iv * c->iv_every, c->bonus_iv);
    if (c->bonus_shiny && c->shiny <= c->bonus_shiny)
        msg_add(m, true, "Cromatico costa %u ma aggiunge %u al prezzo di vendita", c->shiny, c->bonus_shiny);
}

bool shop_cfg_load(shop_cfg *c, const char *path, shop_msgs *m) {
    size_t n;
    uint8_t *d = savefile_read(path, &n);
    if (!d) {
        shop_cfg_default(c);
        if (m) memset(m, 0, sizeof(*m));
        return false;
    }
    char *t = realloc(d, n + 1);
    if (!t) {
        free(d);
        shop_cfg_default(c);
        return false;
    }
    t[n] = '\0';
    shop_cfg_parse(c, t, m);
    free(t);
    return true;
}

unsigned shop_tier(const shop_cfg *c, unsigned bst) {
    unsigned i = 0;
    while (i < c->nlimits && bst >= c->limits[i]) i++;
    return i;
}

shop_sell_price shop_sell(const shop_cfg *c, unsigned bst, unsigned perfect, bool shiny) {
    shop_sell_price p;
    p.base = c->sell[shop_tier(c, bst)];
    p.ivb = (perfect / c->iv_every) * c->bonus_iv;
    p.shiny = shiny ? c->bonus_shiny : 0;
    p.total = p.base + p.ivb + p.shiny;
    return p;
}

unsigned shop_sell_max(const shop_cfg *c) {
    unsigned m = 0;
    for (unsigned i = 0; i <= c->nlimits; i++)
        if (c->sell[i] > m) m = c->sell[i];
    return m + (6 / c->iv_every) * c->bonus_iv + c->bonus_shiny;
}

unsigned shop_egg_price(const shop_cfg *c, unsigned fam_bst) { return c->egg[shop_tier(c, fam_bst)]; }

unsigned shop_egg_min(const shop_cfg *c) {
    unsigned m = 0xFFFF;
    for (unsigned i = 0; i <= c->nlimits; i++)
        if (c->egg[i] < m) m = c->egg[i];
    return m;
}

unsigned shop_egg_max(const shop_cfg *c) {
    unsigned m = 0;
    for (unsigned i = 0; i <= c->nlimits; i++)
        if (c->egg[i] > m) m = c->egg[i];
    return m;
}

unsigned shop_item_price(const shop_cfg *c, shop_item it) {
    switch (it) {
    case SI_IV_UP: case SI_IV_DOWN: return c->iv;
    case SI_EV_UP: case SI_EV_DOWN: return c->ev;
    case SI_CANDY: return c->candy;
    case SI_PACK: return c->pack;
    case SI_MOVE: return c->move;
    case SI_NATURE: return c->nature;
    case SI_SHINY: return c->shiny;
    default: return 0;
    }
}

unsigned shop_item_min_price(const shop_cfg *c, shop_item it) {
    return it == SI_EGG ? shop_egg_min(c) : shop_item_price(c, it);
}

// --- Monete di gioco -----------------------------------------------------------

#define COIN_OFFSET 4

bool wallet_read(wallet *w, uint16_t *coins) {
    uint8_t buf[GAMECOIN_MAX_SIZE];
    size_t n;
    if (!w || !w->load(w->ctx, buf, sizeof(buf), &n) || n < COIN_OFFSET + 2) return false;
    uint16_t v = rd16(buf + COIN_OFFSET);
    if (v > COINS_MAX) return false; // file inatteso: meglio non toccarlo
    *coins = v;
    return true;
}

bool wallet_write(wallet *w, uint16_t coins, const char *backup_dir, bool *backed_up) {
    uint8_t buf[GAMECOIN_MAX_SIZE], chk[GAMECOIN_MAX_SIZE];
    size_t n, n2;
    if (coins > COINS_MAX || !w->load(w->ctx, buf, sizeof(buf), &n) || n < COIN_OFFSET + 2) return false;
    if (rd16(buf + COIN_OFFSET) > COINS_MAX) return false;
    if (backup_dir && backed_up && !*backed_up) {
        if (!savefile_backup_buf("gamecoin.dat", buf, n, backup_dir, 10)) return false;
        *backed_up = true;
    }
    wr16(buf + COIN_OFFSET, coins);
    if (!w->store(w->ctx, buf, n)) return false;
    return w->load(w->ctx, chk, sizeof(chk), &n2) && n2 == n && memcmp(chk, buf, n) == 0;
}

bool wallet_file_load(void *path, uint8_t *buf, size_t max, size_t *size) {
    size_t n;
    uint8_t *d = savefile_read((const char *)path, &n);
    if (!d || n > max) {
        free(d);
        return false;
    }
    memcpy(buf, d, n);
    *size = n;
    free(d);
    return true;
}

bool wallet_file_store(void *path, const uint8_t *buf, size_t size) {
    return savefile_write((const char *)path, buf, size);
}

// --- Journal -------------------------------------------------------------------
#define J_MAGIC "PKSHOP1"
#define J_PATH 320
#define J_SIZE (8 + 4 + 4 + 2 * UNBOUND_BOX_SIZE + 4 + J_PATH)

typedef struct {
    bool bank, has_old, has_new;
    uint16_t box, slot, c0, c1;
    uint8_t old[UNBOUND_BOX_SIZE], neu[UNBOUND_BOX_SIZE];
    char sav_path[J_PATH];
} sjournal;

static bool j_write(const char *path, const sjournal *j) {
    uint8_t d[J_SIZE] = {0};
    memcpy(d, J_MAGIC, 8);
    d[8] = j->bank;
    d[9] = j->has_old;
    d[10] = j->has_new;
    wr16(d + 12, j->box);
    wr16(d + 14, j->slot);
    memcpy(d + 16, j->old, UNBOUND_BOX_SIZE);
    memcpy(d + 16 + UNBOUND_BOX_SIZE, j->neu, UNBOUND_BOX_SIZE);
    wr16(d + 16 + 2 * UNBOUND_BOX_SIZE, j->c0);
    wr16(d + 18 + 2 * UNBOUND_BOX_SIZE, j->c1);
    memcpy(d + 20 + 2 * UNBOUND_BOX_SIZE, j->sav_path, strlen(j->sav_path));
    return savefile_write(path, d, sizeof(d));
}

static bool j_read(const char *path, sjournal *j) {
    size_t n;
    uint8_t *d = savefile_read(path, &n);
    bool ok = d && n == J_SIZE && memcmp(d, J_MAGIC, 8) == 0;
    if (ok) {
        j->bank = d[8];
        j->has_old = d[9];
        j->has_new = d[10];
        j->box = rd16(d + 12);
        j->slot = rd16(d + 14);
        memcpy(j->old, d + 16, UNBOUND_BOX_SIZE);
        memcpy(j->neu, d + 16 + UNBOUND_BOX_SIZE, UNBOUND_BOX_SIZE);
        j->c0 = rd16(d + 16 + 2 * UNBOUND_BOX_SIZE);
        j->c1 = rd16(d + 18 + 2 * UNBOUND_BOX_SIZE);
        memcpy(j->sav_path, d + 20 + 2 * UNBOUND_BOX_SIZE, J_PATH);
        j->sav_path[J_PATH - 1] = '\0';
    }
    free(d);
    return ok;
}

// --- Transazioni -----------------------------------------------------------------

int shop_test_crash = 0; // solo test: si ferma dopo il Pokemon, prima delle monete

shop_status shop_commit(shop_ctx *s, bool bank, unsigned box, unsigned slot, const uint8_t *old, const uint8_t *neu,
                        int delta) {
    uint16_t c0;
    if (!wallet_read(s->w, &c0)) return SHOP_WALLET;
    int c1 = (int)c0 + delta;
    if (c1 < 0) return SHOP_NO_COINS;
    if (c1 > COINS_MAX) return SHOP_COIN_LIMIT;

    sjournal j = {.bank = bank, .has_old = old != NULL, .has_new = neu != NULL, .box = (uint16_t)box,
                  .slot = (uint16_t)slot, .c0 = c0, .c1 = (uint16_t)c1};
    if (old) memcpy(j.old, old, UNBOUND_BOX_SIZE);
    if (neu) memcpy(j.neu, neu, UNBOUND_BOX_SIZE);
    snprintf(j.sav_path, sizeof(j.sav_path), "%s", s->x->sav_path);
    if (!j_write(s->journal_path, &j)) return SHOP_WALLET;

    // 1) il Pokemon
    s->last_xfer = bank ? xfer_bank_replace(s->x, box, slot, old, neu) : xfer_pc_replace(s->x, box, slot, old, neu);
    if (s->last_xfer != XFER_OK) {
        remove(s->journal_path);
        return SHOP_MON;
    }
    if (shop_test_crash) return SHOP_PENDING;
    // 2) le monete
    if (c1 != c0 && !wallet_write(s->w, (uint16_t)c1, s->backup_dir, &s->coins_backed_up)) return SHOP_PENDING;
    remove(s->journal_path);
    return SHOP_OK;
}

const char *shop_status_str(const shop_ctx *s, shop_status st) {
    switch (st) {
    case SHOP_OK: return "Fatto";
    case SHOP_NO_COINS: return "Monete insufficienti";
    case SHOP_COIN_LIMIT: return "Supereresti 300 monete";
    case SHOP_WALLET: return "Monete di gioco non accessibili";
    case SHOP_MON: return xfer_status_str(s->last_xfer);
    case SHOP_PENDING: return "Monete non aggiornate: verranno sistemate al riavvio";
    }
    return "Errore";
}

recover_result shop_recover(const char *journal_path, const char *bank_path, wallet *w, char *msg, unsigned msg_size) {
    msg[0] = '\0';
    savefile_recover(journal_path);
    if (!savefile_exists(journal_path)) return RECOVER_NONE;
    sjournal j;
    if (!j_read(journal_path, &j)) {
        remove(journal_path); // scrittura del journal interrotta: nulla era cambiato
        return RECOVER_NONE;
    }
    uint8_t cur[UNBOUND_BOX_SIZE] = {0};
    bool present = false, ok = false;
    if (j.bank) {
        bank b;
        if (bank_load(&b, bank_path) == BANK_OK && j.box < b.box_count && j.slot < BANK_SLOTS) {
            const bank_slot *sl = &b.boxes[j.box].slots[j.slot];
            present = sl->present;
            if (present) memcpy(cur, sl->raw, UNBOUND_BOX_SIZE);
            ok = true;
        }
        bank_free(&b);
    } else {
        gen3_save sv;
        savefile_recover(j.sav_path);
        if (gen3_save_load(&sv, j.sav_path) == GEN3_OK) {
            ok = unbound_box_raw(&sv, j.box, j.slot, cur);
            present = ok && !unbound_box_slot_empty(cur);
            gen3_save_free(&sv);
        }
    }
    if (!ok) {
        snprintf(msg, msg_size, "Acquisto in sospeso: salvataggio o banca non leggibili");
        return RECOVER_FAILED;
    }
    bool is_new = j.has_new ? present && memcmp(cur, j.neu, UNBOUND_BOX_SIZE) == 0 : !present;
    bool is_old = j.has_old ? present && memcmp(cur, j.old, UNBOUND_BOX_SIZE) == 0 : !present;
    if (is_new && !is_old) {
        uint16_t c;
        if (!wallet_read(w, &c)) {
            snprintf(msg, msg_size, "Acquisto in sospeso: Monete di gioco non accessibili");
            return RECOVER_FAILED;
        }
        if (c == j.c0 && j.c1 != j.c0 && !wallet_write(w, j.c1, NULL, NULL)) {
            snprintf(msg, msg_size, "Acquisto in sospeso: Monete di gioco non scrivibili");
            return RECOVER_FAILED;
        }
        snprintf(msg, msg_size, "Operazione del negozio completata: ora hai %u monete", c == j.c0 ? j.c1 : c);
    } else {
        snprintf(msg, msg_size, "Operazione del negozio interrotta: nulla è cambiato");
    }
    remove(journal_path);
    return RECOVER_DONE;
}
