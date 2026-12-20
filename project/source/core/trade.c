#include "trade.h"

#include "town.h"
#include "events.h"

#include <string.h>

#include "away.h"
#include "lab.h"
#include "mail.h"
#include "market.h"
#include "orders.h"

#define SALT_AUCTION 0x41554354u
#define SALT_VENDOR 0x56454E44u
#define SALT_BARTER 0x42415254u
#define SALT_CONTEST 0x434F4E54u
#define AUCTION_EGG_VALUE 6000u

const char *trade_status_str(trade_status s) {
    switch (s) {
    case TRADE_OK: return "Fatto";
    case TRADE_CLOSED: return "Chiuso";
    case TRADE_ARGS: return "Scelta non valida";
    case TRADE_NO_MONEY: return "Pokedollari insufficienti";
    case TRADE_NO_STOCK: return "Non ce n'e' abbastanza in magazzino";
    case TRADE_LOW_BID: return "L'offerta deve superare quella gia' fatta";
    case TRADE_SOLD_OUT: return "Esaurito";
    case TRADE_DONE: return "Gia' fatto";
    }
    return "?";
}

static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x ? x : 1;
}

static uint32_t next(uint32_t *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

static int64_t day_index(int64_t t) {
    return t >= 0 ? t / SIM_MINUTES_PER_DAY : -((-t + SIM_MINUTES_PER_DAY - 1) / SIM_MINUTES_PER_DAY);
}

// Primo minuto del lunedi' della settimana che contiene t.
static int64_t monday_start(int64_t t) {
    sim_date d;
    sim_date_from_minutes(t, &d);
    return (day_index(t) - (d.wday + 6) % 7) * SIM_MINUTES_PER_DAY;
}

static uint32_t value_of(const farmdata *fd, int res, unsigned stars, unsigned qty) {
    return (uint32_t)((float)fd->res[res].price * market_star_mult(stars) * (float)qty + 0.5f);
}

// --- Asta ------------------------------------------------------------------------------------

void trade_auction_lots(const farmdata *fd, const gamedata *gd, int32_t week, farm_lot out[FARM_LOTS]) {
    memset(out, 0, FARM_LOTS * sizeof(farm_lot));
    uint32_t s = mix((uint32_t)week ^ SALT_AUCTION);
    // Lotti possibili: risorse rare a 3 stelle, una pietra, Caramelle Rare, un uovo cromatico.
    farm_lot cand[8];
    unsigned nc = 0;
    static const struct {
        const char *key;
        uint8_t stars;
        uint16_t qty;
    } RES[] = {{"fossile", 3, 3}, {"perle", 3, 20}, {"cristalli", 3, 10}, {"caramella", 1, 2}, {"polvere", 3, 15}};
    for (unsigned k = 0; k < sizeof(RES) / sizeof(RES[0]); k++) {
        int r = fd_res_find(fd, RES[k].key);
        if (r < 0) continue;
        cand[nc++] = (farm_lot){LOT_RES, (int16_t)r, RES[k].stars, RES[k].qty, 0, 0, 0, 0};
    }
    int stones[16];
    unsigned ns = 0;
    for (unsigned r = 0; r < fd->res_count && ns < 16; r++)
        if (fd->res[r].cat == RES_ITEM && !strncmp(fd->res[r].key, "pietra", 6)) stones[ns++] = (int)r;
    uint32_t pick = next(&s);
    if (ns) cand[nc++] = (farm_lot){LOT_RES, (int16_t)stones[pick % ns], 1, 1, 0, 0, 0, 0};
    unsigned egg = away_base_species(fd, gd, 0xFFFFFFFFu, next(&s));
    if (egg) cand[nc++] = (farm_lot){LOT_EGG, -1, 0, 1, (uint16_t)egg, AUCTION_EGG_VALUE, 0, 0};
    for (unsigned k = 0; k < FARM_LOTS && nc; k++) {
        unsigned i = next(&s) % nc;
        farm_lot l = cand[i];
        cand[i] = cand[--nc];
        if (l.kind == LOT_RES) l.value = value_of(fd, l.res, l.stars, l.qty);
        // Offerta degli NPC: da 0,9 a 1,49 volte il valore.
        l.rival = (uint32_t)((uint64_t)l.value * (90 + next(&s) % 60) / 100);
        out[k] = l;
    }
}

static void auction_close(farm *f, int64_t t, sim_report *rep) {
    farm_auction *a = &f->auction;
    for (unsigned k = 0; k < FARM_LOTS; k++) {
        farm_lot *l = &a->lots[k];
        if (!l->kind || !l->bid) continue;
        farm_mail m = {.client = -1, .param = (uint8_t)k, .time = t, .res = -1};
        if (l->bid > l->rival) {
            m.kind = MAIL_AUCTION_WON;
            if (l->kind == LOT_EGG) {
                m.species = l->species;
                m.stars = MAIL_FLAG_EGG | MAIL_FLAG_SHINY;
                m.pid = mix((uint32_t)a->week ^ l->species ^ 0x45474721u);
            } else {
                m.res = l->res, m.stars = l->stars, m.qty = l->qty;
            }
            if (rep) rep->auctions_won++;
            farm_event e = {.t = t, .kind = EV_AUCTION, .place = -1, .res = m.res, .qty = m.qty, .species = m.species,
                            .money = l->bid};
            events_add(f, &e);
        } else {
            m.kind = MAIL_AUCTION_LOST;
            m.money = l->bid; // l'offerta torna indietro
        }
        mail_post(f, &m);
    }
    a->resolved = true;
}

static void auction_refresh(farm *f, const farmdata *fd, const gamedata *gd, int64_t t) {
    int32_t week = orders_week(t);
    if (f->auction.week == week) return;
    // Settimana nuova con offerte ancora aperte (non dovrebbe succedere): si chiudono.
    if (f->auction.week && !f->auction.resolved) auction_close(f, t, NULL);
    f->auction.week = week;
    f->auction.resolved = false;
    trade_auction_lots(fd, gd, week, f->auction.lots);
}

trade_status trade_bid(farm *f, const farmdata *fd, const gamedata *gd, unsigned lot, uint32_t amount, int64_t now) {
    sim_date d;
    sim_date_from_minutes(now, &d);
    if (d.wday != 0 || d.hour >= TRADE_AUCTION_END_HOUR) return TRADE_CLOSED;
    auction_refresh(f, fd, gd, now);
    if (f->auction.resolved) return TRADE_CLOSED;
    if (lot >= FARM_LOTS || !f->auction.lots[lot].kind) return TRADE_ARGS;
    farm_lot *l = &f->auction.lots[lot];
    if (amount <= l->bid) return TRADE_LOW_BID;
    uint32_t extra = amount - l->bid;
    if (f->money < (int64_t)extra) return TRADE_NO_MONEY;
    f->money -= extra;
    l->bid = amount;
    return TRADE_OK;
}

// --- Venditore ambulante ------------------------------------------------------------------

unsigned trade_vendor_visits(int64_t minute, bool extra, int64_t starts[TRADE_VENDOR_VISITS]) {
    int64_t monday = monday_start(minute);
    uint32_t s = mix((uint32_t)orders_week(minute) ^ SALT_VENDOR);
    unsigned n = 1 + next(&s) % 2;
    unsigned day0 = next(&s) % 7, day1 = (day0 + 1 + next(&s) % 6) % 7;
    unsigned days[2] = {day0 < day1 ? day0 : day1, day0 < day1 ? day1 : day0};
    if (n == 1) days[0] = day0;
    for (unsigned k = 0; k < n; k++)
        starts[k] = monday + (int64_t)days[k] * SIM_MINUTES_PER_DAY + (int64_t)(9 + next(&s) % 8) * 60;
    if (extra) {
        // Stazione del paese: una visita in piu', in un giorno libero (le altre non cambiano).
        uint32_t e = mix((uint32_t)orders_week(minute) ^ SALT_VENDOR ^ 0x53544E21u);
        unsigned free_days[7], nf = 0;
        for (unsigned dd = 0; dd < 7; dd++) {
            bool used = false;
            for (unsigned k = 0; k < n; k++) used |= days[k] == dd;
            if (!used) free_days[nf++] = dd;
        }
        unsigned dd = free_days[next(&e) % nf];
        starts[n++] = monday + (int64_t)dd * SIM_MINUTES_PER_DAY + (int64_t)(9 + next(&e) % 8) * 60;
    }
    return n;
}

static void vendor_items(const farmdata *fd, const gamedata *gd, int64_t start, vendor_view *v) {
    uint32_t s = mix((uint32_t)start ^ SALT_VENDOR);
    int cand[128];
    unsigned nc = 0;
    int cr = fd_res_find(fd, "cristalli");
    if (cr >= 0) cand[nc++] = cr;
    for (unsigned r = 0; r < fd->res_count && nc < 128; r++) {
        fd_res_cat c = fd->res[r].cat;
        if (fd->res[r].price && (c == RES_TOOL || c == RES_CONSUMABLE || c == RES_ITEM)) cand[nc++] = (int)r;
    }
    v->n = 0;
    unsigned want = 4 + next(&s) % 3;
    // A volte un uovo di una specie lontana (serve la ROM).
    if (next(&s) % 100 < 25) {
        unsigned sp = away_base_species(fd, gd, 0xFFFFFFFFu, next(&s));
        if (sp) v->items[v->n++] = (vendor_item){VENDOR_EGG, -1, (uint16_t)sp, 1, 3000 + next(&s) % 5001};
    }
    // Appunti di una ricetta segreta (seme a parte: gli altri oggetti non cambiano).
    if (fd->secret_count) {
        uint32_t ns = mix((uint32_t)start ^ SALT_VENDOR ^ 0x4E4F5445u);
        if (ns % 100 < TRADE_NOTE_PERCENT) v->items[v->n++] = (vendor_item){VENDOR_NOTE, -1, 0, 1, 2500 + (ns >> 8) % 1501};
    }
    while (v->n < want && nc) {
        unsigned i = next(&s) % nc;
        int r = cand[i];
        cand[i] = cand[--nc];
        uint32_t mult = 360 + next(&s) % 91; // x3,6 - x4,5
        uint32_t price = (uint32_t)(((uint64_t)fd->res[r].price * mult + 99) / 100);
        uint8_t limit = (uint8_t)(fd->res[r].cat == RES_ITEM ? 1 + next(&s) % 2 : 1 + next(&s) % 5);
        v->items[v->n++] = (vendor_item){VENDOR_RES, (int16_t)r, 0, limit, price};
    }
}

void trade_vendor(const farm *f, const farmdata *fd, const gamedata *gd, int64_t now, vendor_view *out) {
    memset(out, 0, sizeof(*out));
    int64_t starts[TRADE_VENDOR_VISITS];
    unsigned n = trade_vendor_visits(now, town_level(f, fd) >= 4, starts);
    for (unsigned k = 0; k < n; k++) {
        if (now < starts[k] || now >= starts[k] + TRADE_VENDOR_HOURS * 60) continue;
        out->present = true;
        out->start = starts[k];
        out->end = starts[k] + TRADE_VENDOR_HOURS * 60;
        vendor_items(fd, gd, starts[k], out);
    }
}

unsigned trade_vendor_left(const farm *f, const vendor_view *v, unsigned item) {
    if (!v->present || item >= v->n) return 0;
    unsigned bought = f->vendor.visit == v->start ? f->vendor.bought[item] : 0;
    return v->items[item].limit > bought ? v->items[item].limit - bought : 0;
}

trade_status trade_vendor_buy(farm *f, const farmdata *fd, const gamedata *gd, unsigned item, unsigned qty, int64_t now) {
    vendor_view v;
    trade_vendor(f, fd, gd, now, &v);
    if (!v.present) return TRADE_CLOSED;
    if (item >= v.n || !qty) return TRADE_ARGS;
    if (qty > trade_vendor_left(f, &v, item)) return TRADE_SOLD_OUT;
    const vendor_item *it = &v.items[item];
    uint64_t cost = (uint64_t)it->price * qty;
    if (f->money < (int64_t)cost) return TRADE_NO_MONEY;
    if (it->kind == VENDOR_NOTE && !lab_secrets_left(f, fd)) return TRADE_DONE; // tutte gia' scoperte
    if (f->vendor.visit != v.start) {
        memset(&f->vendor, 0, sizeof(f->vendor));
        f->vendor.visit = v.start;
    }
    f->money -= (int64_t)cost;
    f->vendor.bought[item] = (uint8_t)(f->vendor.bought[item] + qty);
    if (it->kind == VENDOR_EGG) {
        farm_mail m = {.kind = MAIL_VENDOR_EGG, .client = -1, .time = now, .res = -1, .species = it->species,
                       .stars = MAIL_FLAG_EGG, .pid = mix((uint32_t)v.start ^ it->species)};
        mail_post(f, &m);
    } else if (it->kind == VENDOR_NOTE) {
        lab_secret_discover(f, fd, (uint32_t)v.start ^ 0x4E4F5445u, SECRET_BY_VENDOR, -1, now);
    } else {
        farm_stock_add(&f->stock, it->res, 1, qty);
    }
    return TRADE_OK;
}

// --- Baratto ---------------------------------------------------------------------------------

void trade_barter_refresh(farm *f, const farmdata *fd, int64_t now) {
    int32_t day = (int32_t)day_index(now) + 1; // mai 0
    farm_barters *b = &f->barter;
    if (b->day == day) return;
    memset(b, 0, sizeof(*b));
    b->day = day;
    sim_date d;
    sim_date_from_minutes(now, &d);
    uint32_t s = mix(sim_day_seed(d.year, d.month, d.day, SALT_BARTER));
    // Si da' qualcosa che la fattoria sa fare, si riceve qualcos'altro (niente oggetti rari).
    int give[128], get[128];
    unsigned ng = 0, nr = 0;
    for (unsigned r = 0; r < fd->res_count && r < 128; r++) {
        const fd_res *x = &fd->res[r];
        if (!x->price || x->cat == RES_ITEM || x->cat == RES_POKEMON || x->cat == RES_DECOR) continue;
        get[nr++] = (int)r;
        if (orders_can_make(f, fd, (int)r)) give[ng++] = (int)r;
    }
    if (!ng || nr < 2) return;
    unsigned want = 2 + next(&s) % 2;
    for (unsigned tries = 0; b->n < want && tries < 40; tries++) {
        int g = give[next(&s) % ng], r;
        do r = get[next(&s) % nr];
        while (r == g);
        uint32_t pg = fd->res[g].price, pr = fd->res[r].price;
        float target = 100.0f * (float)(1 + f->reputation) * (float)(70 + next(&s) % 61) / 100.0f;
        uint32_t gq = (uint32_t)(target / (float)pg + 0.5f);
        if (gq < 1) gq = 1;
        uint32_t rq = (uint32_t)(TRADE_BARTER_SHARE * (float)gq * (float)pg / (float)pr);
        if (rq < 1) rq = 1;
        // Il minimo da dare per ricevere rq unita' restando sotto il 90%.
        gq = (uint32_t)((float)rq * (float)pr / (TRADE_BARTER_SHARE * (float)pg) + 0.999f);
        if (gq < 1) gq = 1;
        float share = (float)rq * (float)pr / ((float)gq * (float)pg);
        if (gq > 999 || share < 0.75f || share > TRADE_BARTER_SHARE + 1e-4f) continue; // arrotondamenti cattivi
        b->offers[b->n++] = (farm_barter){(int16_t)g, (int16_t)r, (uint16_t)gq, (uint16_t)rq, false};
    }
}

trade_status trade_barter_accept(farm *f, const farmdata *fd, unsigned k, int64_t now) {
    trade_barter_refresh(f, fd, now);
    farm_barters *b = &f->barter;
    if (k >= b->n) return TRADE_ARGS;
    farm_barter *o = &b->offers[k];
    if (o->taken) return TRADE_DONE;
    if (!farm_stock_take(&f->stock, o->give, o->give_qty)) return TRADE_NO_STOCK;
    farm_stock_add(&f->stock, o->get, 1, o->get_qty);
    o->taken = true;
    return TRADE_OK;
}

// --- Concorso --------------------------------------------------------------------------------

void trade_contest_refresh(farm *f, const farmdata *fd, int64_t now) {
    int32_t week = orders_week(now);
    farm_contest *c = &f->contest;
    if (c->week == week) return;
    memset(c, 0, sizeof(*c));
    c->week = week;
    c->res = -1;
    uint32_t s = mix((uint32_t)week ^ SALT_CONTEST);
    // Prodotti dei laboratori (cibo e materiali).
    int cand[64];
    unsigned nc = 0;
    for (unsigned k = 0; k < fd->recipe_count && nc < 64; k++) {
        int p = fd->recipes[k].product;
        fd_res_cat cat = fd->res[p].cat;
        bool dup = false;
        for (unsigned j = 0; j < nc; j++) dup |= cand[j] == p;
        if (!dup && (cat == RES_FOOD || cat == RES_PRODUCT)) cand[nc++] = p;
    }
    if (!nc) return;
    c->res = (int16_t)cand[next(&s) % nc];
    for (unsigned k = 0; k < 3; k++) c->rivals[k] = (uint16_t)(140 + next(&s) % 120);
}

// Livello del luogo che fa il prodotto (il migliore posseduto, 1 se nessuno).
static unsigned maker_level(const farm *f, const farmdata *fd, int res) {
    unsigned lvl = 1;
    if (fd->res[res].place >= 0 && f->places[fd->res[res].place].owned) lvl = f->places[fd->res[res].place].level;
    for (unsigned k = 0; k < fd->recipe_count; k++) {
        const fd_recipe *r = &fd->recipes[k];
        if (r->product == res && f->places[r->place].owned && f->places[r->place].level > lvl)
            lvl = f->places[r->place].level;
    }
    return lvl;
}

unsigned trade_contest_preview(const farm *f, const farmdata *fd) {
    const farm_contest *c = &f->contest;
    if (c->res < 0 || farm_stock_count(&f->stock, c->res) < TRADE_CONTEST_UNITS) return 0;
    unsigned left = TRADE_CONTEST_UNITS, stars = 0;
    for (unsigned st = 3; st >= 1 && left; st--) {
        uint32_t have = farm_stock_count_stars(&f->stock, c->res, st), t = have < left ? have : left;
        stars += t * st;
        left -= t;
    }
    return stars * 20 + maker_level(f, fd, c->res) * 10;
}

trade_status trade_contest_deliver(farm *f, const farmdata *fd, int64_t now) {
    trade_contest_refresh(f, fd, now);
    farm_contest *c = &f->contest;
    sim_date d;
    sim_date_from_minutes(now, &d);
    if (c->res < 0 || c->resolved || (d.wday == 0 && d.hour >= TRADE_CONTEST_END_HOUR)) return TRADE_CLOSED;
    if (c->delivered) return TRADE_DONE;
    unsigned score = trade_contest_preview(f, fd);
    if (!score) return TRADE_NO_STOCK;
    // Si consegnano le 5 unita' migliori.
    unsigned left = TRADE_CONTEST_UNITS;
    for (unsigned st = 3; st >= 1 && left; st--) {
        uint32_t have = farm_stock_count_stars(&f->stock, c->res, st), t = have < left ? have : left;
        if (t) farm_stock_take_stars(&f->stock, c->res, st, t);
        left -= t;
    }
    c->score = (uint16_t)score;
    c->delivered = true;
    return TRADE_OK;
}

static void contest_close(farm *f, int64_t t, sim_report *rep) {
    farm_contest *c = &f->contest;
    c->resolved = true;
    if (!c->delivered) return;
    unsigned rank = 1;
    for (unsigned k = 0; k < 3; k++) rank += c->rivals[k] >= c->score;
    static const uint32_t MONEY[3] = {2000, 1000, 500};
    static const uint8_t REP[3] = {5, 3, 2};
    farm_mail m = {.kind = MAIL_CONTEST, .client = -1, .param = (uint8_t)rank, .time = t, .res = -1};
    if (rank <= 3) {
        m.money = MONEY[rank - 1] * (5 + f->reputation) / 5;
        farm_rep_add(f, REP[rank - 1]);
        f->medals[rank - 1]++;
    }
    mail_post(f, &m);
    if (rep) rep->contest_rank = (uint8_t)rank;
}

// --- Minuto della simulazione -------------------------------------------------------------------

void trade_minute(farm *f, const farmdata *fd, const gamedata *gd, int64_t t, sim_report *rep) {
    if (t % 60) return;
    sim_date d;
    sim_date_from_minutes(t, &d);
    if (d.hour == 0 || f->barter.day != (int32_t)day_index(t) + 1) trade_barter_refresh(f, fd, t);
    auction_refresh(f, fd, gd, t);
    trade_contest_refresh(f, fd, t);
    if (d.wday == 0 && d.hour == TRADE_AUCTION_END_HOUR && !f->auction.resolved) auction_close(f, t, rep);
    if (d.wday == 0 && d.hour == TRADE_CONTEST_END_HOUR && !f->contest.resolved) contest_close(f, t, rep);
}
