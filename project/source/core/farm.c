#include "farm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "savefile.h"

#define MAGIC "PKFATTOR"
#define HDR_SIZE 32

const char *farm_status_str(farm_status s) {
    switch (s) {
    case FARM_OK: return "ok";
    case FARM_NEW: return "nuova partita";
    case FARM_ERR_IO: return "file non leggibile";
    case FARM_ERR_CORRUPT: return "file danneggiato";
    case FARM_ERR_VERSION: return "file di una versione piu' nuova";
    }
    return "?";
}

// --- Magazzino ------------------------------------------------------------------------

bool farm_stock_add(farm_stock *s, int res, unsigned stars, uint32_t qty) {
    if (res < 0 || !qty) return res >= 0;
    if (stars < 1) stars = 1;
    if (stars > 3) stars = 3;
    for (unsigned i = 0; i < s->n; i++) {
        if (s->v[i].res == res && s->v[i].stars == stars) {
            s->v[i].qty = s->v[i].qty > UINT32_MAX - qty ? UINT32_MAX : s->v[i].qty + qty;
            return true;
        }
    }
    if (s->n == s->cap) {
        unsigned cap = s->cap ? s->cap * 2 : 16;
        farm_stack *v = realloc(s->v, cap * sizeof(*v));
        if (!v) return false;
        s->v = v;
        s->cap = cap;
    }
    s->v[s->n++] = (farm_stack){(int16_t)res, (uint8_t)stars, qty};
    return true;
}

uint32_t farm_stock_count(const farm_stock *s, int res) {
    uint64_t n = 0;
    for (unsigned i = 0; i < s->n; i++)
        if (s->v[i].res == res) n += s->v[i].qty;
    return n > UINT32_MAX ? UINT32_MAX : (uint32_t)n;
}

uint32_t farm_stock_total(const farm_stock *s) {
    uint64_t n = 0;
    for (unsigned i = 0; i < s->n; i++) n += s->v[i].qty;
    return n > UINT32_MAX ? UINT32_MAX : (uint32_t)n;
}

static void stock_compact(farm_stock *s) {
    unsigned w = 0;
    for (unsigned i = 0; i < s->n; i++)
        if (s->v[i].qty) s->v[w++] = s->v[i];
    s->n = w;
}

bool farm_stock_take(farm_stock *s, int res, uint32_t qty) {
    if (farm_stock_count(s, res) < qty) return false;
    for (unsigned stars = 1; stars <= 3 && qty; stars++) {
        for (unsigned i = 0; i < s->n && qty; i++) {
            farm_stack *st = &s->v[i];
            if (st->res != res || st->stars != stars) continue;
            uint32_t t = st->qty < qty ? st->qty : qty;
            st->qty -= t;
            qty -= t;
        }
    }
    stock_compact(s);
    return true;
}

void farm_stock_free(farm_stock *s) {
    free(s->v);
    memset(s, 0, sizeof(*s));
}

unsigned farm_capacity(const farm *f, int place) {
    if (place < 0 || (unsigned)place >= f->place_count) return 0;
    return fd_level_capacity(f->places[place].level);
}

uint32_t farm_collect(farm *f, int place) {
    if (place < 0 || (unsigned)place >= f->place_count) return 0;
    farm_stock *d = &f->places[place].deposit;
    uint32_t moved = 0;
    for (unsigned i = 0; i < d->n; i++) {
        if (!farm_stock_add(&f->stock, d->v[i].res, d->v[i].stars, d->v[i].qty)) break;
        moved += d->v[i].qty;
        d->v[i].qty = 0;
    }
    stock_compact(d);
    return moved;
}

uint32_t farm_collect_all(farm *f) {
    uint32_t n = 0;
    for (unsigned p = 0; p < f->place_count; p++) n += farm_collect(f, (int)p);
    return n;
}

// --- Pokemon --------------------------------------------------------------------------

int farm_mon_find(const farm *f, uint32_t id) {
    for (unsigned i = 0; i < f->mon_count; i++)
        if (f->mons[i].id == id) return (int)i;
    return -1;
}

