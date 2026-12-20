#include "farm.h"

#include "events.h"
#include "guide.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "gen3text.h"
#include "savefile.h"
#include "unbound.h"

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

bool farm_stock_take(farm_stock *s, int res, uint32_t qty) { return farm_stock_take_ex(s, res, qty, NULL); }

uint32_t farm_stock_count_stars(const farm_stock *s, int res, unsigned stars) {
    for (unsigned i = 0; i < s->n; i++)
        if (s->v[i].res == res && s->v[i].stars == stars) return s->v[i].qty;
    return 0;
}

bool farm_stock_take_stars(farm_stock *s, int res, unsigned stars, uint32_t qty) {
    for (unsigned i = 0; i < s->n; i++) {
        farm_stack *st = &s->v[i];
        if (st->res != res || st->stars != stars) continue;
        if (st->qty < qty) return false;
        st->qty -= qty;
        stock_compact(s);
        return true;
    }
    return !qty;
}

// Si prendono prima le unita' con meno stelle: le migliori restano per ordini e concorsi.
bool farm_stock_take_ex(farm_stock *s, int res, uint32_t qty, uint32_t *star_sum) {
    if (star_sum) *star_sum = 0;
    if (farm_stock_count(s, res) < qty) return false;
    for (unsigned stars = 1; stars <= 3 && qty; stars++) {
        for (unsigned i = 0; i < s->n && qty; i++) {
            farm_stack *st = &s->v[i];
            if (st->res != res || st->stars != stars) continue;
            uint32_t t = st->qty < qty ? st->qty : qty;
            st->qty -= t;
            qty -= t;
            if (star_sum) *star_sum += t * stars;
        }
    }
    stock_compact(s);
    return true;
}

void farm_stock_free(farm_stock *s) {
    free(s->v);
    memset(s, 0, sizeof(*s));
}

unsigned farm_capacity(const farm *f, const farmdata *fd, int place) {
    if (place < 0 || (unsigned)place >= f->place_count) return 0;
    unsigned cap = fd_level_capacity(f->places[place].level);
    if (fd && fd->places[place].kind == PLACE_FIELD) {
        int silo = fd_place_find(fd, "silo");
        if (silo >= 0 && (unsigned)silo < f->place_count && f->places[silo].owned)
            cap += cap * 25u * f->places[silo].level / 100u;
        if (farm_perk(f, PERK_DEPOSIT)) cap += cap / 10u; // miglioria "Depositi capienti"
    }
    return cap;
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
    if (moved) {
        farm_event e = {.t = f->last_seen, .kind = EV_COLLECT, .place = (int16_t)place, .res = -1,
                        .qty = (uint16_t)(moved > 0xFFFF ? 0xFFFF : moved)};
        events_add(f, &e);
        guide_event(f, GUIDE_EV_COLLECT);
        tasks_note(f, TASK_COLLECT, place, 1, f->last_seen);
    }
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
    m->tool = -1;
    m->mood_place = -1;
    m->mood_other = -1;
    m->trip = -1;
    return m;
}

