#include "orders.h"

#include "lab.h"
#include "town.h"

#include <string.h>

#include "mail.h"
#include "market.h"
#include "festival.h"
#include "guide.h"
#include "events.h"
#include "legacy.h"
#include "stats.h"
#include "story.h"

#define SALT_ORDER 0x4F524452u
#define SALT_LEGEND 0x4C47444Eu
#define SALT_CONTRACT 0x43545254u

// Arrotondamento per valori non negativi (il nucleo non usa la libreria matematica).
static float round_pos(float x) { return (float)(uint64_t)(x + 0.5f); }

static const uint16_t HEART_POINTS[FARM_HEARTS] = {3, 8, 15, 25, 40};

uint16_t orders_heart_points(unsigned heart) {
    return heart >= 1 && heart <= FARM_HEARTS ? HEART_POINTS[heart - 1] : 0;
}

unsigned orders_hearts(const farm *f, int client) {
    if (client < 0 || client >= FD_CLIENTS_MAX) return 0;
    unsigned h = 0;
    while (h < FARM_HEARTS && f->clients[client].points >= HEART_POINTS[h]) h++;
    return h;
}

bool orders_can_make(const farm *f, const farmdata *fd, int res) {
    if (res < 0 || (unsigned)res >= fd->res_count) return false;
    if (fd->res[res].cat == RES_POKEMON || fd->res[res].cat == RES_DECOR) return false;
    const fd_res *r = &fd->res[res];
    if (r->place >= 0) return f->places[r->place].owned && r->level <= f->places[r->place].level;
    for (unsigned k = 0; k < fd->recipe_count; k++) {
        const fd_recipe *rc = &fd->recipes[k];
        if (rc->secret >= 0 && !(f->secrets_known >> rc->secret & 1)) continue; // ricetta segreta non scoperta
        if (rc->product == res && f->places[rc->place].owned && rc->level <= f->places[rc->place].level) return true;
    }
    return false;
}

uint32_t orders_stock(const farm *f, int res, unsigned min_stars) {
    uint32_t n = 0;
    for (unsigned st = min_stars < 1 ? 1 : min_stars; st <= 3; st++) n += farm_stock_count_stars(&f->stock, res, st);
    return n;
}

// Toglie le unita' partendo dalle stelle piu' basse fra quelle ammesse.
static void take_min(farm *f, int res, unsigned min_stars, uint32_t qty) {
    for (unsigned st = min_stars < 1 ? 1 : min_stars; st <= 3 && qty; st++) {
        uint32_t have = farm_stock_count_stars(&f->stock, res, st), t = have < qty ? have : qty;
        if (t) farm_stock_take_stars(&f->stock, res, st, t);
        qty -= t;
    }
}

bool orders_client_open(const farm *f, const farmdata *fd, int client) {
    return client >= 0 && (unsigned)client < fd->client_count && !fd->clients[client].special &&
           f->reputation >= fd->clients[client].reputation;
}

// --- Numeri casuali deterministici ---------------------------------------------------------

static uint32_t seed_at(int64_t t, uint32_t salt) {
    sim_date d;
    sim_date_from_minutes(t, &d);
    uint32_t s = sim_day_seed(d.year, d.month, d.day, salt ^ (uint32_t)t * 2654435761u);
    return s ? s : 1;
}