static farm_mon *mon_append(farm *f) {
    farm_mon *v = realloc(f->mons, (f->mon_count + 1) * sizeof(*v));
    if (!v) return NULL;
    f->mons = v;
    farm_mon *m = &v[f->mon_count++];
    memset(m, 0, sizeof(*m));
    m->place = -1;
    return m;
}

int farm_add_internal(farm *f, const gamedata *gd, uint16_t species, uint8_t level, uint32_t pid,
                      const uint8_t ivs[6]) {
    farm_mon *m = mon_append(f);
    if (!m) return -1;
    m->id = f->next_mon_id++;
    m->origin = MON_INTERNAL;
    m->pid = pid;
    m->species = species;
    m->level = level;
    const gd_species *sp = gd ? gd_species_get(gd, species) : NULL;
    m->exp = sp ? gd_exp_for_level(sp->growth, level) : 0;
    memcpy(m->ivs, ivs, 6);
    m->friendship = 70;
    m->energy = FARM_ENERGY_MAX;
    if (sp && sp->name) snprintf(m->nickname, sizeof(m->nickname), "%s", sp->name);
    return (int)(f->mon_count - 1);
}

int farm_slot_mon(const farm *f, int place, unsigned slot) {
    for (unsigned i = 0; i < f->mon_count; i++)
        if (f->mons[i].place == place && f->mons[i].slot == slot) return (int)i;
    return -1;
}

unsigned farm_place_workers(const farm *f, int place) {
    unsigned n = 0;
    for (unsigned i = 0; i < f->mon_count; i++) n += f->mons[i].place == place;
    return n;
}

farm_assign_result farm_assign(farm *f, const farmdata *fd, unsigned mon, int place, unsigned slot) {
    if (mon >= f->mon_count || place < 0 || (unsigned)place >= f->place_count) return ASSIGN_NOT_OWNED;
    if (fd->places[place].kind == PLACE_SERVICE) return ASSIGN_NOT_WORK;
    const farm_place *p = &f->places[place];
    if (!p->owned) return ASSIGN_NOT_OWNED;
    if (slot >= fd_level_slots(p->level)) return ASSIGN_NO_SLOT;
    int other = farm_slot_mon(f, place, slot);
    if (other >= 0 && (unsigned)other != mon) return ASSIGN_TAKEN;
    f->mons[mon].place = (int16_t)place;
    f->mons[mon].slot = (uint8_t)slot;
    return ASSIGN_OK;
}

void farm_unassign(farm *f, unsigned mon) {
    if (mon >= f->mon_count) return;
    f->mons[mon].place = -1;
    f->mons[mon].slot = 0;
}

bool farm_set_choice(farm *f, const farmdata *fd, int place, int choice) {
    if (place < 0 || (unsigned)place >= f->place_count) return false;
    farm_place *p = &f->places[place];
    const fd_place *fp = &fd->places[place];
    if (fp->kind == PLACE_FIELD) {
        if (choice < 0 || (unsigned)choice >= fd->res_count) return false;
        const fd_res *r = &fd->res[choice];
        if (r->place != place || r->level > p->level) return false;
        if (p->choice != choice) p->acc = 0;
    } else if (fp->kind == PLACE_LAB) {
        if (choice < 0 || (unsigned)choice >= fd->recipe_count) return false;
        const fd_recipe *r = &fd->recipes[choice];
        if (r->place != place || r->level > p->level) return false;
        if (p->choice != choice && p->batch && p->choice >= 0) {
            // Ricetta cambiata a meta': gli ingredienti tornano in magazzino.
            const fd_recipe *old = &fd->recipes[p->choice];
            for (unsigned i = 0; i < old->n_in; i++) farm_stock_add(&f->stock, old->in[i].res, 1, old->in[i].qty);
            p->batch = false;
            p->progress = 0;
        }
    } else {
        return false;
    }
    p->choice = (int16_t)choice;
    return true;
}