int farm_add_internal(farm *f, const gamedata *gd, uint16_t species, uint8_t level, uint32_t pid,
                      const uint8_t ivs[6]) {
    if (farm_challenge(f, CHAL_BANK_ONLY)) return -1; // sfida "Solo banca": niente Pokemon interni nuovi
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

int farm_add_bank(farm *f, const gamedata *gd, uint8_t format, const uint8_t raw[PK_RAW_MAX], uint16_t box,
                  uint16_t slot) {
    if (format != PK_FMT_UNBOUND_BOX) return -1;
    pk_mon pm;
    unbound_decode_box(raw, &pm);
    if (!pm.present || pm.is_egg) return -1;
    const gd_species *sp = gd ? gd_species_get(gd, pm.species) : NULL;
    if (!sp) return -1;
    farm_mon *m = mon_append(f);
    if (!m) return -1;
    m->id = f->next_mon_id++;
    m->origin = MON_BANK;
    m->format = format;
    memcpy(m->raw, raw, PK_RAW_MAX);
    m->bank_box = box;
    m->bank_slot = slot;
    m->pid = pm.pid;
    m->otid = pm.otid;
    m->species = pm.species;
    m->exp = pm.exp;
    m->level = gd_level_from_exp(sp->growth, pm.exp);
    memcpy(m->ivs, pm.ivs, 6);
    m->friendship = pm.friendship;
    memcpy(m->moves, pm.moves, sizeof(m->moves));
    snprintf(m->nickname, sizeof(m->nickname), "%s", pm.nickname[0] ? pm.nickname : sp->name);
    m->energy = FARM_ENERGY_MAX;
    if (pm.hidden_ability) m->flags |= FARM_MON_HIDDEN;
    guide_event(f, GUIDE_EV_BANK);
    return (int)(f->mon_count - 1);
}

void farm_rekey(farm *f, uint32_t old_pid, uint32_t old_otid, uint32_t new_pid, uint32_t new_otid) {
    if (old_pid == new_pid && old_otid == new_otid) return;
    for (unsigned i = 0; i < f->job_count; i++) {
        farm_job *j = &f->jobs[i];
        if (j->pid != old_pid || j->otid != old_otid) continue;
        // Se il nuovo Pokemon ha gia' punti nello stesso luogo (caso quasi impossibile) si sommano.
        int k = farm_job_index(f, new_pid, new_otid, j->place, false);
        if (k >= 0) {
            j = &f->jobs[i]; // farm_job_index non rialloca senza create
            f->jobs[k].points = f->jobs[k].points > UINT32_MAX - j->points ? UINT32_MAX : f->jobs[k].points + j->points;
            j->points = 0;
        } else {
            j->pid = new_pid;
            j->otid = new_otid;
        }
    }
    for (unsigned i = 0; i < f->pair_count; i++) {
        farm_pair *p = &f->pairs[i];
        for (int k = 0; k < 2; k++)
            if (p->pid[k] == old_pid && p->otid[k] == old_otid) p->pid[k] = new_pid, p->otid[k] = new_otid;
        // L'ordine della coppia (PID minore per primo) va rispettato anche dopo il cambio.
        if (p->pid[0] > p->pid[1] || (p->pid[0] == p->pid[1] && p->otid[0] > p->otid[1])) {
            uint32_t t = p->pid[0];
            p->pid[0] = p->pid[1], p->pid[1] = t;
            t = p->otid[0];
            p->otid[0] = p->otid[1], p->otid[1] = t;
        }
    }
}

// --- Reputazione ------------------------------------------------------------------------

// Punti in tutto per ogni livello: i primi arrivano in pochi giorni, il 10 dopo mesi.
static const uint32_t REP_POINTS[FARM_REP_MAX + 1] = {0, 10, 30, 60, 100, 160, 240, 340, 470, 630, 830};

uint32_t farm_rep_threshold(unsigned level) { return REP_POINTS[level > FARM_REP_MAX ? FARM_REP_MAX : level]; }

unsigned farm_rep_add(farm *f, uint32_t points) {
    f->rep_points = f->rep_points > UINT32_MAX - points ? UINT32_MAX : f->rep_points + points;
    unsigned up = 0;
    while (f->reputation < FARM_REP_MAX && f->rep_points >= REP_POINTS[f->reputation + 1]) f->reputation++, up++;
    return up;
}

void farm_remove_mon(farm *f, unsigned mon) {
    if (mon >= f->mon_count) return;
    memmove(&f->mons[mon], &f->mons[mon + 1], (f->mon_count - mon - 1) * sizeof(farm_mon));
    f->mon_count--;
}

// --- Piani di turno -------------------------------------------------------------------

bool farm_plan_store(farm *f, unsigned k, const char *name, int hour) {
    if (k >= FARM_PLANS || hour < -1 || hour > 23) return false;
    farm_plan *p = &f->plans[k];
    memset(p, 0, sizeof(*p));
    p->used = true;
    snprintf(p->name, sizeof(p->name), "%s", name ? name : "");
    p->hour = (int8_t)hour;
    for (unsigned i = 0; i < f->mon_count && p->count < FARM_PLAN_SLOTS; i++) {
        const farm_mon *m = &f->mons[i];
        if (m->place >= 0) p->e[p->count++] = (farm_plan_entry){m->id, m->place, m->slot};
    }
    return true;
}

void farm_plan_delete(farm *f, unsigned k) {
    if (k < FARM_PLANS) memset(&f->plans[k], 0, sizeof(f->plans[k]));
}

unsigned farm_plan_apply(farm *f, const farmdata *fd, unsigned k) {
    if (k >= FARM_PLANS || !f->plans[k].used) return 0;
    const farm_plan *p = &f->plans[k];
    for (unsigned i = 0; i < f->mon_count; i++) farm_unassign(f, i);
    unsigned missing = 0;
    for (unsigned j = 0; j < p->count; j++) {
        int m = farm_mon_find(f, p->e[j].mon);
        if (m < 0 || farm_assign(f, fd, (unsigned)m, p->e[j].place, p->e[j].slot) != ASSIGN_OK) missing++;
    }
    return missing;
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

farm_service_kind farm_service_of(const farmdata *fd, int place) {
    if (place < 0 || (unsigned)place >= fd->place_count || fd->places[place].kind != PLACE_SERVICE) return SERVICE_NONE;
    const char *k = fd->places[place].key;
    if (!strcmp(k, "pensione")) return SERVICE_DAYCARE;
    if (!strcmp(k, "terme")) return SERVICE_SPA;
    if (!strcmp(k, "palestra")) return SERVICE_GYM;
    if (!strcmp(k, "scuola")) return SERVICE_SCHOOL;
    return SERVICE_NONE;
}

bool farm_is_daycare(const farmdata *fd, int place) { return farm_service_of(fd, place) == SERVICE_DAYCARE; }

unsigned farm_place_slots(const farm *f, const farmdata *fd, int place) {
    if (place < 0 || (unsigned)place >= f->place_count || !f->places[place].owned) return 0;
    unsigned lvl = f->places[place].level;
    lvl = lvl < 1 ? 1 : lvl > FD_MAX_LEVEL ? FD_MAX_LEVEL : lvl;
    switch (farm_service_of(fd, place)) {
    case SERVICE_DAYCARE:
    case SERVICE_SCHOOL: return 2 * lvl;
    case SERVICE_SPA:
    case SERVICE_GYM: return fd_level_slots(lvl);
    default: break;
    }
    if (fd->places[place].kind == PLACE_SERVICE) return 0;
    // Miglioria "Campi piu' larghi": un posto in piu' in ogni campo.
    return fd_level_slots(lvl) + (fd->places[place].kind == PLACE_FIELD && farm_perk(f, PERK_FIELD_SLOT));
}

bool farm_guard_ok(const farm *f, const farmdata *fd, int place) {
    if (place < 0 || (unsigned)place >= f->place_count || !f->places[place].owned) return false;
    const fd_place *p = &fd->places[place];
    return p->kind == PLACE_FIELD && !p->greenhouse && f->places[place].level >= FARM_GUARD_LEVEL;
}

int farm_guard_of(const farm *f, int place) { return farm_slot_mon(f, place, FARM_GUARD_SLOT); }

farm_assign_result farm_assign(farm *f, const farmdata *fd, unsigned mon, int place, unsigned slot) {
    if (mon >= f->mon_count || place < 0 || (unsigned)place >= f->place_count) return ASSIGN_NOT_OWNED;
    if (slot == FARM_GUARD_SLOT) {
        if (!f->places[place].owned) return ASSIGN_NOT_OWNED;
        if (farm_mon_is_away(&f->mons[mon])) return ASSIGN_AWAY;
        if (!farm_guard_ok(f, fd, place) || farm_mon_is_egg(&f->mons[mon])) return ASSIGN_NO_GUARD;
        int other = farm_guard_of(f, place);
        if (other >= 0 && (unsigned)other != mon) return ASSIGN_TAKEN;
        f->mons[mon].place = (int16_t)place;
        f->mons[mon].slot = FARM_GUARD_SLOT;
        return ASSIGN_OK;
    }
    farm_service_kind sk = farm_service_of(fd, place);
    bool daycare = sk == SERVICE_DAYCARE;
    if (fd->places[place].kind == PLACE_SERVICE && sk == SERVICE_NONE) return ASSIGN_NOT_WORK;
    const farm_place *p = &f->places[place];
    if (!p->owned) return ASSIGN_NOT_OWNED;
    if (farm_mon_is_away(&f->mons[mon])) return ASSIGN_AWAY;
    // Uova solo nei posti di lavoro; i prestiti non vanno in pensione, in Palestra o a Scuola.
    if (sk != SERVICE_NONE && farm_mon_is_egg(&f->mons[mon])) return ASSIGN_NOT_HERE;
    if (sk != SERVICE_NONE && sk != SERVICE_SPA && f->mons[mon].origin == MON_LOAN) return ASSIGN_NOT_HERE;
    if (daycare && !fd->rom) return ASSIGN_NO_ROM;
    if (slot >= farm_place_slots(f, fd, place)) return ASSIGN_NO_SLOT;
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

bool farm_choice_ok(const farm *f, const farmdata *fd, int place, int choice) {
    if (place < 0 || (unsigned)place >= f->place_count) return false;
    const farm_place *p = &f->places[place];
    const fd_place *fp = &fd->places[place];
    if (fp->kind == PLACE_FIELD) {
        if (choice < 0 || (unsigned)choice >= fd->res_count) return false;
        const fd_res *r = &fd->res[choice];
        if (fp->greenhouse) {
            // Serra: una risorsa di un altro campo gia' comprato, sbloccata dal livello di quel campo.
            if (r->cat != RES_RAW || r->place < 0 || r->place == place || fd->places[r->place].greenhouse) return false;
            return f->places[r->place].owned && r->level <= f->places[r->place].level;
        }
        return r->place == place && r->level <= p->level;
    }
    if (fp->kind == PLACE_LAB) {
        if (choice < 0 || (unsigned)choice >= fd->recipe_count) return false;
        const fd_recipe *r = &fd->recipes[choice];
        if (r->place != place || r->level > p->level) return false;
        if (r->secret >= 0 && !(f->secrets_known >> r->secret & 1)) return false; // segreta, non ancora scoperta
        if (!strcmp(fd->res[r->product].key, "amuleto") && (!f->legacy.refounds || f->legacy.charm))
            return false; // Amuleto cromatico: dopo la prima Rifondazione, uno solo
        return true;
    }
    return false;
}

bool farm_set_choice(farm *f, const farmdata *fd, int place, int choice) {
    if (!farm_choice_ok(f, fd, place, choice)) return false;
    farm_place *p = &f->places[place];
    if (fd->places[place].kind == PLACE_FIELD) {
        if (p->choice != choice) p->acc = 0;
    } else if (p->choice != choice && p->batch && p->choice >= 0) {
        // Ricetta cambiata a meta': gli ingredienti tornano in magazzino.
        const fd_recipe *old = &fd->recipes[p->choice];
        // Tornano con le stelle medie della partita (arrotondate per difetto: non si guadagna).
        unsigned st = p->batch_stars ? p->batch_stars : 1;
        for (unsigned i = 0; i < old->n_in; i++) farm_stock_add(&f->stock, old->in[i].res, st, old->in[i].qty);
        p->batch = false;
        p->batch_stars = 0;
        p->progress = 0;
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

uint32_t farm_job_points(const farm *f, uint32_t pid, uint32_t otid, int place) {
    int i = farm_job_index((farm *)f, pid, otid, place, false);
    return i < 0 ? 0 : f->jobs[i].points;
}

void farm_job_add(farm *f, uint32_t pid, uint32_t otid, int place, uint32_t points) {
    int i = farm_job_index(f, pid, otid, place, true);
    if (i >= 0) f->jobs[i].points = f->jobs[i].points > UINT32_MAX - points ? UINT32_MAX : f->jobs[i].points + points;
}

// Ore di lavoro normale per arrivare a ogni livello: 1 subito, 10 dopo 500 ore.
static const uint32_t HOURS[FARM_JOB_MAX] = {0, 10, 25, 50, 90, 140, 200, 280, 380, 500};

uint32_t farm_job_points_for(unsigned level) {
    if (level < 1) level = 1;
    if (level > FARM_JOB_MAX) level = FARM_JOB_MAX;
    return HOURS[level - 1] * 60 * FARM_JOB_POINTS_PER_MIN;
}

unsigned farm_job_level(uint32_t points) {
    unsigned lvl = 1;
    for (unsigned i = 1; i < FARM_JOB_MAX; i++)
        if (points >= HOURS[i] * 60 * FARM_JOB_POINTS_PER_MIN) lvl = i + 1;
    return lvl;
}

// --- Coppie ---------------------------------------------------------------------------

bool farm_pair_has(const farm_pair *p, const farm_mon *m) {
    return (p->pid[0] == m->pid && p->otid[0] == m->otid) || (p->pid[1] == m->pid && p->otid[1] == m->otid);
}

int farm_pair_index(farm *f, const farm_mon *a, const farm_mon *b, bool create) {
    if (a->pid > b->pid || (a->pid == b->pid && a->otid > b->otid)) {
        const farm_mon *t = a;
        a = b;
        b = t;
    }
    for (unsigned i = 0; i < f->pair_count; i++) {
        const farm_pair *p = &f->pairs[i];
        if (p->pid[0] == a->pid && p->otid[0] == a->otid && p->pid[1] == b->pid && p->otid[1] == b->otid)
            return (int)i;
    }
    if (!create) return -1;
    farm_pair *v = realloc(f->pairs, (f->pair_count + 1) * sizeof(*v));
    if (!v) return -1;
    f->pairs = v;
    v[f->pair_count] = (farm_pair){{a->pid, b->pid}, {a->otid, b->otid}, 0, 0, 0};
    return (int)f->pair_count++;
}

unsigned farm_pair_count(const farm *f, const farm_mon *m, uint8_t flag) {
    unsigned n = 0;
    for (unsigned i = 0; i < f->pair_count; i++) n += (f->pairs[i].flags & flag) && farm_pair_has(&f->pairs[i], m);
    return n;
}

// --- Tratti, gusti e stato ------------------------------------------------------------

static uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

uint32_t farm_traits(uint32_t pid) {
    uint32_t h = hash32(pid ^ 0x54524154u);
    unsigned a = (h >> 1) % TRAIT_COUNT;
    uint32_t t = 1u << a;
    if (h & 1) {
        unsigned b = (h >> 8) % (TRAIT_COUNT - 1);
        if (b >= a) b++;
        t |= 1u << b;
    }
    return t;
}

const char *farm_trait_name(unsigned i) {
    static const char *const N[TRAIT_COUNT] = {"Mattiniero", "Nottambulo", "Instancabile", "Goloso",
                                               "Pignolo", "Sbrigativo", "Socievole", "Solitario",
                                               "Fortunato", "Studioso", "Amante della pioggia", "Coraggioso"};
    return i < TRAIT_COUNT ? N[i] : "?";
}

// Natura = 5 * statistica alzata + statistica abbassata, nell'ordine Att, Dif, Vel,
// AtSp, DfSp; i sapori seguono lo stesso ordine: piccante, aspro, dolce, secco, amaro.
fd_flavor farm_liked_flavor(const farm_mon *m) {
    unsigned n = farm_mon_nature(m);
    return n / 5 == n % 5 ? FLAVOR_NONE : (fd_flavor)(FLAVOR_SPICY + n / 5);
}

fd_flavor farm_disliked_flavor(const farm_mon *m) {
    unsigned n = farm_mon_nature(m);
    return n / 5 == n % 5 ? FLAVOR_NONE : (fd_flavor)(FLAVOR_SPICY + n % 5);
}

unsigned farm_beds(const farm *f, const farmdata *fd) {
    static const unsigned BEDS[FD_MAX_LEVEL] = {6, 10, 15, 22, 30};
    int d = fd_place_find(fd, "dormitorio");
    if (d < 0 || (unsigned)d >= f->place_count || !f->places[d].owned) return 0;
    unsigned lvl = f->places[d].level;
    return BEDS[(lvl < 1 ? 1 : lvl > FD_MAX_LEVEL ? FD_MAX_LEVEL : lvl) - 1];
}

unsigned farm_beds_used(const farm *f) {
    unsigned n = 0;
    for (unsigned i = 0; i < f->mon_count; i++) n += f->mons[i].origin == MON_INTERNAL;
    return n;
}

bool farm_mon_is_cold(const farm_mon *m, int64_t now) { return m->cold_until > now; }

bool farm_mon_has_hidden(const farm_mon *m) {
    if (m->origin == MON_BANK) return (rd32(m->raw + 54) >> 31) & 1; // bit alto della parola degli IV
    return (m->flags & FARM_MON_HIDDEN) != 0;
}

char farm_mon_gender(const farm_mon *m, const gamedata *gd) {
    const gd_species *s = gd ? gd_species_get(gd, m->species) : NULL;
    uint8_t thr = s ? s->gender : 255;
    if (thr == 255) return 'N';
    if (thr == 254) return 'F';
    if (thr == 0) return 'M';
    return (m->pid & 0xFF) < thr ? 'F' : 'M';
}

bool farm_mon_is_veteran(const farm_mon *m) { return m->work_min >= FARM_VETERAN_MIN; }

unsigned farm_mon_boredom(const farm_mon *m, int64_t now) { return farm_mon_boredom_ex(m, now, 0); }

unsigned farm_mon_boredom_ex(const farm_mon *m, int64_t now, unsigned late_days) {
    if (m->place < 0 || m->place != m->mood_place || now < m->mood_since) return 0;
    int64_t days = (now - m->mood_since) / (24 * 60) - (int64_t)late_days;
    if (farm_traits(m->pid) & TRAIT_TIRELESS) days--;
    // Dal quarto giorno di fila -5%, poi -10%, dal sesto -15%.
    return days < 3 ? 0 : days == 3 ? 5 : days == 4 ? 10 : 15;
}

static bool key_is(const farmdata *fd, int res, const char *key) { return !strcmp(fd->res[res].key, key); }

farm_action farm_feed(farm *f, const farmdata *fd, unsigned mon, int res) {
    if (mon >= f->mon_count || res < 0 || (unsigned)res >= fd->res_count) return ACT_WRONG_ITEM;
    const fd_res *r = &fd->res[res];
    if (r->cat != RES_FOOD) return ACT_WRONG_ITEM;
    if (farm_mon_is_egg(&f->mons[mon])) return ACT_EGG;
    if (farm_mon_is_away(&f->mons[mon])) return ACT_AWAY;
    if (!farm_stock_take(&f->stock, res, 1)) return ACT_NO_STOCK;
    farm_mon *m = &f->mons[mon];
    bool liked = r->flavor != FLAVOR_NONE && r->flavor == farm_liked_flavor(m);
    bool disliked = r->flavor != FLAVOR_NONE && r->flavor == farm_disliked_flavor(m);
    float energy = r->energy * (liked ? 1.5f : disliked ? 0.5f : 1.0f);
    if (farm_traits(m->pid) & TRAIT_GLUTTON) energy *= 1.5f;
    m->energy += energy;
    if (m->energy > FARM_ENERGY_MAX) m->energy = FARM_ENERGY_MAX;
    unsigned friendship = key_is(fd, res, "pokeblocco") ? 5 : liked ? 3 : disliked ? 0 : 2;
    m->friendship = m->friendship + friendship > FARM_FRIENDSHIP_MAX ? FARM_FRIENDSHIP_MAX : m->friendship + friendship;
    if (key_is(fd, res, "zuppa")) m->buff_soup = 12 * 60;
    if (key_is(fd, res, "gelato")) m->buff_icecream = 6 * 60;
    if (key_is(fd, res, "pokeblocco")) m->buff_block = 60;
    // Il cibo preferito fa tornare il buonumore.
    if (liked && m->mood_place >= 0) m->mood_since = f->last_seen;
    guide_event(f, GUIDE_EV_FEED);
    tasks_note(f, TASK_FEED, -1, 1, f->last_seen);
    return ACT_OK;
}

farm_action farm_give_tool(farm *f, const farmdata *fd, unsigned mon, int res) {
    if (mon >= f->mon_count) return ACT_WRONG_ITEM;
    const fd_tool *t = fd_tool_for(fd, res);
    if (!t) return ACT_WRONG_ITEM;
    farm_mon *m = &f->mons[mon];
    if (farm_mon_is_egg(m)) return ACT_EGG;
    if (farm_mon_is_away(m)) return ACT_AWAY;
    if (m->place < 0) return ACT_NOT_WORKING;
    if (!farm_stock_take(&f->stock, res, 1)) return ACT_NO_STOCK;
    m->tool = (int16_t)res;
    m->tool_min = (uint32_t)t->hours * 60u;
    int64_t now = f->last_seen;
    if (farm_mon_is_cold(m, now)) {
        if (key_is(fd, res, "superpozione")) m->cold_until = now;
        else if (key_is(fd, res, "pozione") && m->cold_until > now + 24 * 60) m->cold_until = now + 24 * 60;
    }
    return ACT_OK;
}

farm_action farm_rename(farm *f, const gamedata *gd, unsigned mon, const char *name) {
    if (mon >= f->mon_count) return ACT_WRONG_ITEM;
    farm_mon *m = &f->mons[mon];
    if (m->origin != MON_INTERNAL) return ACT_NOT_INTERNAL;
    if (farm_mon_is_egg(m)) return ACT_EGG;
    if (!name || !name[0]) {
        const char *sp = gd ? gd_species_name(gd, m->species) : NULL;
        snprintf(m->nickname, sizeof(m->nickname), "%s", sp ? sp : "");
        m->flags &= (uint8_t)~FARM_MON_NICKNAMED;
        return ACT_OK;
    }
    uint8_t enc[FARM_NICK_MAX];
    if (strlen(name) >= sizeof(m->nickname) || !gen3_text_encode(name, enc, FARM_NICK_MAX)) return ACT_BAD_NAME;
    snprintf(m->nickname, sizeof(m->nickname), "%s", name);
    m->flags |= FARM_MON_NICKNAMED;
    return ACT_OK;
}

void farm_set_favorite(farm *f, unsigned mon, bool on) {
    if (mon >= f->mon_count) return;
    if (on) f->mons[mon].flags |= FARM_MON_FAVORITE;
    else f->mons[mon].flags &= (uint8_t)~FARM_MON_FAVORITE;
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

void farm_services_reset(farm_services *sv) {
    memset(sv, 0, sizeof(*sv));
    for (unsigned k = 0; k < FD_MAX_LEVEL; k++) sv->school_place[k] = -1;
    for (unsigned k = 0; k < FARM_STALLS; k++) sv->stalls[k].res = -1;
    for (unsigned k = 0; k < FARM_SHIPS; k++) sv->ships[k].res = -1;
}

bool farm_new(farm *f, const farmdata *fd, const gamedata *gd, int64_t now) {
    memset(f, 0, sizeof(*f));
    f->created = f->last_seen = now;
    f->agency_day = -1;
    f->rescue.day = -1;
    f->loan.day = -1;
    f->loan.client = -1;
    f->contract.client = -1;
    f->contract.res = -1;
    f->contest.res = -1;
    f->town.level = 1;
    f->town.work = -1;
    farm_services_reset(&f->sv);
    f->tasks.bonus_res = -1;
    f->story.discount = -1;
    f->story.title = -1;
    f->eod.steps = EOD_ALL;
    f->next_mon_id = 1;
    f->place_count = fd->place_count;
    f->places = calloc(fd->place_count, sizeof(farm_place));
    if (!f->places) return false;
    for (unsigned p = 0; p < fd->place_count; p++) {
        farm_place *fp = &f->places[p];
        fp->level = 1;
        fp->choice = -1;
        for (unsigned q = 0; q < FARM_LAB_QUEUE; q++) fp->queue[q] = -1;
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
    free(f->pairs);
    free(f->sold);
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

static const char *client_key(const farmdata *fd, int client) {
    return client >= 0 && (unsigned)client < fd->client_count ? fd->clients[client].key : "";
}

static const char *res_key(const farmdata *fd, int res) {
    return res >= 0 && (unsigned)res < fd->res_count ? fd->res[res].key : "";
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
        // Fase 3.
        for (unsigned k = 0; k < 4; k++) w16(&b, m->moves[k]);
        w8(&b, m->flags);
        wkey(&b, m->tool >= 0 ? fd->res[m->tool].key : "");
        w32(&b, m->tool_min);
        w16(&b, m->buff_soup);
        w16(&b, m->buff_icecream);
        w16(&b, m->buff_block);
        wkey(&b, place_key(fd, m->mood_place));
        w64(&b, m->mood_since);
        wkey(&b, place_key(fd, m->mood_other));
        w16(&b, m->mood_other_min);
        w64(&b, m->cold_until);
        w64(&b, m->last_cold);
        w16(&b, m->exp_min);
        w16(&b, m->friend_acc);
        // Fase 3, blocco 3.
        w16(&b, m->egg_left);
        // Fase 3, blocco 4.
        w8(&b, (uint8_t)m->trip);
        w64(&b, m->loan_until);
        // Fase 7, blocco 1.
        wf(&b, m->month_value);
        if (!b.err) wr16(b.p + rec, (uint16_t)(b.n - rec - 2));
    }
    sec_end(&b, s);

    s = sec_begin(&b, "JOBS");
    w32(&b, f->job_count);
    for (unsigned i = 0; i < f->job_count; i++) {
        w32(&b, f->jobs[i].pid);
        w32(&b, f->jobs[i].otid);
        wkey(&b, f->jobs[i].place == FARM_JOB_EXPLORER ? "@esploratore" : place_key(fd, f->jobs[i].place));
        w32(&b, f->jobs[i].points);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "PAIR");
    w32(&b, f->pair_count);
    for (unsigned i = 0; i < f->pair_count; i++) {
        const farm_pair *p = &f->pairs[i];
        w32(&b, p->pid[0]);
        w32(&b, p->otid[0]);
        w32(&b, p->pid[1]);
        w32(&b, p->otid[1]);
        w32(&b, p->minutes);
        w64(&b, p->last_together);
        w8(&b, p->flags);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "AGEN");
    w64(&b, f->agency_day);
    w32(&b, f->offer_count);
    for (unsigned i = 0; i < f->offer_count; i++) {
        const farm_offer *o = &f->offers[i];
        w16(&b, o->species);
        w8(&b, o->level);
        w32(&b, o->pid);
        wbytes(&b, o->ivs, 6);
        w8(&b, (uint8_t)(o->shiny | o->taken << 1));
        w32(&b, o->price);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "DAYC");
    w32(&b, FARM_DAYCARE_MAX);
    for (unsigned k = 0; k < FARM_DAYCARE_MAX; k++) {
        const farm_daycare *d = &f->daycare[k];
        w8(&b, d->active);
        w32(&b, d->mon[0]);
        w32(&b, d->mon[1]);
        w64(&b, d->next_egg);
        w16(&b, d->chain);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "TRIP");
    w32(&b, FARM_TRIPS);
    for (unsigned k = 0; k < FARM_TRIPS; k++) {
        const farm_trip *t = &f->trips[k];
        w8(&b, t->kind);
        wkey(&b, t->region >= 0 && (unsigned)t->region < fd->region_count ? fd->regions[t->region].key : "");
        w64(&b, t->start);
        w64(&b, t->end);
        w8(&b, t->n);
        for (unsigned j = 0; j < FARM_TRIP_TEAM; j++) w32(&b, t->mon[j]);
        w32(&b, t->money);
        wkey(&b, t->res >= 0 ? fd->res[t->res].key : "");
        w16(&b, t->qty);
        w8(&b, t->rep);
        wkey(&b, place_key(fd, t->job_place));
    }
    sec_end(&b, s);

    s = sec_begin(&b, "RESC");
    w32(&b, f->rep_points);
    {
        const farm_rescue *r = &f->rescue;
        w64(&b, r->day);
        w8(&b, r->kind);
        w8(&b, r->type);
        w8(&b, r->count);
        wkey(&b, place_key(fd, r->place));
        w8(&b, r->job_level);
        w8(&b, r->hours);
        w32(&b, r->money);
        wkey(&b, r->res >= 0 ? fd->res[r->res].key : "");
        w16(&b, r->qty);
        w8(&b, r->rep);
        w8(&b, r->taken);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "LOAN");
    {
        const farm_loan *l = &f->loan;
        w64(&b, l->day);
        w16(&b, l->species);
        w8(&b, l->level);
        w32(&b, l->pid);
        wbytes(&b, l->ivs, 6);
        wkey(&b, place_key(fd, l->place));
        w8(&b, l->job_level);
        w8(&b, l->hours);
        w32(&b, l->money);
        wkey(&b, l->res >= 0 ? fd->res[l->res].key : "");
        w16(&b, l->qty);
        w8(&b, l->taken);
        wkey(&b, client_key(fd, l->client));
    }
    sec_end(&b, s);

    s = sec_begin(&b, "QUAL");
    w32(&b, f->place_count);
    for (unsigned p = 0; p < f->place_count; p++) {
        wkey(&b, fd->places[p].key);
        w8(&b, f->places[p].batch_stars);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "MARK");
    w32(&b, (uint32_t)f->market_day);
    w32(&b, f->exchange_seq);
    unsigned sold = 0;
    for (unsigned r = 0; r < f->sold_n; r++) sold += f->sold[r] != 0;
    w32(&b, sold);
    for (unsigned r = 0; r < f->sold_n; r++)
        if (f->sold[r]) {
            wkey(&b, fd->res[r].key);
            w16(&b, f->sold[r]);
        }
    sec_end(&b, s);

    s = sec_begin(&b, "ORDR");
    w64(&b, f->next_order);
    w32(&b, (uint32_t)f->legend_month);
    w32(&b, f->orders_done);
    w32(&b, FARM_ORDER_SLOTS);
    for (unsigned k = 0; k < FARM_ORDER_SLOTS; k++) {
        const farm_order *o = &f->orders[k];
        w8(&b, o->kind);
        wkey(&b, client_key(fd, o->client));
        w8(&b, o->n);
        for (unsigned j = 0; j < FARM_ORDER_ITEMS; j++) {
            wkey(&b, j < o->n ? res_key(fd, o->res[j]) : "");
            w16(&b, o->qty[j]);
            w8(&b, o->stars[j]);
        }
        w32(&b, o->money);
        w8(&b, o->rep);
        w16(&b, o->species);
        w64(&b, o->posted);
        w64(&b, o->expires);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "CLNT");
    w32(&b, fd->client_count);
    for (unsigned c = 0; c < fd->client_count && c < FD_CLIENTS_MAX; c++) {
        wkey(&b, fd->clients[c].key);
        w16(&b, f->clients[c].points);
        w8(&b, f->clients[c].reached);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "CTRT");
    {
        const farm_contract *k = &f->contract;
        w32(&b, (uint32_t)k->week);
        w8(&b, k->active);
        wkey(&b, client_key(fd, k->client));
        wkey(&b, res_key(fd, k->res));
        w16(&b, k->qty);
        w8(&b, k->stars);
        w32(&b, k->pay);
        w32(&b, k->prize);
        w8(&b, k->rep);
        w8(&b, k->delivered);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "MAIL");
    w32(&b, f->mail_count);
    for (unsigned i = 0; i < f->mail_count; i++) {
        const farm_mail *m = &f->mail[i];
        w8(&b, m->kind);
        wkey(&b, client_key(fd, m->client));
        w8(&b, m->param);
        w8(&b, (uint8_t)(m->read | (m->claimed << 1)));
        w64(&b, m->time);
        w32(&b, m->money);
        wkey(&b, res_key(fd, m->res));
        w8(&b, m->stars);
        w16(&b, m->qty);
        w16(&b, m->species);
        w32(&b, m->pid);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "LEGC");
    w32(&b, f->legends_got_n);
    for (unsigned i = 0; i < f->legends_got_n; i++) w16(&b, f->legends_got[i]);
    sec_end(&b, s);

    s = sec_begin(&b, "AUCT");
    w32(&b, (uint32_t)f->auction.week);
    w8(&b, f->auction.resolved);
    w32(&b, FARM_LOTS);
    for (unsigned k = 0; k < FARM_LOTS; k++) {
        const farm_lot *l = &f->auction.lots[k];
        w8(&b, l->kind);
        wkey(&b, res_key(fd, l->res));
        w8(&b, l->stars);
        w16(&b, l->qty);
        w16(&b, l->species);
        w32(&b, l->value);
        w32(&b, l->rival);
        w32(&b, l->bid);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "VEND");
    w64(&b, f->vendor.visit);
    wbytes(&b, f->vendor.bought, FARM_VENDOR_ITEMS);
    sec_end(&b, s);

    s = sec_begin(&b, "BART");
    w32(&b, (uint32_t)f->barter.day);
    w8(&b, f->barter.n);
    for (unsigned k = 0; k < f->barter.n; k++) {
        const farm_barter *o = &f->barter.offers[k];
        wkey(&b, res_key(fd, o->give));
        wkey(&b, res_key(fd, o->get));
        w16(&b, o->give_qty);
        w16(&b, o->get_qty);
        w8(&b, o->taken);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "CONT");
    {
        const farm_contest *c = &f->contest;
        w32(&b, (uint32_t)c->week);
        wkey(&b, res_key(fd, c->res));
        w8(&b, (uint8_t)(c->delivered | (c->resolved << 1)));
        w16(&b, c->score);
        for (unsigned k = 0; k < 3; k++) w16(&b, c->rivals[k]);
        for (unsigned k = 0; k < 3; k++) w16(&b, f->medals[k]);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "TOWN");
    {
        const farm_town *t = &f->town;
        bool cur = t->work >= 0 && (unsigned)t->work < fd->work_count;
        w8(&b, t->level);
        wkey(&b, cur ? fd->works[t->work].key : "");
        w8(&b, FARM_WORK_NEEDS);
        for (unsigned k = 0; k < FARM_WORK_NEEDS; k++) {
            wkey(&b, cur && k < fd->works[t->work].n ? res_key(fd, fd->works[t->work].res[k]) : "");
            w16(&b, t->given[k]);
        }
        unsigned nd = 0;
        for (unsigned w = 0; w < fd->work_count && w < 32; w++) nd += t->done >> w & 1;
        w8(&b, (uint8_t)nd);
        for (unsigned w = 0; w < fd->work_count && w < 32; w++)
            if (t->done >> w & 1) wkey(&b, fd->works[w].key);
        w32(&b, t->rep_value);
        w32(&b, (uint32_t)t->visit_day);
        w32(&b, t->visit_points);
        w32(&b, (uint32_t)t->ticket_day);
        w32(&b, t->ticket_last);
        w64(&b, (int64_t)t->ticket_total);
        w32(&b, (uint32_t)t->legend2_month);
    }
    sec_end(&b, s);

    // Consumabili attivi sui luoghi (solo i luoghi con almeno un effetto salvato).
    s = sec_begin(&b, "PLFX");
    {
        unsigned n = 0;
        for (unsigned p = 0; p < f->place_count; p++) {
            const farm_place *q = &f->places[p];
            n += q->boost_until || q->rare_until || q->repel_until || q->kit_until;
        }
        w32(&b, n);
        for (unsigned p = 0; p < f->place_count; p++) {
            const farm_place *q = &f->places[p];
            if (!(q->boost_until || q->rare_until || q->repel_until || q->kit_until)) continue;
            wkey(&b, place_key(fd, (int)p));
            w64(&b, q->boost_until);
            w64(&b, q->rare_until);
            w64(&b, q->repel_until);
            w64(&b, q->kit_until);
        }
    }
    sec_end(&b, s);

    s = sec_begin(&b, "SERV");
    {
        const farm_services *v = &f->sv;
        w32(&b, (uint32_t)v->spa_day);
        w8(&b, FD_MAX_LEVEL);
        for (unsigned k = 0; k < FD_MAX_LEVEL; k++) {
            w64(&b, v->gym_fed[k]);
            wkey(&b, v->school_place[k] >= 0 ? place_key(fd, v->school_place[k]) : "");
        }
        w8(&b, FARM_STALLS);
        for (unsigned k = 0; k < FARM_STALLS; k++) {
            wkey(&b, v->stalls[k].res >= 0 ? res_key(fd, v->stalls[k].res) : "");
            w32(&b, v->stalls[k].keep);
        }
        w8(&b, (uint8_t)v->museum_n);
        for (unsigned k = 0; k < v->museum_n; k++) wkey(&b, res_key(fd, v->museum[k]));
        w32(&b, v->museum_value);
        w8(&b, FARM_SHIPS);
        for (unsigned k = 0; k < FARM_SHIPS; k++) {
            const farm_ship *x = &v->ships[k];
            wkey(&b, x->res >= 0 ? res_key(fd, x->res) : "");
            w8(&b, x->stars);
            w16(&b, x->qty);
            w32(&b, x->money);
            w64(&b, x->start);
            w64(&b, x->end);
        }
        w32(&b, (uint32_t)v->ship_week);
        w8(&b, v->ships_week_n);
    }
    sec_end(&b, s);

    // Ricette segrete scoperte e indizi (per chiave del prodotto).
    s = sec_begin(&b, "SECR");
    {
        w8(&b, (uint8_t)fd->secret_count);
        for (unsigned k = 0; k < fd->secret_count; k++) {
            wkey(&b, res_key(fd, fd->recipes[fd->secrets[k]].product));
            w8(&b, (uint8_t)(f->secrets_known >> k & 1));
            w8(&b, f->secret_hints[k]);
        }
    }
    sec_end(&b, s);

    // Code dei laboratori.
    s = sec_begin(&b, "LABQ");
    {
        unsigned n = 0;
        for (unsigned p = 0; p < f->place_count; p++) n += f->places[p].queue[0] >= 0;
        w32(&b, n);
        for (unsigned p = 0; p < f->place_count; p++) {
            if (f->places[p].queue[0] < 0) continue;
            wkey(&b, place_key(fd, (int)p));
            w8(&b, FARM_LAB_QUEUE);
            for (unsigned q = 0; q < FARM_LAB_QUEUE; q++) {
                int r = f->places[p].queue[q];
                wkey(&b, r >= 0 ? res_key(fd, fd->recipes[r].product) : "");
            }
        }
    }
    sec_end(&b, s);

    // Decorazioni messe accanto ai luoghi.
    s = sec_begin(&b, "DECO");
    {
        w32(&b, f->decor_count);
        for (unsigned k = 0; k < f->decor_count; k++) {
            wkey(&b, res_key(fd, f->decor[k].res));
            wkey(&b, place_key(fd, f->decor[k].place));
            w8(&b, f->decor[k].slot);
        }
    }
    sec_end(&b, s);

    // Laboratori guasti (per chiave) e Bestiario (per numero di specie).
    s = sec_begin(&b, "INCD");
    {
        unsigned n = 0;
        for (unsigned p = 0; p < f->place_count; p++) n += f->places[p].broken;
        w32(&b, n);
        for (unsigned p = 0; p < f->place_count; p++)
            if (f->places[p].broken) wkey(&b, place_key(fd, (int)p));
        w32(&b, f->beast_count);
        for (unsigned k = 0; k < f->beast_count; k++) {
            const farm_beast *x = &f->beasts[k];
            w16(&b, x->species);
            w16(&b, x->seen);
            w16(&b, x->chased);
            w16(&b, x->kept);
        }
    }
    sec_end(&b, s);

    // Statistiche: giorni dell'anello (dal piu' vecchio) e totali di sempre.
    s = sec_begin(&b, "STAT");
    {
        const farm_stats *st = &f->stats;
        unsigned n = 0;
        for (unsigned k = 0; k < FARM_STATS_DAYS; k++) n += st->days[k].day != 0;
        w8(&b, (uint8_t)n);
        w8(&b, INCOME_COUNT);
        for (unsigned j = 1; j <= FARM_STATS_DAYS; j++) {
            const farm_day *d = &st->days[(st->head + j) % FARM_STATS_DAYS];
            if (!d->day) continue;
            w32(&b, (uint32_t)d->day);
            for (unsigned k = 0; k < INCOME_COUNT; k++) w32(&b, d->income[k]);
            w16(&b, d->coins_bought);
            w16(&b, d->coins_sold);
            unsigned np = 0, nw = 0;
            for (unsigned r = 0; r < FARM_STATS_RES && r < fd->res_count; r++) np += d->produced[r] != 0;
            for (unsigned p = 0; p < FD_MAX_PLACES && p < fd->place_count; p++) nw += d->work_min[p] != 0;
            w16(&b, (uint16_t)np);
            for (unsigned r = 0; r < FARM_STATS_RES && r < fd->res_count; r++)
                if (d->produced[r]) wkey(&b, res_key(fd, (int)r)), w32(&b, d->produced[r]);
            w16(&b, (uint16_t)nw);
            for (unsigned p = 0; p < FD_MAX_PLACES && p < fd->place_count; p++)
                if (d->work_min[p]) wkey(&b, place_key(fd, (int)p)), w32(&b, d->work_min[p]);
        }
        for (unsigned k = 0; k < INCOME_COUNT; k++) w64(&b, st->income[k]);
        unsigned np = 0;
        for (unsigned r = 0; r < FARM_STATS_RES && r < fd->res_count; r++) np += st->produced[r] != 0;
        w16(&b, (uint16_t)np);
        for (unsigned r = 0; r < FARM_STATS_RES && r < fd->res_count; r++)
            if (st->produced[r]) wkey(&b, res_key(fd, (int)r)), w64(&b, st->produced[r]);
        w32(&b, st->coins_bought);
        w32(&b, st->coins_sold);
        w64(&b, st->work_min);
        w32(&b, st->stars3);
        w32(&b, st->batches);
        w32(&b, st->hatched);
        w32(&b, st->fossils);
        w32(&b, st->trips);
        w32(&b, st->rescues);
        w32(&b, st->chased);
        w32(&b, st->levelups);
        w8(&b, st->shiny);
        // Fase 7, blocco 2.
        w8(&b, 4);
        for (unsigned k = 0; k < 4; k++) w32(&b, st->festival[k]);
    }
    sec_end(&b, s);

    // Registro dei mestieri, targhe del Pokemon del mese e obiettivi completati (per chiave).
    s = sec_begin(&b, "REGI");
    {
        w32(&b, f->registry_count);
        for (unsigned k = 0; k < f->registry_count; k++) {
            const farm_registry *r = &f->registry[k];
            w16(&b, r->species);
            w32(&b, r->minutes);
            w8(&b, r->best_level);
            wkey(&b, r->best_place >= 0 ? place_key(fd, r->best_place) : "");
            w16(&b, r->plaques);
        }
        w32(&b, f->plaque_count);
        for (unsigned k = 0; k < f->plaque_count; k++) {
            const farm_plaque *q = &f->plaques[k];
            w32(&b, q->pid);
            w32(&b, q->otid);
            w16(&b, q->species);
            w32(&b, (uint32_t)q->month);
            wkey(&b, q->place >= 0 ? place_key(fd, q->place) : "");
            w32(&b, q->value);
        }
        unsigned ng = 0;
        for (unsigned k = 0; k < fd->goal_count && k < FARM_GOALS_MAX; k++) ng += f->goals_done >> k & 1;
        w32(&b, ng);
        for (unsigned k = 0; k < fd->goal_count && k < FARM_GOALS_MAX; k++)
            if (f->goals_done >> k & 1) wkey(&b, fd->goals[k].key);
    }
    sec_end(&b, s);

    // Guida a missioni e incarichi del giorno (risorse e luoghi per chiave).
    s = sec_begin(&b, "GUID");
    {
        w8(&b, f->guide.step);
        w8(&b, f->guide.skipped);
        w32(&b, f->guide.events);
        const farm_tasks *k = &f->tasks;
        w32(&b, (uint32_t)k->day);
        w8(&b, FARM_TASKS);
        for (unsigned j = 0; j < FARM_TASKS; j++) {
            const farm_task *x = &k->t[j];
            w8(&b, x->kind);
            const char *key = "";
            if (x->param >= 0) key = x->kind == TASK_COLLECT ? place_key(fd, x->param) : res_key(fd, x->param);
            wkey(&b, key);
            w16(&b, x->target);
            w16(&b, x->progress);
            w8(&b, x->done);
            w32(&b, x->money);
        }
        w8(&b, k->bonus);
        w32(&b, k->bonus_money);
        wkey(&b, k->bonus_res >= 0 ? res_key(fd, k->bonus_res) : "");
        w32(&b, k->done_total);
    }
    sec_end(&b, s);

    // Migliorie (bit dell'effetto, fissati nel codice), Rifondazione, Semi d'oro, sfide.
    s = sec_begin(&b, "LGCY");
    w16(&b, f->legacy.perks);
    w16(&b, f->legacy.refounds);
    w8(&b, f->legacy.seeds_bonus);
    w8(&b, f->legacy.challenges);
    w8(&b, f->legacy.quit);
    w8(&b, f->legacy.charm);
    w64(&b, f->legacy.founded);
    sec_end(&b, s);

    // Storia, profilo del 3DS e titoli (luoghi e titoli per chiave).
    s = sec_begin(&b, "STRY");
    {
        const farm_story *st = &f->story;
        w8(&b, st->chapters);
        wkey(&b, st->discount >= 0 ? place_key(fd, st->discount) : "");
        wbytes(&b, st->name, FARM_NAME_MAX);
        w8(&b, st->bday_month);
        w8(&b, st->bday_day);
        w16(&b, (uint16_t)st->bday_year);
        unsigned n = 0;
        for (unsigned k = 0; k < fd->title_count && k < 32; k++) n += st->titles >> k & 1;
        w8(&b, (uint8_t)n);
        for (unsigned k = 0; k < fd->title_count && k < 32; k++)
            if (st->titles >> k & 1) wkey(&b, fd->titles[k].key);
        wkey(&b, st->title >= 0 && (unsigned)st->title < fd->title_count ? fd->titles[st->title].key : "");
    }
    sec_end(&b, s);

    // Almanacco: risorse, ricette (prodotto e laboratorio), luoghi e clienti per chiave.
    s = sec_begin(&b, "ALMA");
    {
        const farm_almanac *a = &f->almanac;
        unsigned n = 0;
        for (unsigned r = 0; r < fd->res_count && r < FARM_STATS_RES; r++) n += a->res[r / 8] >> (r % 8) & 1;
        w16(&b, (uint16_t)n);
        for (unsigned r = 0; r < fd->res_count && r < FARM_STATS_RES; r++)
            if (a->res[r / 8] >> (r % 8) & 1) wkey(&b, res_key(fd, (int)r));
        n = 0;
        for (unsigned r = 0; r < fd->recipe_count && r < FARM_ALMANAC_RECIPES; r++) n += a->recipes[r / 8] >> (r % 8) & 1;
        w16(&b, (uint16_t)n);
        for (unsigned r = 0; r < fd->recipe_count && r < FARM_ALMANAC_RECIPES; r++)
            if (a->recipes[r / 8] >> (r % 8) & 1) {
                wkey(&b, res_key(fd, fd->recipes[r].product));
                wkey(&b, place_key(fd, fd->recipes[r].place));
            }
        n = 0;
        for (unsigned p = 0; p < fd->place_count && p < 64; p++) n += a->places >> p & 1;
        w8(&b, (uint8_t)n);
        for (unsigned p = 0; p < fd->place_count && p < 64; p++)
            if (a->places >> p & 1) wkey(&b, place_key(fd, (int)p));
        w16(&b, a->traits);
        w32(&b, a->auras);
        n = 0;
        for (unsigned c = 0; c < fd->client_count && c < 16; c++) n += a->clients >> c & 1;
        w8(&b, (uint8_t)n);
        for (unsigned c = 0; c < fd->client_count && c < 16; c++)
            if (a->clients >> c & 1) wkey(&b, fd->clients[c].key);
    }
    sec_end(&b, s);

    // Comodita': lucchetti dei posti (luogo per chiave), passi e soglie di Fine giornata.
    s = sec_begin(&b, "CMFT");
    {
        unsigned n = 0;
        for (unsigned p = 0; p < f->place_count; p++) n += f->places[p].locked != 0;
        w8(&b, (uint8_t)n);
        for (unsigned p = 0; p < f->place_count; p++)
            if (f->places[p].locked) {
                wkey(&b, place_key(fd, (int)p));
                w8(&b, f->places[p].locked);
            }
        w8(&b, f->eod.steps);
        w8(&b, f->eod.surplus_n);
        for (unsigned k = 0; k < f->eod.surplus_n; k++) {
            wkey(&b, res_key(fd, f->eod.surplus[k].res));
            w32(&b, f->eod.surplus[k].keep);
        }
    }
    sec_end(&b, s);

    s = sec_begin(&b, "VACA");
    w64(&b, f->vacation.start);
    w64(&b, f->vacation.until);
    w64(&b, f->vacation.last);
    sec_end(&b, s);

    // Registro degli eventi, dal piu' vecchio (luoghi e risorse per chiave).
    s = sec_begin(&b, "EVLG");
    w16(&b, (uint16_t)f->events.n);
    for (unsigned k = f->events.n; k-- > 0;) {
        const farm_event *e = events_get(f, k);
        w64(&b, e->t);
        w8(&b, e->kind);
        w8(&b, e->param);
        wkey(&b, e->place >= 0 ? place_key(fd, e->place) : "");
        wkey(&b, e->res >= 0 ? res_key(fd, e->res) : "");
        w16(&b, e->qty);
        w16(&b, e->species);
        w32(&b, e->money);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "MINI");
    w8(&b, FARM_MINIGAMES);
    for (unsigned k = 0; k < FARM_MINIGAMES; k++) w32(&b, (uint32_t)f->minigame_day[k]);
    sec_end(&b, s);

    s = sec_begin(&b, "TRNR");
    w8(&b, f->trainer.known);
    w32(&b, f->trainer.otid);
    wbytes(&b, f->trainer.ot_name, 7);
    w8(&b, f->trainer.gender);
    w8(&b, f->trainer.language);
    w8(&b, f->trainer.game);
    sec_end(&b, s);

    s = sec_begin(&b, "GIFT");
    w32(&b, FARM_GIFTS);
    for (unsigned k = 0; k < FARM_GIFTS; k++) {
        const farm_gift *g = &f->gifts[k];
        w8(&b, g->kind);
        w16(&b, g->species);
        w8(&b, g->level);
        w32(&b, g->pid);
        wbytes(&b, g->ivs, 6);
        w64(&b, g->expires);
    }
    sec_end(&b, s);

    s = sec_begin(&b, "PLAN");
    w32(&b, FARM_PLANS);
    for (unsigned k = 0; k < FARM_PLANS; k++) {
        const farm_plan *p = &f->plans[k];
        w8(&b, p->used);
        wbytes(&b, p->name, FARM_PLAN_NAME);
        w8(&b, (uint8_t)p->hour);
        w32(&b, p->count);
        for (unsigned j = 0; j < p->count; j++) {
            w32(&b, p->e[j].mon);
            wkey(&b, place_key(fd, p->e[j].place));
            w8(&b, p->e[j].slot);
        }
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
        // Campi della fase 3: assenti in un record piu' corto, restano ai valori iniziali.
        if (r.at < r.n) {
            for (unsigned k = 0; k < 4; k++) m->moves[k] = r16(&r);
            m->flags = r8(&r);
            rkey(&r, key);
            m->tool = key[0] ? (int16_t)fd_res_find(fd, key) : -1;
            m->tool_min = r32(&r);
            if (m->tool < 0 || !fd_tool_for(fd, m->tool)) m->tool = -1, m->tool_min = 0;
            m->buff_soup = r16(&r);
            m->buff_icecream = r16(&r);
            m->buff_block = r16(&r);
            rkey(&r, key);
            m->mood_place = key[0] ? (int16_t)fd_place_find(fd, key) : -1;
            m->mood_since = r64(&r);
            rkey(&r, key);
            m->mood_other = key[0] ? (int16_t)fd_place_find(fd, key) : -1;
            m->mood_other_min = r16(&r);
            m->cold_until = r64(&r);
            m->last_cold = r64(&r);
            m->exp_min = r16(&r);
            m->friend_acc = r16(&r);
            if (r.err) return false;
            if (m->friend_acc >= FARM_FRIEND_UNIT) m->friend_acc = 0;
        }
        if (r.at < r.n) {
            m->egg_left = r16(&r);
            if (r.err) return false;
        }
        if (r.at < r.n) {
            m->trip = (int8_t)r8(&r);
            m->loan_until = r64(&r);
            if (r.err) return false;
            if (m->trip >= FARM_TRIPS) m->trip = -1;
        }
        if (r.at < r.n) {
            m->month_value = rf(&r);
            if (r.err) return false;
            if (!(m->month_value >= 0.0f)) m->month_value = 0.0f;
        }
        if (!(m->energy >= 0 && m->energy <= FARM_ENERGY_MAX)) m->energy = FARM_ENERGY_MAX;
    }
    return !b->err;
}

static bool r_quality(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1000) return false;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        char key[FD_KEY];
        rkey(b, key);
        uint8_t st = r8(b);
        int p = fd_place_find(fd, key);
        if (p >= 0 && !b->err) f->places[p].batch_stars = st > 3 ? 3 : st;
    }
    return !b->err;
}

static bool r_market(rbuf *b, farm *f, const farmdata *fd) {
    f->market_day = (int32_t)r32(b);
    f->exchange_seq = r32(b);
    uint32_t n = r32(b);
    if (n > 10000 || b->err) return false;
    if (fd->res_count) {
        free(f->sold);
        f->sold = calloc(fd->res_count, sizeof(*f->sold));
        if (!f->sold) return false;
        f->sold_n = fd->res_count;
    }
    for (uint32_t i = 0; i < n && !b->err; i++) {
        char key[FD_KEY];
        rkey(b, key);
        uint16_t q = r16(b);
        int r = fd_res_find(fd, key);
        if (r >= 0 && (unsigned)r < f->sold_n) f->sold[r] = q;
    }
    return !b->err;
}

static int key_client(const farmdata *fd, const char *key) { return key[0] ? fd_client_find(fd, key) : -1; }

static bool r_orders(rbuf *b, farm *f, const farmdata *fd) {
    f->next_order = r64(b);
    f->legend_month = (int32_t)r32(b);
    f->orders_done = r32(b);
    uint32_t n = r32(b);
    if (n > 64 || b->err) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        farm_order o;
        memset(&o, 0, sizeof(o));
        char key[FD_KEY];
        o.kind = r8(b);
        rkey(b, key);
        o.client = (int8_t)key_client(fd, key);
        o.n = r8(b);
        bool lost = o.n > FARM_ORDER_ITEMS || o.kind > ORDER_LEGEND;
        for (unsigned j = 0; j < FARM_ORDER_ITEMS; j++) {
            rkey(b, key);
            o.res[j] = (int16_t)(key[0] ? fd_res_find(fd, key) : -1);
            o.qty[j] = r16(b);
            o.stars[j] = r8(b);
            if (j < o.n && o.res[j] < 0) lost = true; // risorsa sparita dai TSV
            if (j < o.n && (o.stars[j] < 1 || o.stars[j] > 3)) o.stars[j] = 1;
        }
        o.money = r32(b);
        o.rep = r8(b);
        o.species = r16(b);
        o.posted = r64(b);
        o.expires = r64(b);
        if (o.client < 0 && o.kind != ORDER_FAIR) lost = true; // cliente sparito
        if (lost) memset(&o, 0, sizeof(o));
        // Gli ultimi 3 posti sono fiera, cuore e leggendario: i file scritti con meno posti
        // normali (3 prima della miglioria "ordine") si leggono spostandoli in coda.
        uint32_t normal = n >= 3 ? n - 3 : n, slot = k < normal ? k : FARM_ORDERS + (k - normal);
        if (k < normal && k >= FARM_ORDERS) continue;
        if (slot < FARM_ORDER_SLOTS && !b->err) f->orders[slot] = o;
    }
    return !b->err;
}

static bool r_clients(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1000) return false;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        char key[FD_KEY];
        rkey(b, key);
        uint16_t pts = r16(b);
        uint8_t reached = r8(b);
        int c = fd_client_find(fd, key);
        if (c >= 0 && c < FD_CLIENTS_MAX && !b->err) f->clients[c].points = pts, f->clients[c].reached = reached;
    }
    return !b->err;
}

static bool r_contract(rbuf *b, farm *f, const farmdata *fd) {
    farm_contract k;
    char key[FD_KEY];
    k.week = (int32_t)r32(b);
    k.active = r8(b) != 0;
    rkey(b, key);
    k.client = (int8_t)key_client(fd, key);
    rkey(b, key);
    k.res = (int16_t)(key[0] ? fd_res_find(fd, key) : -1);
    k.qty = r16(b);
    k.stars = r8(b);
    k.pay = r32(b);
    k.prize = r32(b);
    k.rep = r8(b);
    k.delivered = r8(b);
    if (b->err) return false;
    if (k.qty && (k.res < 0 || k.stars < 1 || k.stars > 3)) k.active = false, k.qty = 0, k.res = -1; // non valida
    f->contract = k;
    return true;
}

static bool r_mail(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1000) return false;
    f->mail_count = 0;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        farm_mail m;
        char key[FD_KEY];
        m.kind = r8(b);
        rkey(b, key);
        m.client = (int8_t)key_client(fd, key);
        m.param = r8(b);
        uint8_t fl = r8(b);
        m.read = fl & 1;
        m.claimed = (fl >> 1) & 1;
        m.time = r64(b);
        m.money = r32(b);
        rkey(b, key);
        m.res = (int16_t)(key[0] ? fd_res_find(fd, key) : -1);
        m.stars = r8(b);
        m.qty = r16(b);
        m.species = r16(b);
        m.pid = r32(b);
        if (m.res < 0) m.qty = 0;
        if (m.kind >= MAIL_KIND_COUNT) m.kind = MAIL_NOTE;
        if (!b->err && f->mail_count < FARM_MAIL_MAX) f->mail[f->mail_count++] = m;
    }
    return !b->err;
}