static uint32_t next(uint32_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

// --- Creazione degli ordini ------------------------------------------------------------------

static float order_value(const farm *f) { return 120.0f * (float)(1 + f->reputation); }

// Sceglie `n` prodotti diversi fra i candidati e fissa le quantita' per arrivare a `value` ₽.
static void fill_items(farm_order *o, const int16_t *cand, unsigned nc, unsigned n, float value, unsigned star_chance,
                       unsigned min_qty, const farmdata *fd, uint32_t *s) {
    int16_t pool[64];
    unsigned np = nc < 64 ? nc : 64;
    memcpy(pool, cand, np * sizeof(pool[0]));
    if (n > np) n = np;
    o->n = (uint8_t)n;
    for (unsigned k = 0; k < n; k++) {
        unsigned pick = next(s) % np;
        int res = pool[pick];
        pool[pick] = pool[--np];
        uint32_t price = fd->res[res].price ? fd->res[res].price : 1;
        float q = round_pos(value / (float)n / (float)price);
        uint32_t qty = q < (float)min_qty ? min_qty : q > 999.0f ? 999 : (uint32_t)q;
        o->res[k] = (int16_t)res;
        o->qty[k] = (uint16_t)qty;
        o->stars[k] = 1;
        if (next(s) % 100 < star_chance) o->stars[k] = 2;
    }
}

static uint32_t items_value(const farm_order *o, const farmdata *fd) {
    float v = 0;
    for (unsigned k = 0; k < o->n; k++)
        v += (float)o->qty[k] * (float)fd->res[o->res[k]].price * market_star_mult(o->stars[k]);
    return (uint32_t)v;
}

static unsigned makeable_prefs(const farm *f, const farmdata *fd, int client, int16_t *out) {
    unsigned n = 0;
    const fd_client *c = &fd->clients[client];
    for (unsigned k = 0; k < c->pref_count; k++)
        if (orders_can_make(f, fd, c->prefs[k])) out[n++] = c->prefs[k];
    return n;
}

static bool new_normal(farm *f, const farmdata *fd, int64_t t, farm_order *o) {
    uint32_t s = seed_at(t, SALT_ORDER);
    // Clienti possibili: sbloccati, con almeno un prodotto che la fattoria sa fare;
    // prima quelli che non hanno gia' un ordine aperto.
    int cand[FD_CLIENTS_MAX], free_cand[FD_CLIENTS_MAX];
    unsigned nc = 0, nf = 0;
    int16_t prefs[FD_CLIENT_PREFS];
    for (unsigned c = 0; c < fd->client_count; c++) {
        if (!orders_client_open(f, fd, (int)c) || !makeable_prefs(f, fd, (int)c, prefs)) continue;
        cand[nc++] = (int)c;
        bool busy = false;
        for (unsigned k = 0; k < FARM_ORDERS; k++) busy |= f->orders[k].kind && f->orders[k].client == (int)c;
        if (!busy) free_cand[nf++] = (int)c;
    }
    if (!nc) return false;
    int client = nf ? free_cand[next(&s) % nf] : cand[next(&s) % nc];
    unsigned np = makeable_prefs(f, fd, client, prefs);
    // Festa dei fiori: meta' degli ordini chiede Tinture e Sciarpe colorate, se si sanno fare.
    fest_kind fk = festival_at(t);
    int16_t fest_res[4];
    unsigned nfr = festival_order_res(fd, fk, fest_res, 4), mk = 0;
    for (unsigned k = 0; k < nfr; k++)
        if (orders_can_make(f, fd, fest_res[k])) fest_res[mk++] = fest_res[k];
    if (mk && next(&s) % 2 == 0) {
        memcpy(prefs, fest_res, mk * sizeof(prefs[0]));
        np = mk;
    }
    memset(o, 0, sizeof(*o));
    o->kind = ORDER_NORMAL;
    o->client = (int8_t)client;
    float value = order_value(f) * (float)(70 + next(&s) % 61) / 100.0f;
    unsigned chance = 20 + 5u * f->reputation;
    if (chance > 50) chance = 50;
    // Con la guida in corso: ordini facili (un prodotto, meta' valore, senza stelle).
    bool easy = !guide_done(f, fd);
    unsigned items = 1 + next(&s) % 3;
    fill_items(o, prefs, np, easy ? 1 : items, easy ? value * 0.5f : value, easy ? 0 : chance, 1, fd, &s);
    if (!easy && f->reputation >= 5 && next(&s) % 100 < 10) o->stars[0] = 3;
    // Paga da x2 a x3, piu' il bonus dei cuori: sempre sotto il prezzo d'acquisto (x3,5).
    float mult = 2.0f + (float)(next(&s) % 101) / 100.0f + ORDERS_HEART_BONUS * (float)orders_hearts(f, client);
    o->money = (uint32_t)round_pos((float)items_value(o, fd) * mult);
    bool starred = false;
    for (unsigned k = 0; k < o->n; k++) starred |= o->stars[k] > 1;
    o->rep = (uint8_t)(o->n + (starred ? 1 : 0));
    if (fk == FEST_SNOW) o->rep = (uint8_t)(o->rep * 2); // ordini regalo del Mercatino della neve
    o->posted = t;
    o->expires = t + (int64_t)(24 + next(&s) % 49) * 60;
    return true;
}

// Fiera della domenica; la grande fiera del paese (livello 5) vale il doppio.
static bool new_fair(farm *f, const farmdata *fd, int64_t t, bool grand, farm_order *o) {
    uint32_t s = seed_at(t, SALT_ORDER ^ 0x46414952u);
    int16_t cand[64];
    unsigned nc = 0;
    for (unsigned r = 0; r < fd->res_count && nc < 64; r++)
        if (fd->res[r].cat != RES_ITEM && fd->res[r].price && orders_can_make(f, fd, (int)r)) cand[nc++] = (int16_t)r;
    if (!nc) return false;
    memset(o, 0, sizeof(*o));
    o->kind = ORDER_FAIR;
    o->client = -1;
    fill_items(o, cand, nc, 3, order_value(f) * (grand ? 8.0f : 4.0f), 0, 1, fd, &s);
    o->money = (uint32_t)round_pos((float)items_value(o, fd) * 2.5f);
    o->rep = grand ? ORDERS_GRAND_FAIR_REP : 5;
    o->posted = t;
    o->expires = (t / SIM_MINUTES_PER_DAY + 1) * SIM_MINUTES_PER_DAY; // mezzanotte
    return true;
}

static bool new_heart(farm *f, const farmdata *fd, int client, int64_t t, farm_order *o) {
    uint32_t s = seed_at(t, SALT_ORDER ^ 0x48525435u ^ (uint32_t)client);
    int16_t prefs[FD_CLIENT_PREFS];
    unsigned np = makeable_prefs(f, fd, client, prefs);
    if (!np) {
        np = fd->clients[client].pref_count;
        memcpy(prefs, fd->clients[client].prefs, np * sizeof(prefs[0]));
    }
    memset(o, 0, sizeof(*o));
    o->kind = ORDER_HEART;
    o->client = (int8_t)client;
    fill_items(o, prefs, np, 3, order_value(f) * 6.0f, 0, 1, fd, &s);
    o->stars[0] = 2;
    o->money = (uint32_t)round_pos((float)items_value(o, fd) * 3.2f);
    o->rep = 6;
    o->posted = t;
    o->expires = t + 72 * 60;
    return true;
}

static bool legend_got(const farm *f, unsigned species) {
    for (unsigned k = 0; k < f->legends_got_n; k++)
        if (f->legends_got[k] == species) return true;
    return false;
}

// Leggendario in premio: una specie per nome (la prima forma), meglio se manca alla collezione.
static unsigned pick_legend(const farm *f, const farmdata *fd, const gamedata *gd, uint32_t *s) {
    uint16_t all[256], missing[256];
    unsigned na = 0, nm = 0;
    for (unsigned i = 0; i < fd->legend_count && na < 256; i++) {
        unsigned sp = fd->legends[i];
        const char *name = gd ? gd_species_name(gd, sp) : NULL;
        bool first = true;
        for (unsigned j = 0; j < i && first && name; j++) {
            const char *other = gd_species_name(gd, fd->legends[j]);
            if (other && !strcmp(other, name)) first = false;
        }
        if (!first) continue;
        all[na++] = (uint16_t)sp;
        if (!legend_got(f, sp)) missing[nm++] = (uint16_t)sp;
    }
    if (nm) return missing[next(s) % nm];
    return na ? all[next(s) % na] : 0;
}

unsigned orders_pick_legend(const farm *f, const farmdata *fd, const gamedata *gd, uint32_t seed) {
    uint32_t s = seed;
    return pick_legend(f, fd, gd, &s);
}

static int special_client(const farmdata *fd) {
    for (unsigned c = 0; c < fd->client_count; c++)
        if (fd->clients[c].special) return (int)c;
    return -1;
}

static bool new_legend(farm *f, const farmdata *fd, const gamedata *gd, int client, int64_t t, farm_order *o) {
    uint32_t s = seed_at(t, SALT_LEGEND);
    unsigned sp = pick_legend(f, fd, gd, &s);
    if (!sp) return false;
    const fd_client *c = &fd->clients[client];
    memset(o, 0, sizeof(*o));
    o->kind = ORDER_LEGEND;
    o->client = (int8_t)client;
    float value = 15000.0f + 1500.0f * (float)(f->reputation > 7 ? f->reputation - 7 : 0);
    fill_items(o, c->prefs, c->pref_count, 3, value, 0, 5, fd, &s);
    o->money = 0;
    o->rep = 10;
    o->species = (uint16_t)sp;
    o->posted = t;
    o->expires = t + (int64_t)ORDERS_LEGEND_DAYS * SIM_MINUTES_PER_DAY;
    return true;
}

// --- Contratti -------------------------------------------------------------------------------

unsigned orders_legend_day(int year, int month) { return 1 + sim_day_seed(year, month, 1, SALT_LEGEND) % 28; }

int32_t orders_week(int64_t minute) {
    sim_date d;
    sim_date_from_minutes(minute, &d);
    int64_t day = minute >= 0 ? minute / SIM_MINUTES_PER_DAY : -((-minute + SIM_MINUTES_PER_DAY - 1) / SIM_MINUTES_PER_DAY);
    int64_t monday = day - (d.wday + 6) % 7;
    int64_t w = monday >= 0 ? monday / 7 : -((-monday + 6) / 7);
    return (int32_t)(w + 100000); // mai 0
}

static void new_contract(farm *f, const farmdata *fd, int64_t t, int32_t week) {
    farm_contract *k = &f->contract;
    memset(k, 0, sizeof(*k));
    k->week = week;
    k->client = -1;
    k->res = -1;
    uint32_t s = seed_at(t, SALT_CONTRACT);
    int cand[FD_CLIENTS_MAX];
    unsigned nc = 0;
    int16_t prefs[FD_CLIENT_PREFS];
    for (unsigned c = 0; c < fd->client_count; c++)
        if (orders_client_open(f, fd, (int)c) && makeable_prefs(f, fd, (int)c, prefs)) cand[nc++] = (int)c;
    if (!nc) return;
    int client = cand[next(&s) % nc];
    unsigned np = makeable_prefs(f, fd, client, prefs);
    int res = prefs[next(&s) % np];
    uint32_t price = fd->res[res].price ? fd->res[res].price : 1;
    float value = 400.0f * (1.0f + (float)f->reputation / 2.0f);
    uint32_t qty = (uint32_t)round_pos(value / (float)price);
    k->client = (int8_t)client;
    k->res = (int16_t)res;
    k->qty = (uint16_t)(qty < 5 ? 5 : qty > 999 ? 999 : qty);
    k->stars = f->reputation >= 6 && next(&s) % 2 ? 2 : 1;
    k->pay = (uint32_t)round_pos((float)k->qty * (float)price * 1.5f * market_star_mult(k->stars));
    k->prize = k->pay * 3;
    k->rep = 8;
}

static void contract_end(farm *f, int64_t t, bool done) {
    farm_contract *k = &f->contract;
    farm_mail m = {.kind = (uint8_t)(done ? MAIL_CONTRACT_DONE : MAIL_CONTRACT_BROKEN), .client = k->client,
                   .param = k->delivered, .time = t, .res = -1};
    if (done) m.money = k->prize;
    mail_post(f, &m);
    int32_t week = orders_week(t);
    memset(k, 0, sizeof(*k));
    k->week = week; // nessuna proposta nuova fino alla settimana dopo
    k->client = -1;
    k->res = -1;
}

contract_status orders_contract_accept(farm *f, int64_t now) {
    farm_contract *k = &f->contract;
    if (k->active) return CONTRACT_ACTIVE;
    if (!k->qty || k->week != orders_week(now)) return CONTRACT_NONE;
    k->active = true;
    k->delivered = 0;
    return CONTRACT_OK;
}

static void add_affinity(farm *f, const farmdata *fd, int client, unsigned pts, int64_t t, orders_result *out);

contract_status orders_contract_deliver(farm *f, const farmdata *fd, int64_t now, uint32_t *paid) {
    if (paid) *paid = 0;
    farm_contract *k = &f->contract;
    if (!k->active) return CONTRACT_NONE;
    int32_t idx = orders_week(now) - k->week;
    if (idx < 0) return CONTRACT_NONE;
    if (idx > k->delivered) { // settimana saltata (la simulazione non e' ancora passata di qui)
        contract_end(f, now, false);
        return CONTRACT_NONE;
    }
    if (idx < k->delivered) return CONTRACT_DONE_WEEK;
    if (orders_stock(f, k->res, k->stars) < k->qty) return CONTRACT_MISSING;
    take_min(f, k->res, k->stars, k->qty);
    f->money += k->pay;
    stats_income(f, INCOME_ORDERS, k->pay, now);
    if (paid) *paid = k->pay;
    if (++k->delivered >= FARM_CONTRACT_WEEKS) {
        farm_rep_add(f, k->rep);
        add_affinity(f, fd, k->client, 3, now, NULL);
        contract_end(f, now, true);
    }
    return CONTRACT_OK;
}

// --- Consegna e affinita' ----------------------------------------------------------------------

static void heart_reached(farm *f, const farmdata *fd, int client, unsigned heart, int64_t t) {
    farm_mail m = {.kind = MAIL_HEART, .client = (int8_t)client, .param = (uint8_t)heart, .time = t, .res = -1};
    mail_post(f, &m);
    if (heart == 4) {
        // Premio unico: ₽ e il prodotto preferito piu' prezioso, a 3 stelle.
        const fd_client *c = &fd->clients[client];
        int best = c->prefs[0];
        for (unsigned k = 1; k < c->pref_count; k++)
            if (fd->res[c->prefs[k]].price > fd->res[best].price) best = c->prefs[k];
        uint32_t price = fd->res[best].price ? fd->res[best].price : 1;
        farm_mail p = {.kind = MAIL_PRIZE, .client = (int8_t)client, .time = t, .money = 1500, .res = (int16_t)best,
                       .stars = 3, .qty = (uint16_t)(1000 / price ? 1000 / price : 1)};
        mail_post(f, &p);
    }
    // Terzo cuore: il cliente svela una ricetta segreta.
    if (heart == 3) lab_secret_discover(f, fd, (uint32_t)t ^ (uint32_t)client * 2654435761u, SECRET_BY_HEART, client, t);
    if (heart == 5 && !f->orders[FARM_SLOT_HEART].kind) new_heart(f, fd, client, t, &f->orders[FARM_SLOT_HEART]);
}

static void add_affinity(farm *f, const farmdata *fd, int client, unsigned pts, int64_t t, orders_result *out) {
    if (client < 0 || client >= FD_CLIENTS_MAX || (unsigned)client >= fd->client_count) return;
    farm_client *c = &f->clients[client];
    c->points = (uint16_t)(c->points + pts > 60000 ? 60000 : c->points + pts);
    unsigned h = orders_hearts(f, client);
    for (unsigned k = 1; k <= h; k++) {
        if (c->reached & (1u << (k - 1))) continue;
        c->reached |= (uint8_t)(1u << (k - 1));
        if (out) out->heart = k;
        heart_reached(f, fd, client, k, t);
    }
}

static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

orders_status orders_deliver(farm *f, const farmdata *fd, unsigned slot, int64_t now, orders_result *out) {
    orders_result dummy;
    if (!out) out = &dummy;
    memset(out, 0, sizeof(*out));
    if (slot >= FARM_ORDER_SLOTS || !f->orders[slot].kind) return ORD_NONE;
    farm_order *o = &f->orders[slot];
    if (now >= o->expires) return ORD_EXPIRED;
    for (unsigned k = 0; k < o->n; k++)
        if (orders_stock(f, o->res[k], o->stars[k]) < o->qty[k]) return ORD_MISSING;
    for (unsigned k = 0; k < o->n; k++) take_min(f, o->res[k], o->stars[k], o->qty[k]);
    f->money += o->money;
    stats_income(f, INCOME_ORDERS, o->money, now);
    {
        farm_event e = {.t = now, .kind = EV_ORDER, .param = o->kind, .place = -1, .res = -1, .species = o->species,
                        .money = o->money};
        events_add(f, &e);
    }
    out->money = o->money;
    out->rep = o->rep;
    out->levels_up = farm_rep_add(f, o->rep);
    f->orders_done++;
    tasks_note(f, TASK_ORDER, -1, 1, now);
    if (o->kind == ORDER_LEGEND) {
        if (!legend_got(f, o->species) && f->legends_got_n < FARM_LEGENDS_GOT)
            f->legends_got[f->legends_got_n++] = o->species;
        farm_mail m = {.kind = MAIL_LEGEND, .client = o->client, .time = now, .res = -1, .species = o->species,
                       .pid = mix((uint32_t)o->posted ^ o->species)};
        mail_post(f, &m);
    }
    farm_order done = *o;
    memset(o, 0, sizeof(*o));
    if (done.client >= 0) add_affinity(f, fd, done.client, 1, now, out);
    return ORD_OK;
}

// --- Minuto della simulazione -------------------------------------------------------------------

void orders_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep) {
    if (!fd->client_count) return;
    for (unsigned k = 0; k < FARM_ORDER_SLOTS; k++) {
        farm_order *o = &f->orders[k];
        if (!o->kind || t < o->expires) continue;
        if (o->client >= 0 && (o->kind == ORDER_NORMAL || o->kind == ORDER_HEART)) {
            farm_client *c = &f->clients[o->client];
            c->points = c->points > ORDERS_EXPIRE_LOSS ? (uint16_t)(c->points - ORDERS_EXPIRE_LOSS) : 0;
        }
        memset(o, 0, sizeof(*o));
        rep->orders_expired++;
    }
    if (!f->next_order) f->next_order = t + 60; // primo ordine dopo un'ora
    if (t >= f->next_order) {
        for (unsigned k = 0; k < legacy_orders(f); k++) { // 4 con la miglioria "Bacheca degli ordini"
            if (f->orders[k].kind) continue;
            if (new_normal(f, fd, t, &f->orders[k])) rep->orders_new++;
            break;
        }
        uint32_t s = seed_at(t, SALT_ORDER ^ 0x47415021u);
        f->next_order = t + ORDERS_GAP_MIN + next(&s) % (ORDERS_GAP_MAX - ORDERS_GAP_MIN + 1);
    }
    if (t % 60) return;

    // All'ora piena: fiera, cliente speciale, contratti.
    sim_date d;
    sim_date_from_minutes(t, &d);
    if (d.wday == 0 && d.hour == 8 && !f->orders[FARM_SLOT_FAIR].kind &&
        new_fair(f, fd, t, town_grand_fair(f, fd, &d), &f->orders[FARM_SLOT_FAIR]))
        rep->orders_new++;
    int sc = special_client(fd);
    int32_t ym = d.year * 12 + (d.month - 1);
    if (sc >= 0 && d.hour == 9 && f->reputation >= fd->clients[sc].reputation && f->legend_month != ym &&
        !f->orders[FARM_SLOT_LEGEND].kind) {
        unsigned day = orders_legend_day(d.year, d.month);
        if ((unsigned)d.day >= day) {
            f->legend_month = ym; // anche se non c'e' un leggendario da dare: uno al mese
            if (new_legend(f, fd, gd, sc, t, &f->orders[FARM_SLOT_LEGEND])) rep->orders_new++;
        }
    }
    // Compleanno del fattore: il cliente speciale arriva di sicuro.
    if (sc >= 0 && d.hour == STORY_BIRTHDAY_HOUR && story_is_birthday(f, &d) && !f->orders[FARM_SLOT_LEGEND].kind &&
        new_legend(f, fd, gd, sc, t, &f->orders[FARM_SLOT_LEGEND]))
        rep->orders_new++;
    // Notte delle lanterne: un cliente speciale in piu' il primo giorno.
    if (sc >= 0 && d.hour == 9 && d.month == 10 && d.day == 24 && f->reputation >= fd->clients[sc].reputation &&
        !f->orders[FARM_SLOT_LEGEND].kind && new_legend(f, fd, gd, sc, t, &f->orders[FARM_SLOT_LEGEND]))
        rep->orders_new++;
    // Citta' (livello 5): una seconda visita nell'altra meta' del mese.
    if (sc >= 0 && d.hour == 9 && f->reputation >= fd->clients[sc].reputation && f->town.legend2_month != ym &&
        !f->orders[FARM_SLOT_LEGEND].kind && town_level(f, fd) >= 5 &&
        (unsigned)d.day >= town_legend_day2(d.year, d.month)) {
        f->town.legend2_month = ym;
        if (new_legend(f, fd, gd, sc, t, &f->orders[FARM_SLOT_LEGEND])) rep->orders_new++;
    }
    int32_t week = orders_week(t);
    farm_contract *k = &f->contract;
    if (k->active) {
        if (week - k->week > (int32_t)k->delivered) {
            contract_end(f, t, false);
            rep->contracts_broken++;
        }
    } else if (f->reputation >= ORDERS_CONTRACT_REPUTATION && k->week != week) {
        new_contract(f, fd, t, week);
    }
}