// --- Mestieri -------------------------------------------------------------------------

int farm_job_index(farm *f, uint32_t pid, uint32_t otid, int place, bool create) {
    for (unsigned i = 0; i < f->job_count; i++) {
        const farm_job *j = &f->jobs[i];
        if (j->pid == pid && j->otid == otid && j->place == place) return (int)i;
    }
    if (!create) return -1;
    farm_job *v = realloc(f->jobs, (f->job_count + 1) * sizeof(*v));
    if (!v) return -1;
    f->jobs = v;
    v[f->job_count] = (farm_job){pid, otid, (int16_t)place, 0};
    return (int)f->job_count++;
}

uint32_t farm_job_minutes(const farm *f, uint32_t pid, uint32_t otid, int place) {
    int i = farm_job_index((farm *)f, pid, otid, place, false);
    return i < 0 ? 0 : f->jobs[i].minutes;
}

void farm_job_add(farm *f, uint32_t pid, uint32_t otid, int place, uint32_t minutes) {
    int i = farm_job_index(f, pid, otid, place, true);
    if (i >= 0) f->jobs[i].minutes += minutes;
}

unsigned farm_job_level(uint32_t minutes) {
    // Ore lavorate per arrivare a ogni livello: 1 subito, 10 dopo 500 ore.
    static const uint32_t HOURS[FARM_JOB_MAX] = {0, 10, 25, 50, 90, 140, 200, 280, 380, 500};
    unsigned lvl = 1;
    for (unsigned i = 1; i < FARM_JOB_MAX; i++)
        if (minutes >= HOURS[i] * 60) lvl = i + 1;
    return lvl;
}

// --- Partita nuova --------------------------------------------------------------------

// I 3 lavoratori iniziali, uguali per tutti. Il PID definitivo (e l'ID allenatore)
// si fissano alla prima spedizione nella banca, quando l'allenatore e' noto.
typedef struct {
    const char *name;
    uint16_t fallback_id; // ID in Unbound, se mancano i dati del gioco
    uint8_t nature;
    const char *place;
} starter;

static const starter STARTERS[3] = {
    {"Bidoof", 452, 23, "orto"},     // Prudente: +Dif. Sp.
    {"Roggenrola", 577, 3, "-"},     // Decisa: +Attacco (per la Miniera)
    {"Combee", 468, 1, "-"},         // Schiva: +Attacco (per il Bosco)
};

static uint16_t species_by_name(const gamedata *gd, const char *name, uint16_t fallback) {
    if (!gd) return fallback;
    for (unsigned id = 1; id < gd->species_count; id++)
        if (gd->species[id].name && !strcmp(gd->species[id].name, name)) return (uint16_t)id;
    return fallback;
}

bool farm_new(farm *f, const farmdata *fd, const gamedata *gd, int64_t now) {
    memset(f, 0, sizeof(*f));
    f->created = f->last_seen = now;
    f->next_mon_id = 1;
    f->place_count = fd->place_count;
    f->places = calloc(fd->place_count, sizeof(farm_place));
    if (!f->places) return false;
    for (unsigned p = 0; p < fd->place_count; p++) {
        farm_place *fp = &f->places[p];
        fp->level = 1;
        fp->choice = -1;
        fp->owned = fd->places[p].price == 0;
        if (fd->places[p].kind == PLACE_FIELD) {
            for (unsigned r = 0; r < fd->res_count; r++) {
                if (fd->res[r].place == (int)p && fd->res[r].level == 1) {
                    fp->choice = (int16_t)r;
                    break;
                }
            }
        } else if (fd->places[p].kind == PLACE_LAB) {
            for (unsigned r = 0; r < fd->recipe_count; r++) {
                if (fd->recipes[r].place == (int)p && fd->recipes[r].level == 1) {
                    fp->choice = (int16_t)r;
                    break;
                }
            }
        }
    }
    static const uint8_t IVS[6] = {15, 15, 15, 15, 15, 15};
    for (unsigned i = 0; i < 3; i++) {
        const starter *s = &STARTERS[i];
        uint32_t base = 0x46415200u + i * 0x100u;
        uint32_t pid = base - base % 25 + s->nature;
        int m = farm_add_internal(f, gd, species_by_name(gd, s->name, s->fallback_id), 5, pid, IVS);
        if (m < 0) return false;
        int place = fd_place_find(fd, s->place);
        if (place >= 0) farm_assign(f, fd, (unsigned)m, place, 0);
    }
    return true;
}