static bool r_legends(rbuf *b, farm *f) {
    uint32_t n = r32(b);
    if (n > 1000) return false;
    f->legends_got_n = 0;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        uint16_t sp = r16(b);
        if (!b->err && f->legends_got_n < FARM_LEGENDS_GOT) f->legends_got[f->legends_got_n++] = sp;
    }
    return !b->err;
}

static int key_res(const farmdata *fd, const char *key);
static int key_place(const farmdata *fd, const char *key);

static bool r_auction(rbuf *b, farm *f, const farmdata *fd) {
    farm_auction a;
    memset(&a, 0, sizeof(a));
    a.week = (int32_t)r32(b);
    a.resolved = r8(b) != 0;
    uint32_t n = r32(b);
    if (n > 16 || b->err) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        farm_lot l;
        char key[FD_KEY];
        l.kind = r8(b);
        rkey(b, key);
        l.res = (int16_t)key_res(fd, key);
        l.stars = r8(b);
        l.qty = r16(b);
        l.species = r16(b);
        l.value = r32(b);
        l.rival = r32(b);
        l.bid = r32(b);
        if ((l.kind == LOT_RES && l.res < 0) || l.kind > LOT_EGG) {
            f->money += l.bid; // lotto sparito dai TSV: l'offerta torna indietro
            memset(&l, 0, sizeof(l));
        }
        if (k < FARM_LOTS) a.lots[k] = l;
    }
    if (b->err) return false;
    f->auction = a;
    return true;
}

static bool r_vendor(rbuf *b, farm *f) {
    f->vendor.visit = r64(b);
    rbytes(b, f->vendor.bought, FARM_VENDOR_ITEMS);
    return !b->err;
}

static bool r_barter(rbuf *b, farm *f, const farmdata *fd) {
    farm_barters x;
    memset(&x, 0, sizeof(x));
    x.day = (int32_t)r32(b);
    unsigned n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        farm_barter o;
        char key[FD_KEY];
        rkey(b, key);
        o.give = (int16_t)key_res(fd, key);
        rkey(b, key);
        o.get = (int16_t)key_res(fd, key);
        o.give_qty = r16(b);
        o.get_qty = r16(b);
        o.taken = r8(b) != 0;
        if (o.give >= 0 && o.get >= 0 && x.n < FARM_BARTERS) x.offers[x.n++] = o;
    }
    if (b->err) return false;
    f->barter = x;
    return true;
}

static bool r_contest(rbuf *b, farm *f, const farmdata *fd) {
    farm_contest c;
    char key[FD_KEY];
    c.week = (int32_t)r32(b);
    rkey(b, key);
    c.res = (int16_t)key_res(fd, key);
    uint8_t fl = r8(b);
    c.delivered = fl & 1;
    c.resolved = (fl >> 1) & 1;
    c.score = r16(b);
    for (unsigned k = 0; k < 3; k++) c.rivals[k] = r16(b);
    for (unsigned k = 0; k < 3; k++) f->medals[k] = r16(b);
    if (b->err) return false;
    f->contest = c;
    return true;
}