void farm_free(farm *f) {
    for (unsigned p = 0; p < f->place_count; p++) farm_stock_free(&f->places[p].deposit);
    free(f->places);
    farm_stock_free(&f->stock);
    free(f->mons);
    free(f->jobs);
    memset(f, 0, sizeof(*f));
}

// --- Scrittura ------------------------------------------------------------------------

typedef struct {
    uint8_t *p;
    size_t n, cap;
    bool err;
} wbuf;

static uint8_t *w_reserve(wbuf *b, size_t n) {
    if (b->err) return NULL;
    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap : 1024;
        while (cap < b->n + n) cap *= 2;
        uint8_t *p = realloc(b->p, cap);
        if (!p) {
            b->err = true;
            return NULL;
        }
        b->p = p;
        b->cap = cap;
    }
    uint8_t *at = b->p + b->n;
    b->n += n;
    return at;
}

static void w8(wbuf *b, uint8_t v) {
    uint8_t *p = w_reserve(b, 1);
    if (p) *p = v;
}
static void w16(wbuf *b, uint16_t v) {
    uint8_t *p = w_reserve(b, 2);
    if (p) wr16(p, v);
}
static void w32(wbuf *b, uint32_t v) {
    uint8_t *p = w_reserve(b, 4);
    if (p) wr32(p, v);
}
static void w64(wbuf *b, int64_t v) {
    w32(b, (uint32_t)((uint64_t)v & 0xFFFFFFFFu));
    w32(b, (uint32_t)((uint64_t)v >> 32));
}
static void wf(wbuf *b, float v) {
    uint32_t u;
    memcpy(&u, &v, 4);
    w32(b, u);
}
static void wbytes(wbuf *b, const void *d, size_t n) {
    uint8_t *p = w_reserve(b, n);
    if (p) memcpy(p, d, n);
}
static void wkey(wbuf *b, const char *key) {
    char k[FD_KEY] = {0};
    for (unsigned i = 0; key && i < FD_KEY - 1 && key[i]; i++) k[i] = key[i];
    wbytes(b, k, FD_KEY);
}

// Apre una sezione: restituisce la posizione della lunghezza, da chiudere con sec_end.
static size_t sec_begin(wbuf *b, const char tag[4]) {
    wbytes(b, tag, 4);
    size_t at = b->n;
    w32(b, 0);
    return at;
}
static void sec_end(wbuf *b, size_t at) {
    if (!b->err) wr32(b->p + at, (uint32_t)(b->n - at - 4));
}

static void w_stock(wbuf *b, const farmdata *fd, const farm_stock *s) {
    unsigned n = 0;
    for (unsigned i = 0; i < s->n; i++) n += s->v[i].qty > 0;
    w32(b, n);
    for (unsigned i = 0; i < s->n; i++) {
        if (!s->v[i].qty) continue;
        wkey(b, fd->res[s->v[i].res].key);
        w8(b, s->v[i].stars);
        w32(b, s->v[i].qty);
    }
}

static const char *place_key(const farmdata *fd, int place) {
    return place >= 0 && (unsigned)place < fd->place_count ? fd->places[place].key : "";
}