// Le donazioni a un'opera che non c'e' piu' (o a una richiesta cambiata) tornano in magazzino.
static bool r_town(rbuf *b, farm *f, const farmdata *fd) {
    farm_town t;
    memset(&t, 0, sizeof(t));
    char key[FD_KEY];
    t.level = r8(b);
    rkey(b, key);
    int w = key[0] ? fd_work_find(fd, key) : -1;
    t.work = (int8_t)(w >= 0 && w < 32 ? w : -1);
    unsigned nn = r8(b);
    if (nn > 16) return false;
    for (unsigned k = 0; k < nn && !b->err; k++) {
        rkey(b, key);
        uint16_t given = r16(b);
        int res = key[0] ? fd_res_find(fd, key) : -1;
        if (t.work >= 0 && k < FARM_WORK_NEEDS && k < fd->works[t.work].n && fd->works[t.work].res[k] == res) {
            uint16_t need = fd->works[t.work].qty[k];
            t.given[k] = given;
            if (given > need) { // richiesta piu' piccola nel TSV nuovo: l'eccesso torna indietro
                farm_stock_add(&f->stock, res, 1, given - need);
                t.given[k] = need;
            }
        } else if (given && res >= 0) {
            farm_stock_add(&f->stock, res, 1, given);
        }
    }
    unsigned nd = r8(b);
    for (unsigned k = 0; k < nd && !b->err; k++) {
        rkey(b, key);
        int d = fd_work_find(fd, key);
        if (d >= 0 && d < 32) t.done |= 1u << d;
    }
    if (t.work >= 0 && (t.done >> t.work & 1)) t.work = -1;
    t.rep_value = r32(b);
    t.visit_day = (int32_t)r32(b);
    t.visit_points = r32(b);
    t.ticket_day = (int32_t)r32(b);
    t.ticket_last = r32(b);
    t.ticket_total = (uint64_t)r64(b);
    t.legend2_month = (int32_t)r32(b);
    if (b->err) return false;
    if (t.level < 1) t.level = 1;
    f->town = t;
    return true;
}