bool farm_serialize(const farm *f, const farmdata *fd, uint8_t **out, size_t *size) {
    wbuf b = {0};
    w_reserve(&b, HDR_SIZE);

    size_t s = sec_begin(&b, "FARM");
    w64(&b, f->money);
    w8(&b, f->reputation);
    w64(&b, f->created);
    w64(&b, f->last_seen);
    w32(&b, f->next_mon_id);
    sec_end(&b, s);

    s = sec_begin(&b, "PLAC");
    w32(&b, f->place_count);
    for (unsigned p = 0; p < f->place_count; p++) {
        const farm_place *fp = &f->places[p];
        wkey(&b, fd->places[p].key);
        w8(&b, fp->owned);
        w8(&b, fp->level);
        // Scelta: chiave della risorsa (campo) o del prodotto della ricetta (laboratorio).
        const char *choice = "";
        if (fp->choice >= 0) {
            if (fd->places[p].kind == PLACE_FIELD) choice = fd->res[fp->choice].key;
            else if (fd->places[p].kind == PLACE_LAB) choice = fd->res[fd->recipes[fp->choice].product].key;
        }
        wkey(&b, choice);
        wf(&b, fp->acc);
        wf(&b, fp->progress);
        w8(&b, fp->batch);
        w_stock(&b, fd, &fp->deposit);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "STOR");
    w_stock(&b, fd, &f->stock);
    sec_end(&b, s);

    s = sec_begin(&b, "MONS");
    w32(&b, f->mon_count);
    for (unsigned i = 0; i < f->mon_count; i++) {
        const farm_mon *m = &f->mons[i];
        size_t rec = b.n;
        w16(&b, 0); // lunghezza del record, per aggiungere campi in futuro
        w32(&b, m->id);
        w8(&b, (uint8_t)m->origin);
        w8(&b, m->format);
        wbytes(&b, m->raw, PK_RAW_MAX);
        w16(&b, m->bank_box);
        w16(&b, m->bank_slot);
        w32(&b, m->pid);
        w32(&b, m->otid);
        w16(&b, m->species);
        w8(&b, m->level);
        w32(&b, m->exp);
        wbytes(&b, m->ivs, 6);
        w8(&b, m->friendship);
        wbytes(&b, m->nickname, PK_NAME_MAX);
        wf(&b, m->energy);
        wkey(&b, m->place >= 0 ? place_key(fd, m->place) : "");
        w8(&b, m->slot);
        w32(&b, m->work_min);
        if (!b.err) wr16(b.p + rec, (uint16_t)(b.n - rec - 2));
    }
    sec_end(&b, s);

    s = sec_begin(&b, "JOBS");
    w32(&b, f->job_count);
    for (unsigned i = 0; i < f->job_count; i++) {
        w32(&b, f->jobs[i].pid);
        w32(&b, f->jobs[i].otid);
        wkey(&b, place_key(fd, f->jobs[i].place));
        w32(&b, f->jobs[i].minutes);
    }
    sec_end(&b, s);

    if (b.err) {
        free(b.p);
        return false;
    }
    memset(b.p, 0, HDR_SIZE);
    memcpy(b.p, MAGIC, 8);
    wr16(b.p + 8, FARM_VERSION);
    wr32(b.p + 12, crc32_buf(b.p + HDR_SIZE, b.n - HDR_SIZE));
    wr32(b.p + 16, (uint32_t)(b.n - HDR_SIZE));
    *out = b.p;
    *size = b.n;
    return true;
}

bool farm_save(const farm *f, const farmdata *fd, const char *path) {
    uint8_t *data;
    size_t size;
    if (!farm_serialize(f, fd, &data, &size)) return false;
    bool ok = savefile_write(path, data, size);
    free(data);
    return ok;
}

// --- Lettura --------------------------------------------------------------------------

typedef struct {
    const uint8_t *p;
    size_t n, at;
    bool err;
} rbuf;

static const uint8_t *r_take(rbuf *b, size_t n) {
    if (b->err || b->at + n > b->n) {
        b->err = true;
        return NULL;
    }
    const uint8_t *p = b->p + b->at;
    b->at += n;
    return p;
}
static uint8_t r8(rbuf *b) {
    const uint8_t *p = r_take(b, 1);
    return p ? *p : 0;
}
static uint16_t r16(rbuf *b) {
    const uint8_t *p = r_take(b, 2);
    return p ? rd16(p) : 0;
}
static uint32_t r32(rbuf *b) {
    const uint8_t *p = r_take(b, 4);
    return p ? rd32(p) : 0;
}
static int64_t r64(rbuf *b) {
    uint64_t lo = r32(b), hi = r32(b);
    return (int64_t)(lo | (hi << 32));
}
static float rf(rbuf *b) {
    uint32_t u = r32(b);
    float v;
    memcpy(&v, &u, 4);
    return v;
}
static void rbytes(rbuf *b, void *out, size_t n) {
    const uint8_t *p = r_take(b, n);
    if (p) memcpy(out, p, n);
    else memset(out, 0, n);
}
static void rkey(rbuf *b, char out[FD_KEY]) {
    rbytes(b, out, FD_KEY);
    out[FD_KEY - 1] = '\0';
}

// Le chiavi che i TSV non conoscono piu' (righe tolte) si scartano.
static bool r_stock(rbuf *b, const farmdata *fd, farm_stock *s) {
    uint32_t n = r32(b);
    if (n > 100000) b->err = true;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        char key[FD_KEY];
        rkey(b, key);
        uint8_t stars = r8(b);
        uint32_t qty = r32(b);
        int res = fd_res_find(fd, key);
        if (res >= 0 && !b->err && !farm_stock_add(s, res, stars, qty)) return false;
    }
    return !b->err;
}

static bool r_farm(rbuf *b, farm *f) {
    f->money = r64(b);
    f->reputation = r8(b);
    f->created = r64(b);
    f->last_seen = r64(b);
    f->next_mon_id = r32(b);
    return !b->err;
}

static bool r_places(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1000) return false;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        char key[FD_KEY], choice[FD_KEY];
        rkey(b, key);
        bool owned = r8(b) != 0;
        uint8_t level = r8(b);
        rkey(b, choice);
        float acc = rf(b), progress = rf(b);
        bool batch = r8(b) != 0;
        farm_stock dep = {0};
        if (!r_stock(b, fd, &dep)) {
            farm_stock_free(&dep);
            return false;
        }
        int p = fd_place_find(fd, key);
        if (p < 0) {
            farm_stock_free(&dep);
            continue;
        }
        farm_place *fp = &f->places[p];
        farm_stock_free(&fp->deposit);
        fp->owned = owned;
        fp->level = level < 1 ? 1 : level > FD_MAX_LEVEL ? FD_MAX_LEVEL : level;
        fp->acc = acc;
        fp->progress = progress;
        fp->batch = batch;
        fp->deposit = dep;
        fp->choice = -1;
        int res = fd_res_find(fd, choice);
        if (res >= 0) {
            if (fd->places[p].kind == PLACE_FIELD && fd->res[res].place == p) fp->choice = (int16_t)res;
            else if (fd->places[p].kind == PLACE_LAB) fp->choice = (int16_t)fd_recipe_find(fd, p, res);
        }
        if (fp->choice < 0) fp->batch = false;
    }
    return !b->err;
}

static bool r_mons(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 10000) return false;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        uint16_t len = r16(b);
        const uint8_t *rec = r_take(b, len);
        if (!rec) return false;
        rbuf r = {rec, len, 0, false};
        farm_mon *m = mon_append(f);
        if (!m) return false;
        m->id = r32(&r);
        m->origin = (farm_origin)r8(&r);
        m->format = r8(&r);
        rbytes(&r, m->raw, PK_RAW_MAX);
        m->bank_box = r16(&r);
        m->bank_slot = r16(&r);
        m->pid = r32(&r);
        m->otid = r32(&r);
        m->species = r16(&r);
        m->level = r8(&r);
        m->exp = r32(&r);
        rbytes(&r, m->ivs, 6);
        m->friendship = r8(&r);
        rbytes(&r, m->nickname, PK_NAME_MAX);
        m->nickname[PK_NAME_MAX - 1] = '\0';
        m->energy = rf(&r);
        char key[FD_KEY];
        rkey(&r, key);
        m->place = key[0] ? (int16_t)fd_place_find(fd, key) : -1;
        m->slot = r8(&r);
        m->work_min = r32(&r);
        if (r.err) return false; // record piu' corto della versione 1
        if (m->origin > MON_LOAN) return false;
        if (!(m->energy >= 0 && m->energy <= FARM_ENERGY_MAX)) m->energy = FARM_ENERGY_MAX;
    }
    return !b->err;
}