static bool r_place_fx(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1024) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        char key[FD_KEY];
        rkey(b, key);
        int64_t v[4];
        for (unsigned j = 0; j < 4; j++) v[j] = r64(b);
        int p = fd_place_find(fd, key);
        if (p < 0 || b->err) continue; // luogo sparito dai TSV
        farm_place *q = &f->places[p];
        q->boost_until = v[0];
        q->rare_until = v[1];
        q->repel_until = v[2];
        q->kit_until = v[3];
    }
    return !b->err;
}

// Una nave con una risorsa sparita dai TSV paga lo stesso al ritorno (i ₽ sono gia' fissati).
static bool r_services(rbuf *b, farm *f, const farmdata *fd) {
    farm_services v;
    farm_services_reset(&v);
    char key[FD_KEY];
    v.spa_day = (int32_t)r32(b);
    unsigned n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        int64_t fed = r64(b);
        rkey(b, key);
        int p = key[0] ? key_place(fd, key) : -1;
        if (k < FD_MAX_LEVEL) {
            v.gym_fed[k] = fed;
            v.school_place[k] = (int16_t)(p >= 0 && fd->places[p].kind != PLACE_SERVICE ? p : -1);
        }
    }
    n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        uint32_t keep = r32(b);
        int r = key_res(fd, key);
        if (k < FARM_STALLS && r >= 0) v.stalls[k].res = (int16_t)r, v.stalls[k].keep = keep;
    }
    n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        int r = key_res(fd, key);
        if (r >= 0 && v.museum_n < FARM_MUSEUM_MAX) v.museum[v.museum_n++] = (int16_t)r;
    }
    v.museum_value = r32(b);
    n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        farm_ship x;
        rkey(b, key);
        bool used = key[0] != 0;
        x.res = (int16_t)key_res(fd, key);
        x.stars = r8(b);
        x.qty = r16(b);
        x.money = r32(b);
        x.start = r64(b);
        x.end = r64(b);
        if (used && x.res < 0) x.res = 0; // risorsa sparita: la nave torna e paga comunque
        if (k < FARM_SHIPS && used) v.ships[k] = x;
    }
    v.ship_week = (int32_t)r32(b);
    v.ships_week_n = r8(b);
    if (b->err) return false;
    f->sv = v;
    return true;
}

static bool r_secrets(rbuf *b, farm *f, const farmdata *fd) {
    unsigned n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        char key[FD_KEY];
        rkey(b, key);
        uint8_t known = r8(b), hints = r8(b);
        int res = key_res(fd, key);
        for (unsigned s = 0; s < fd->secret_count && res >= 0; s++) {
            if (fd->recipes[fd->secrets[s]].product != res) continue;
            if (known) f->secrets_known |= (uint16_t)(1u << s);
            f->secret_hints[s] = hints;
        }
    }
    return !b->err;
}

// Le ricette della coda che non esistono piu' si saltano.
static bool r_lab_queues(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1024) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        char key[FD_KEY];
        rkey(b, key);
        int p = key_place(fd, key);
        unsigned nq = r8(b), used = 0;
        for (unsigned q = 0; q < nq && !b->err; q++) {
            rkey(b, key);
            int r = p >= 0 && key[0] ? fd_recipe_find(fd, p, key_res(fd, key)) : -1;
            if (r >= 0 && used < FARM_LAB_QUEUE) f->places[p].queue[used++] = (int16_t)r;
        }
    }
    return !b->err;
}

// Una decorazione senza luogo valido torna in magazzino.
static bool r_decor(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1024) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        char rk[FD_KEY], pk[FD_KEY];
        rkey(b, rk);
        rkey(b, pk);
        uint8_t slot = r8(b);
        int res = key_res(fd, rk), p = key_place(fd, pk);
        if (b->err || res < 0) continue;
        bool taken = false;
        for (unsigned j = 0; j < f->decor_count; j++) taken |= f->decor[j].place == p && f->decor[j].slot == slot;
        if (p >= 0 && !taken && f->decor_count < FARM_DECOR_MAX)
            f->decor[f->decor_count++] = (farm_decor){(int16_t)res, (int16_t)p, slot};
        else
            farm_stock_add(&f->stock, res, 1, 1);
    }
    return !b->err;
}

// Le voci di risorse e luoghi spariti dai TSV si perdono.
static bool r_stats(rbuf *b, farm *f, const farmdata *fd) {
    farm_stats *st = &f->stats;
    unsigned n = r8(b), ni = r8(b);
    if (n > FARM_STATS_DAYS || ni > 16) return false;
    for (unsigned j = 0; j < n && !b->err; j++) {
        farm_day *d = &st->days[j];
        d->day = (int32_t)r32(b);
        for (unsigned k = 0; k < ni; k++) {
            uint32_t v = r32(b);
            if (k < INCOME_COUNT) d->income[k] = v;
        }
        d->coins_bought = r16(b);
        d->coins_sold = r16(b);
        unsigned np = r16(b);
        for (unsigned k = 0; k < np && !b->err; k++) {
            char key[FD_KEY];
            rkey(b, key);
            uint32_t v = r32(b);
            int r = key_res(fd, key);
            if (r >= 0 && r < FARM_STATS_RES) d->produced[r] = v;
        }
        unsigned nw = r16(b);
        for (unsigned k = 0; k < nw && !b->err; k++) {
            char key[FD_KEY];
            rkey(b, key);
            uint32_t v = r32(b);
            int p = key_place(fd, key);
            if (p >= 0 && p < FD_MAX_PLACES) d->work_min[p] = v;
        }
    }
    st->head = n ? n - 1 : 0;
    for (unsigned k = 0; k < ni; k++) {
        uint64_t v = r64(b);
        if (k < INCOME_COUNT) st->income[k] = v;
    }
    unsigned np = r16(b);
    for (unsigned k = 0; k < np && !b->err; k++) {
        char key[FD_KEY];
        rkey(b, key);
        uint64_t v = r64(b);
        int r = key_res(fd, key);
        if (r >= 0 && r < FARM_STATS_RES) st->produced[r] = v;
    }
    st->coins_bought = r32(b);
    st->coins_sold = r32(b);
    st->work_min = r64(b);
    st->stars3 = r32(b);
    st->batches = r32(b);
    st->hatched = r32(b);
    st->fossils = r32(b);
    st->trips = r32(b);
    st->rescues = r32(b);
    st->chased = r32(b);
    st->levelups = r32(b);
    st->shiny = r8(b) != 0;
    if (b->at < b->n) {
        unsigned nf = r8(b);
        for (unsigned k = 0; k < nf && !b->err; k++) {
            uint32_t v = r32(b);
            if (k < 4) st->festival[k] = v;
        }
    }
    return !b->err;
}

static bool r_registry(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 65535) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        farm_registry r;
        char key[FD_KEY];
        r.species = r16(b);
        r.minutes = r32(b);
        r.best_level = r8(b);
        rkey(b, key);
        r.best_place = (int16_t)key_place(fd, key);
        r.plaques = r16(b);
        if (!b->err && f->registry_count < FARM_REGISTRY_MAX) f->registry[f->registry_count++] = r;
    }
    n = r32(b);
    if (n > 65535) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        farm_plaque q;
        char key[FD_KEY];
        q.pid = r32(b);
        q.otid = r32(b);
        q.species = r16(b);
        q.month = (int32_t)r32(b);
        rkey(b, key);
        q.place = (int16_t)key_place(fd, key);
        q.value = r32(b);
        if (!b->err && f->plaque_count < FARM_PLAQUES) f->plaques[f->plaque_count++] = q;
    }
    n = r32(b);
    if (n > 1024) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        char key[FD_KEY];
        rkey(b, key);
        int g = fd_goal_find(fd, key);
        if (g >= 0 && g < FARM_GOALS_MAX) f->goals_done |= 1ull << g;
    }
    return !b->err;
}

// Un incarico con una risorsa o un luogo spariti dai TSV si chiude senza premio.
static bool r_comfort(rbuf *b, farm *f, const farmdata *fd) {
    char key[FD_KEY];
    unsigned n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        uint8_t bits = r8(b);
        int p = key_place(fd, key);
        if (p >= 0 && (unsigned)p < f->place_count) f->places[p].locked = bits;
    }
    f->eod.steps = r8(b) & EOD_ALL;
    n = r8(b);
    f->eod.surplus_n = 0;
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        uint32_t keep = r32(b);
        int r = key_res(fd, key);
        if (r >= 0 && f->eod.surplus_n < FARM_SURPLUS_MAX)
            f->eod.surplus[f->eod.surplus_n++] = (farm_surplus){(int16_t)r, keep};
    }
    return !b->err;
}

static bool r_vacation(rbuf *b, farm *f) {
    f->vacation.start = r64(b);
    f->vacation.until = r64(b);
    f->vacation.last = r64(b);
    return !b->err;
}

static bool r_events(rbuf *b, farm *f, const farmdata *fd) {
    memset(&f->events, 0, sizeof(f->events));
    char key[FD_KEY];
    unsigned n = r16(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        farm_event e = {0};
        e.t = r64(b);
        e.kind = r8(b);
        e.param = r8(b);
        rkey(b, key);
        e.place = (int16_t)key_place(fd, key);
        rkey(b, key);
        e.res = (int16_t)key_res(fd, key);
        e.qty = r16(b);
        e.species = r16(b);
        e.money = r32(b);
        if (!b->err && e.kind > EV_NONE && e.kind < EV_KIND_COUNT) events_add(f, &e);
    }
    return !b->err;
}

static bool r_minigames(rbuf *b, farm *f) {
    unsigned n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        int32_t d = (int32_t)r32(b);
        if (k < FARM_MINIGAMES) f->minigame_day[k] = d;
    }
    return !b->err;
}

static bool r_story(rbuf *b, farm *f, const farmdata *fd) {
    farm_story *st = &f->story;
    st->chapters = r8(b);
    if (st->chapters > fd->chapter_count) st->chapters = (uint8_t)fd->chapter_count;
    char key[FD_KEY];
    rkey(b, key);
    st->discount = (int16_t)key_place(fd, key);
    rbytes(b, st->name, FARM_NAME_MAX);
    st->name[FARM_NAME_MAX - 1] = '\0';
    st->bday_month = r8(b);
    st->bday_day = r8(b);
    if (st->bday_month > 12 || st->bday_day > 31) st->bday_month = st->bday_day = 0;
    st->bday_year = (int16_t)r16(b);
    unsigned n = r8(b);
    st->titles = 0;
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        int t = fd_title_find(fd, key);
        if (t >= 0 && t < 32) st->titles |= 1u << t;
    }
    rkey(b, key);
    int t = key[0] ? fd_title_find(fd, key) : -1;
    st->title = (int8_t)(t >= 0 && t < 32 && (st->titles >> t & 1) ? t : -1);
    return !b->err;
}

static bool r_almanac(rbuf *b, farm *f, const farmdata *fd) {
    farm_almanac *a = &f->almanac;
    memset(a, 0, sizeof(*a));
    char key[FD_KEY], key2[FD_KEY];
    unsigned n = r16(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        int r = key_res(fd, key);
        if (r >= 0 && r < FARM_STATS_RES) a->res[r / 8] |= (uint8_t)(1u << (r % 8));
    }
    n = r16(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        rkey(b, key2);
        int res = key_res(fd, key), place = key_place(fd, key2);
        for (unsigned r = 0; r < fd->recipe_count && r < FARM_ALMANAC_RECIPES; r++)
            if (res >= 0 && fd->recipes[r].product == res && fd->recipes[r].place == place)
                a->recipes[r / 8] |= (uint8_t)(1u << (r % 8));
    }
    n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        int p = key_place(fd, key);
        if (p >= 0 && p < 64) a->places |= 1ull << p;
    }
    a->traits = (uint16_t)(r16(b) & ((1u << TRAIT_COUNT) - 1u));
    a->auras = r32(b) & ((1u << AURA_COUNT) - 1u) & ~1u;
    n = r8(b);
    for (unsigned k = 0; k < n && !b->err; k++) {
        rkey(b, key);
        int c = key_client(fd, key);
        if (c >= 0 && c < 16) a->clients |= (uint16_t)(1u << c);
    }
    return !b->err;
}

static bool r_legacy(rbuf *b, farm *f) {
    farm_legacy *l = &f->legacy;
    l->perks = (uint16_t)(r16(b) & ((1u << PERK_COUNT) - 1u));
    l->refounds = r16(b);
    l->seeds_bonus = r8(b);
    if (l->seeds_bonus > FARM_SEEDS_MAX) l->seeds_bonus = FARM_SEEDS_MAX;
    l->challenges = r8(b) & CHAL_ALL;
    l->quit = r8(b) & CHAL_ALL;
    l->charm = r8(b) != 0;
    l->founded = (int64_t)r64(b);
    return !b->err;
}

static bool r_guide(rbuf *b, farm *f, const farmdata *fd) {
    f->guide.step = r8(b);
    f->guide.skipped = r8(b) != 0;
    f->guide.events = r32(b);
    farm_tasks *k = &f->tasks;
    k->day = (int32_t)r32(b);
    unsigned n = r8(b);
    for (unsigned j = 0; j < n && !b->err; j++) {
        farm_task x;
        char key[FD_KEY];
        x.kind = r8(b);
        rkey(b, key);
        x.target = r16(b);
        x.progress = r16(b);
        x.done = r8(b) != 0;
        x.money = r32(b);
        x.param = -1;
        if (key[0]) {
            x.param = (int16_t)(x.kind == TASK_COLLECT ? key_place(fd, key) : key_res(fd, key));
            if (x.param < 0) x.done = true;
        }
        if (x.kind >= TASK_KIND_COUNT) x.done = true, x.kind = TASK_SELL;
        if (j < FARM_TASKS) k->t[j] = x;
    }
    k->bonus = r8(b) != 0;
    k->bonus_money = r32(b);
    char key[FD_KEY];
    rkey(b, key);
    k->bonus_res = (int16_t)key_res(fd, key);
    k->done_total = r32(b);
    return !b->err;
}

// Un guasto in un luogo che non e' piu' un laboratorio si perde.
static bool r_incidents(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1024) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        char key[FD_KEY];
        rkey(b, key);
        int p = key_place(fd, key);
        if (p >= 0 && fd->places[p].kind == PLACE_LAB) f->places[p].broken = true;
    }
    uint32_t nb = r32(b);
    if (nb > 65535) return false;
    for (uint32_t k = 0; k < nb && !b->err; k++) {
        farm_beast x;
        x.species = r16(b);
        x.seen = r16(b);
        x.chased = r16(b);
        x.kept = r16(b);
        if (!b->err && f->beast_count < FARM_BESTIARY_MAX) f->beasts[f->beast_count++] = x;
    }
    return !b->err;
}

static bool r_trainer(rbuf *b, farm *f) {
    farm_trainer t;
    t.known = r8(b) != 0;
    t.otid = r32(b);
    rbytes(b, t.ot_name, 7);
    t.gender = r8(b) & 1;
    t.language = r8(b);
    t.game = r8(b);
    if (b->err) return false;
    f->trainer = t;
    return true;
}

static bool r_jobs(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 1000000) return false;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        uint32_t pid = r32(b), otid = r32(b);
        char key[FD_KEY];
        rkey(b, key);
        uint32_t points = r32(b);
        int place = strcmp(key, "@esploratore") ? fd_place_find(fd, key) : FARM_JOB_EXPLORER;
        if ((place >= 0 || place == FARM_JOB_EXPLORER) && !b->err) farm_job_add(f, pid, otid, place, points);
    }
    return !b->err;
}