static bool r_jobs(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1000000) return false;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        uint32_t pid = r32(b), otid = r32(b);
        char key[FD_KEY];
        rkey(b, key);
        uint32_t minutes = r32(b);
        int place = fd_place_find(fd, key);
        if (place >= 0 && !b->err) farm_job_add(f, pid, otid, place, minutes);
    }
    return !b->err;
}

farm_status farm_deserialize(farm *f, const farmdata *fd, const uint8_t *data, size_t size) {
    memset(f, 0, sizeof(*f));
    if (size < HDR_SIZE || memcmp(data, MAGIC, 8)) return FARM_ERR_CORRUPT;
    uint16_t version = rd16(data + 8);
    if (version > FARM_VERSION) return FARM_ERR_VERSION;
    if (version < 1) return FARM_ERR_CORRUPT;
    uint32_t len = rd32(data + 16);
    if (len != size - HDR_SIZE || crc32_buf(data + HDR_SIZE, len) != rd32(data + 12)) return FARM_ERR_CORRUPT;

    // Luoghi di default (come una partita nuova, ma senza iniziali): quelli
    // aggiunti ai TSV dopo il salvataggio partono cosi'.
    f->place_count = fd->place_count;
    f->places = calloc(fd->place_count ? fd->place_count : 1, sizeof(farm_place));
    if (!f->places) return FARM_ERR_IO;
    for (unsigned p = 0; p < fd->place_count; p++) {
        f->places[p].level = 1;
        f->places[p].choice = -1;
        f->places[p].owned = fd->places[p].price == 0;
    }

    rbuf b = {data + HDR_SIZE, len, 0, false};
    bool ok = true, seen_farm = false;
    while (ok && b.at < b.n) {
        const uint8_t *tag = r_take(&b, 4);
        uint32_t slen = r32(&b);
        const uint8_t *body = r_take(&b, slen);
        if (!body) {
            ok = false;
            break;
        }
        rbuf s = {body, slen, 0, false};
        if (!memcmp(tag, "FARM", 4)) ok = seen_farm = r_farm(&s, f);
        else if (!memcmp(tag, "PLAC", 4)) ok = r_places(&s, f, fd);
        else if (!memcmp(tag, "STOR", 4)) ok = r_stock(&s, fd, &f->stock);
        else if (!memcmp(tag, "MONS", 4)) ok = r_mons(&s, f, fd);
        else if (!memcmp(tag, "JOBS", 4)) ok = r_jobs(&s, f, fd);
        // Altre etichette: sezioni di versioni future, si saltano.
    }
    if (!ok || !seen_farm) {
        farm_free(f);
        return FARM_ERR_CORRUPT;
    }
    // Un Pokemon in un luogo non piu' valido o in un posto doppio torna libero.
    for (unsigned i = 0; i < f->mon_count; i++) {
        farm_mon *m = &f->mons[i];
        if (m->place < 0) continue;
        int other = farm_slot_mon(f, m->place, m->slot);
        if (fd->places[m->place].kind == PLACE_SERVICE || (other >= 0 && (unsigned)other != i))
            farm_unassign(f, i);
    }
    return FARM_OK;
}

farm_status farm_load(farm *f, const farmdata *fd, const char *path) {
    memset(f, 0, sizeof(*f));
    if (!savefile_recover(path)) return FARM_NEW;
    size_t size;
    uint8_t *data = savefile_read(path, &size);
    if (!data) return FARM_ERR_IO;
    farm_status st = farm_deserialize(f, fd, data, size);
    free(data);
    return st;
}