static bool r_pairs(rbuf *b, farm *f) {
    uint32_t n = r32(b);
    if (n > 1000000) return false;
    for (uint32_t i = 0; i < n && !b->err; i++) {
        farm_mon a = {0}, c = {0};
        a.pid = r32(b);
        a.otid = r32(b);
        c.pid = r32(b);
        c.otid = r32(b);
        uint32_t minutes = r32(b);
        int64_t last = r64(b);
        uint8_t flags = r8(b);
        if (b->err) break;
        int k = farm_pair_index(f, &a, &c, true);
        if (k < 0) return false;
        f->pairs[k].minutes = minutes;
        f->pairs[k].last_together = last;
        f->pairs[k].flags = flags;
    }
    return !b->err;
}

static bool r_agency(rbuf *b, farm *f) {
    f->agency_day = r64(b);
    uint32_t n = r32(b);
    if (n > FARM_OFFERS_MAX) return false;
    f->offer_count = n;
    for (uint32_t i = 0; i < n; i++) {
        farm_offer *o = &f->offers[i];
        o->species = r16(b);
        o->level = r8(b);
        o->pid = r32(b);
        rbytes(b, o->ivs, 6);
        uint8_t fl = r8(b);
        o->shiny = fl & 1;
        o->taken = (fl >> 1) & 1;
        o->price = r32(b);
    }
    return !b->err;
}

static bool r_plans(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    for (uint32_t k = 0; k < n && !b->err; k++) {
        farm_plan tmp = {0};
        tmp.used = r8(b) != 0;
        rbytes(b, tmp.name, FARM_PLAN_NAME);
        tmp.name[FARM_PLAN_NAME - 1] = '\0';
        tmp.hour = (int8_t)r8(b);
        if (tmp.hour < -1 || tmp.hour > 23) tmp.hour = -1;
        uint32_t c = r32(b);
        if (c > 100000) return false;
        for (uint32_t j = 0; j < c && !b->err; j++) {
            farm_plan_entry e;
            char key[FD_KEY];
            e.mon = r32(b);
            rkey(b, key);
            e.slot = r8(b);
            e.place = (int16_t)fd_place_find(fd, key);
            if (e.place >= 0 && tmp.count < FARM_PLAN_SLOTS) tmp.e[tmp.count++] = e;
        }
        if (k < FARM_PLANS) f->plans[k] = tmp;
    }
    return !b->err;
}

static int key_res(const farmdata *fd, const char *key) { return key[0] ? fd_res_find(fd, key) : -1; }
static int key_place(const farmdata *fd, const char *key) { return key[0] ? fd_place_find(fd, key) : -1; }

static bool r_trips(rbuf *b, farm *f, const farmdata *fd) {
    uint32_t n = r32(b);
    if (n > 64) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        farm_trip t;
        char key[FD_KEY];
        memset(&t, 0, sizeof(t));
        t.kind = r8(b);
        rkey(b, key);
        t.region = -1;
        for (unsigned i = 0; i < fd->region_count; i++)
            if (!strcmp(fd->regions[i].key, key)) t.region = (int16_t)i;
        t.start = r64(b);
        t.end = r64(b);
        t.n = r8(b);
        for (unsigned j = 0; j < FARM_TRIP_TEAM; j++) t.mon[j] = r32(b);
        t.money = r32(b);
        rkey(b, key);
        t.res = (int16_t)key_res(fd, key);
        t.qty = r16(b);
        t.rep = r8(b);
        rkey(b, key);
        t.job_place = (int16_t)key_place(fd, key);
        if (t.n > FARM_TRIP_TEAM || t.kind > TRIP_RESCUE) return false;
        if (t.kind == TRIP_EXPLORE && t.region < 0) t.kind = TRIP_NONE; // regione sparita: si torna subito
        if (k < FARM_TRIPS && !b->err) f->trips[k] = t;
    }
    return !b->err;
}

static bool r_rescue(rbuf *b, farm *f, const farmdata *fd) {
    char key[FD_KEY];
    farm_rescue *r = &f->rescue;
    f->rep_points = r32(b);
    r->day = r64(b);
    r->kind = r8(b);
    r->type = r8(b);
    r->count = r8(b);
    rkey(b, key);
    r->place = (int16_t)key_place(fd, key);
    r->job_level = r8(b);
    r->hours = r8(b);
    r->money = r32(b);
    rkey(b, key);
    r->res = (int16_t)key_res(fd, key);
    r->qty = r16(b);
    r->rep = r8(b);
    r->taken = r8(b) != 0;
    return !b->err;
}

static bool r_loan(rbuf *b, farm *f, const farmdata *fd) {
    char key[FD_KEY];
    farm_loan *l = &f->loan;
    l->day = r64(b);
    l->species = r16(b);
    l->level = r8(b);
    l->pid = r32(b);
    rbytes(b, l->ivs, 6);
    rkey(b, key);
    l->place = (int16_t)key_place(fd, key);
    l->job_level = r8(b);
    l->hours = r8(b);
    l->money = r32(b);
    rkey(b, key);
    l->res = (int16_t)key_res(fd, key);
    l->qty = r16(b);
    l->taken = r8(b) != 0;
    l->client = -1;
    if (b->at < b->n) {
        rkey(b, key);
        l->client = (int8_t)fd_client_find(fd, key);
    }
    return !b->err;
}

static bool r_gifts(rbuf *b, farm *f) {
    uint32_t n = r32(b);
    if (n > 64) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        farm_gift g;
        g.kind = r8(b);
        g.species = r16(b);
        g.level = r8(b);
        g.pid = r32(b);
        rbytes(b, g.ivs, 6);
        g.expires = r64(b);
        if (g.kind > GIFT_WILD) return false;
        if (k < FARM_GIFTS && !b->err) f->gifts[k] = g;
    }
    return !b->err;
}

static bool r_daycare(rbuf *b, farm *f) {
    uint32_t n = r32(b);
    if (n > 64) return false;
    for (uint32_t k = 0; k < n && !b->err; k++) {
        farm_daycare d;
        d.active = r8(b) != 0;
        d.mon[0] = r32(b);
        d.mon[1] = r32(b);
        d.next_egg = r64(b);
        d.chain = r16(b);
        if (k < FARM_DAYCARE_MAX && !b->err) f->daycare[k] = d;
    }
    return !b->err;
}

farm *farm_clone(const farm *f, const farmdata *fd) {
    uint8_t *data;
    size_t size;
    if (!farm_serialize(f, fd, &data, &size)) return NULL;
    farm *copy = malloc(sizeof(*copy));
    if (copy && farm_deserialize(copy, fd, data, size) != FARM_OK) {
        free(copy);
        copy = NULL;
    }
    free(data);
    if (copy) copy->last_seen = f->last_seen;
    return copy;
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
    f->agency_day = -1;
    f->rescue.day = -1;
    f->loan.day = -1;
    f->loan.client = -1;
    f->town.level = 1; // file senza sezione TOWN (prima del blocco 4 della fase 5)
    f->town.work = -1;
    farm_services_reset(&f->sv);
    f->tasks.bonus_res = -1;
    f->story.discount = -1;
    f->story.title = -1;
    f->eod.steps = EOD_ALL;
    f->place_count = fd->place_count;
    f->places = calloc(fd->place_count ? fd->place_count : 1, sizeof(farm_place));
    if (!f->places) return FARM_ERR_IO;
    for (unsigned p = 0; p < fd->place_count; p++) {
        f->places[p].level = 1;
        f->places[p].choice = -1;
        for (unsigned q = 0; q < FARM_LAB_QUEUE; q++) f->places[p].queue[q] = -1;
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
        else if (!memcmp(tag, "PAIR", 4)) ok = r_pairs(&s, f);
        else if (!memcmp(tag, "AGEN", 4)) ok = r_agency(&s, f);
        else if (!memcmp(tag, "PLAN", 4)) ok = r_plans(&s, f, fd);
        else if (!memcmp(tag, "DAYC", 4)) ok = r_daycare(&s, f);
        else if (!memcmp(tag, "TRIP", 4)) ok = r_trips(&s, f, fd);
        else if (!memcmp(tag, "RESC", 4)) ok = r_rescue(&s, f, fd);
        else if (!memcmp(tag, "LOAN", 4)) ok = r_loan(&s, f, fd);
        else if (!memcmp(tag, "GIFT", 4)) ok = r_gifts(&s, f);
        else if (!memcmp(tag, "TRNR", 4)) ok = r_trainer(&s, f);
        else if (!memcmp(tag, "QUAL", 4)) ok = r_quality(&s, f, fd);
        else if (!memcmp(tag, "MARK", 4)) ok = r_market(&s, f, fd);
        else if (!memcmp(tag, "ORDR", 4)) ok = r_orders(&s, f, fd);
        else if (!memcmp(tag, "CLNT", 4)) ok = r_clients(&s, f, fd);
        else if (!memcmp(tag, "CTRT", 4)) ok = r_contract(&s, f, fd);
        else if (!memcmp(tag, "MAIL", 4)) ok = r_mail(&s, f, fd);
        else if (!memcmp(tag, "LEGC", 4)) ok = r_legends(&s, f);
        else if (!memcmp(tag, "AUCT", 4)) ok = r_auction(&s, f, fd);
        else if (!memcmp(tag, "VEND", 4)) ok = r_vendor(&s, f);
        else if (!memcmp(tag, "BART", 4)) ok = r_barter(&s, f, fd);
        else if (!memcmp(tag, "CONT", 4)) ok = r_contest(&s, f, fd);
        else if (!memcmp(tag, "TOWN", 4)) ok = r_town(&s, f, fd);
        else if (!memcmp(tag, "PLFX", 4)) ok = r_place_fx(&s, f, fd);
        else if (!memcmp(tag, "SERV", 4)) ok = r_services(&s, f, fd);
        else if (!memcmp(tag, "SECR", 4)) ok = r_secrets(&s, f, fd);
        else if (!memcmp(tag, "LABQ", 4)) ok = r_lab_queues(&s, f, fd);
        else if (!memcmp(tag, "DECO", 4)) ok = r_decor(&s, f, fd);
        else if (!memcmp(tag, "INCD", 4)) ok = r_incidents(&s, f, fd);
        else if (!memcmp(tag, "STAT", 4)) ok = r_stats(&s, f, fd);
        else if (!memcmp(tag, "REGI", 4)) ok = r_registry(&s, f, fd);
        else if (!memcmp(tag, "GUID", 4)) ok = r_guide(&s, f, fd);
        else if (!memcmp(tag, "LGCY", 4)) ok = r_legacy(&s, f);
        else if (!memcmp(tag, "STRY", 4)) ok = r_story(&s, f, fd);
        else if (!memcmp(tag, "ALMA", 4)) ok = r_almanac(&s, f, fd);
        else if (!memcmp(tag, "CMFT", 4)) ok = r_comfort(&s, f, fd);
        else if (!memcmp(tag, "VACA", 4)) ok = r_vacation(&s, f);
        else if (!memcmp(tag, "EVLG", 4)) ok = r_events(&s, f, fd);
        else if (!memcmp(tag, "MINI", 4)) ok = r_minigames(&s, f);
        // Altre etichette: sezioni di versioni future, si saltano.
    }
    if (!ok || !seen_farm) {
        farm_free(f);
        return FARM_ERR_CORRUPT;
    }
    // Un Pokemon in un luogo non piu' valido o in un posto doppio torna libero.
    for (unsigned i = 0; i < f->mon_count; i++) {
        farm_mon *m = &f->mons[i];
        if (m->trip >= 0 && f->trips[m->trip].kind == TRIP_NONE) m->trip = -1; // viaggio perso
        if (m->trip >= 0) m->place = -1;
        if (m->place < 0) continue;
        int other = farm_slot_mon(f, m->place, m->slot);
        bool bad_place = fd->places[m->place].kind == PLACE_SERVICE && farm_service_of(fd, m->place) == SERVICE_NONE;
        if (farm_mon_is_guard(m) && (!farm_guard_ok(f, fd, m->place) || farm_mon_is_egg(m))) bad_place = true;
        if (bad_place || (other >= 0 && (unsigned)other != i))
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
