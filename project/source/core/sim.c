#include "sim.h"

#include "aura.h"
#include "away.h"
#include "build.h"
#include "decor.h"
#include "events.h"
#include "festival.h"
#include "incident.h"
#include "lab.h"
#include "legacy.h"
#include "nursery.h"
#include "orders.h"
#include "town.h"
#include "services.h"
#include "stats.h"
#include "story.h"
#include "trade.h"
#include "vacation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "pk.h"

// --- Calendario ------------------------------------------------------------------------
// Algoritmi "days from civil" di Howard Hinnant: validi per qualsiasi data.

static int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void civil_from_days(int64_t z, int *y, int *m, int *d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yoe + era * 400 + (*m <= 2));
}

static int64_t floor_div(int64_t a, int64_t b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0))); }

void sim_date_from_minutes(int64_t minutes, sim_date *d) {
    int64_t days = floor_div(minutes, SIM_MINUTES_PER_DAY);
    int64_t rest = minutes - days * SIM_MINUTES_PER_DAY;
    civil_from_days(days, &d->year, &d->month, &d->day);
    d->hour = (int)(rest / 60);
    d->minute = (int)(rest % 60);
    // Il 1/1/1970 era un giovedi'.
    d->wday = (int)(((days % 7) + 7 + 4) % 7);
}

int64_t sim_minutes_from_date(int year, int month, int day, int hour, int minute) {
    return days_from_civil(year, month, day) * SIM_MINUTES_PER_DAY + hour * 60 + minute;
}

int64_t sim_minutes_from_3ds_ms(uint64_t ms) {
    // Dal 1/1/1900 al 1/1/1970: 25567 giorni.
    const int64_t offset = 25567LL * SIM_MINUTES_PER_DAY;
    return (int64_t)(ms / 60000u) - offset;
}

fd_season sim_season(const sim_date *d) {
    switch (d->month) {
    case 3: case 4: case 5: return SEASON_SPRING;
    case 6: case 7: case 8: return SEASON_SUMMER;
    case 9: case 10: case 11: return SEASON_AUTUMN;
    default: return SEASON_WINTER;
    }
}

bool sim_is_night(int hour) { return hour >= 20 || hour < 6; }

bool sim_is_fair_day(const sim_date *d) { return d->wday == 0; }

// --- Meteo -----------------------------------------------------------------------------

static uint32_t mix32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

uint32_t sim_day_seed(int year, int month, int day, uint32_t salt) {
    uint32_t key = (uint32_t)(year * 10000 + month * 100 + day);
    return mix32(key ^ mix32(salt ^ 0x50464154u));
}

#define SALT_WEATHER 0x4D455445u

sim_weather sim_weather_for(int year, int month, int day) {
    // Probabilita' in percentuale: sole, pioggia, neve, temporale, nuvoloso.
    static const uint8_t P[SEASON_COUNT][WEATHER_COUNT] = {
        {35, 30, 0, 10, 25},  // primavera
        {55, 15, 0, 15, 15},  // estate
        {25, 35, 0, 10, 30},  // autunno
        {20, 20, 35, 0, 25},  // inverno
    };
    sim_date d = {year, month, day, 0, 0, 0};
    const uint8_t *p = P[sim_season(&d)];
    unsigned roll = sim_day_seed(year, month, day, SALT_WEATHER) % 100;
    for (int w = 0; w < WEATHER_COUNT; w++) {
        if (roll < p[w]) return (sim_weather)w;
        roll -= p[w];
    }
    return WEATHER_CLOUDY;
}

const char *sim_weather_name(sim_weather w) {
    static const char *const N[WEATHER_COUNT] = {"sole", "pioggia", "neve", "temporale", "nuvoloso"};
    return w < WEATHER_COUNT ? N[w] : "?";
}

// --- Produzione ------------------------------------------------------------------------

#define BIT(t) (1u << (t))
enum { T_NORMAL = 0, T_FIGHTING = 1, T_FLYING = 2, T_ROCK = 5, T_GHOST = 7, T_FIRE = 10, T_WATER = 11,
       T_GRASS = 12, T_ELECTRIC = 13, T_PSYCHIC = 14, T_ICE = 15, T_DARK = 17 };

static uint32_t mon_types(const gamedata *gd, uint16_t species) {
    const gd_species *s = gd ? gd_species_get(gd, species) : NULL;
    return s ? BIT(s->types[0]) | BIT(s->types[1]) : 0;
}

float sim_energy_factor(float energy) {
    if (energy >= 50.0f) return 1.0f;
    if (energy <= 0.0f) return 0.25f;
    return 0.25f + 0.75f * (energy / 50.0f);
}

// Risorsa su cui valgono talenti e stagioni: quella del campo o il prodotto della ricetta.
static int place_output(const farm *f, const farmdata *fd, int place) {
    int c = f->places[place].choice;
    if (c < 0) return -1;
    return fd->places[place].kind == PLACE_LAB ? fd->recipes[c].product : c;
}

// Luogo di cui valgono statistica, tipi, talenti, mosse e strumenti: per la Serra
// quello del campo copiato.
static int skill_place(const farm *f, const farmdata *fd, int place) {
    if (place >= 0 && fd->places[place].greenhouse && f->places[place].choice >= 0)
        return fd->res[f->places[place].choice].place;
    return place;
}

float sim_mon_static(const farm *f, const farmdata *fd, const gamedata *gd, unsigned mon) {
    const farm_mon *m = &f->mons[mon];
    if (m->place < 0) return 0.0f;
    int sp = skill_place(f, fd, m->place);
    const fd_place *p = &fd->places[sp];
    float r = 1.0f;
    // Tipo: x1,5 se almeno un tipo e' favorito, nessun malus.
    if (mon_types(gd, m->species) & p->types) r *= 1.5f;
    // Natura e IV della statistica del luogo. Natura = 5 * (statistica alzata) +
    // (statistica abbassata), nell'ordine Att, Dif, Vel, AtSp, DfSp.
    if (p->stat >= PK_ATK) {
        unsigned nat = farm_mon_nature(m), up = nat / 5, down = nat % 5, st = (unsigned)(p->stat - PK_ATK);
        if (up != down) r *= up == st ? 1.1f : down == st ? 0.9f : 1.0f;
        r *= 1.0f + m->ivs[p->stat] / 310.0f;
    }
    r *= fd_talent_mult(fd, m->species, sp, place_output(f, fd, m->place));
    // Mosse da lavoro: +20% ciascuna, al massimo 2.
    unsigned moves = fd_work_moves_at(fd, m->moves, sp);
    r *= 1.0f + FD_WORK_MOVE_BONUS * (float)(moves > FD_WORK_MOVE_MAX ? FD_WORK_MOVE_MAX : moves);
    uint32_t tr = farm_traits(m->pid);
    if (tr & TRAIT_FUSSY) r *= 0.9f;
    if (tr & TRAIT_HASTY) r *= 1.1f;
    return r;
}

static float base_rate(const farm *f, const farmdata *fd, int place) {
    const farm_place *fp = &f->places[place];
    if (fp->choice < 0) return 0.0f;
    float speed = fd_level_speed(fp->level);
    if (fd->places[place].greenhouse) return fd->res[fp->choice].rate * speed * 0.5f; // Serra: meta' velocita'
    if (fd->places[place].kind == PLACE_FIELD) return fd->res[fp->choice].rate * speed;
    if (fd->places[place].kind == PLACE_LAB) return speed; // ore di lavoro all'ora
    return 0.0f;
}

// --- Stato di una chiamata ---------------------------------------------------------------
// Solo valori che restano fissi per tutta la chiamata (le assegnazioni non cambiano
// durante la simulazione): cosi' il risultato non dipende da come si divide il tempo.

#define MAX_WORKERS 8
#define NIGHT_TYPES (BIT(T_DARK) | BIT(T_GHOST) | BIT(T_PSYCHIC))

typedef struct {
    float fixed;        // sim_mon_static
    uint32_t types, traits;
    int job;            // voce del mestiere nel luogo, -1 se assente
    int reg;            // voce del registro dei mestieri (specie), -1 se assente
    bool squad;         // squadra di tipi nel suo luogo
    bool working;       // ha lavorato in questo minuto
    unsigned far_start, far_count; // coppie di amici lontani (indici in far[])
} mon_cache;

typedef struct {
    unsigned a, b;      // Pokemon nello stesso luogo
    int pair;           // indice in f->pairs, -1 se assente
} near_pair;

typedef struct {
    farm *f;
    const farmdata *fd;
    const gamedata *gd;
    mon_cache *mc;
    unsigned (*wk)[MAX_WORKERS]; // Pokemon per luogo, in ordine di posto
    unsigned *wn;
    near_pair *near;
    unsigned near_count;
    unsigned mon_count; // Pokemon all'inizio dello stato (quelli nuovi entrano dal minuto dopo)
    farm_aura_state au; // aure dei leggendari al lavoro
    town_fx tw;         // bonus delle opere del paese (cambiano solo con una donazione)
    uint64_t decor_places; // luoghi con almeno una decorazione (noia un giorno dopo)
    uint64_t lamp_places;  // luoghi con un Lampione (niente -10% notturno)
    uint64_t season_free; // luoghi che ignorano la stagione (aura di Celebi)
    bool dirty;         // assegnazioni, uova o mosse cambiate: lo stato va rifatto
    unsigned *far;      // coppie di amici con il compagno in un altro luogo (o via)
    unsigned far_count;
} sim_state;

typedef struct {
    int64_t t;
    sim_date d;
    sim_weather w;
    fd_season season;
    bool night;
    fest_kind fest;     // festa in corso, FEST_NONE se nessuna
} tctx;

static void tctx_set(tctx *c, int64_t t, bool new_day) {
    c->t = t;
    sim_date_from_minutes(t, &c->d);
    if (new_day) c->w = sim_weather_for(c->d.year, c->d.month, c->d.day);
    c->season = sim_season(&c->d);
    c->night = sim_is_night(c->d.hour);
    c->fest = festival_on(&c->d);
}

// Esiste un modo di dare a ogni Pokemon un tipo favorito diverso? (al massimo 8 Pokemon)
static bool distinct_types(const uint32_t *fav, unsigned n, unsigned k, uint32_t used) {
    if (k == n) return true;
    for (unsigned t = 0; t < 32; t++)
        if ((fav[k] >> t & 1) && !(used >> t & 1) && distinct_types(fav, n, k + 1, used | 1u << t)) return true;
    return false;
}

// Lavora davvero: in un campo o in un laboratorio, e non e' un uovo.
static bool is_worker(const farmdata *fd, const farm_mon *m) {
    return m->place >= 0 && fd->places[m->place].kind != PLACE_SERVICE && !farm_mon_is_egg(m) && !farm_mon_is_guard(m);
}

static void state_free(sim_state *S) {
    free(S->mc);
    free(S->wk);
    free(S->wn);
    free(S->near);
    free(S->far);
}

// create = true: crea le voci di mestiere e coppia che mancano (solo in sim_advance).
static bool state_init(sim_state *S, farm *f, const farmdata *fd, const gamedata *gd, bool create) {
    memset(S, 0, sizeof(*S));
    S->f = f;
    S->fd = fd;
    S->gd = gd;
    S->mon_count = f->mon_count;
    unsigned nm = f->mon_count ? f->mon_count : 1, np = f->place_count ? f->place_count : 1;
    S->mc = calloc(nm, sizeof(*S->mc));
    S->wk = calloc(np, sizeof(*S->wk));
    S->wn = calloc(np, sizeof(*S->wn));
    S->near = calloc(nm * MAX_WORKERS, sizeof(*S->near));
    if (!S->mc || !S->wk || !S->wn || !S->near) return state_free(S), false;

    // Lavoratori per luogo, in ordine di posto.
    for (unsigned slot = 0; slot < MAX_WORKERS; slot++)
        for (unsigned i = 0; i < f->mon_count; i++) {
            const farm_mon *m = &f->mons[i];
            if (is_worker(fd, m) && m->slot == slot && S->wn[m->place] < MAX_WORKERS)
                S->wk[m->place][S->wn[m->place]++] = i;
        }
    for (unsigned i = 0; i < f->mon_count; i++) {
        const farm_mon *m = &f->mons[i];
        mon_cache *c = &S->mc[i];
        c->types = mon_types(gd, m->species);
        c->traits = farm_traits(m->pid);
        c->job = -1;
        c->reg = -1;
        if (farm_mon_is_away(m)) {
            // In viaggio: esploratore, o il mestiere chiesto dalla missione di soccorso.
            const farm_trip *t = &f->trips[m->trip];
            int place = t->kind == TRIP_EXPLORE ? FARM_JOB_EXPLORER : t->job_place;
            if (place != -1) c->job = farm_job_index(f, m->pid, m->otid, place, create);
            continue;
        }
        if (!is_worker(fd, m)) continue;
        c->fixed = sim_mon_static(f, fd, gd, i);
        c->job = farm_job_index(f, m->pid, m->otid, m->place, create);
        c->reg = create ? registry_index(f, m->species) : registry_find(f, m->species);
    }
    farm_auras(f, fd, &S->au);
    town_effects(f, fd, &S->tw);
    for (unsigned p = 0; p < f->place_count && p < 64; p++) {
        if (decor_near(f, (int)p)) S->decor_places |= 1ull << p;
        if (decor_has_fx(f, fd, (int)p, DECOR_FX_LAMP)) S->lamp_places |= 1ull << p;
    }
    if (farm_aura_on(&S->au, AURA_SEASON)) {
        static const char *const KEYS[] = {"orto", "frutteto", "prato"};
        for (unsigned k = 0; k < 3; k++) {
            int p = fd_place_find(fd, KEYS[k]);
            if (p >= 0 && p < 64) S->season_free |= 1ull << p;
        }
    }
    // Squadra di tipi: almeno 3 Pokemon, ognuno con un tipo favorito diverso.
    for (unsigned p = 0; p < f->place_count; p++) {
        unsigned n = S->wn[p];
        if (n < 3) continue;
        uint32_t fav[MAX_WORKERS];
        for (unsigned k = 0; k < n; k++) fav[k] = S->mc[S->wk[p][k]].types & fd->places[p].types;
        if (distinct_types(fav, n, 0, 0))
            for (unsigned k = 0; k < n; k++) S->mc[S->wk[p][k]].squad = true;
    }
    // Coppie nello stesso luogo (create prima del ciclo: gli indici restano validi).
    for (unsigned p = 0; p < f->place_count; p++)
        for (unsigned x = 0; x < S->wn[p]; x++)
            for (unsigned y = x + 1; y < S->wn[p]; y++) {
                unsigned a = S->wk[p][x], b = S->wk[p][y];
                int k = farm_pair_index(f, &f->mons[a], &f->mons[b], create);
                S->near[S->near_count++] = (near_pair){a, b, k};
            }
    // Amici lontani: coppie di amici in cui il compagno non lavora nello stesso luogo.
    S->far = calloc(f->pair_count ? f->pair_count * 2 : 1, sizeof(unsigned));
    if (!S->far) return state_free(S), false;
    for (unsigned i = 0; i < f->mon_count; i++) {
        const farm_mon *m = &f->mons[i];
        S->mc[i].far_start = S->far_count;
        for (unsigned k = 0; k < f->pair_count; k++) {
            const farm_pair *pr = &f->pairs[k];
            if (!(pr->flags & FARM_PAIR_FRIENDS) || !farm_pair_has(pr, m)) continue;
            bool near = false;
            for (unsigned q = 0; q < S->near_count; q++)
                if (S->near[q].pair == (int)k && (S->near[q].a == i || S->near[q].b == i)) near = true;
            if (!near) S->far[S->far_count++] = k;
        }
        S->mc[i].far_count = S->far_count - S->mc[i].far_start;
    }
    return true;
}

static unsigned job_level_now(const sim_state *S, unsigned i) {
    const mon_cache *c = &S->mc[i];
    unsigned lvl = farm_job_level(c->job >= 0 ? S->f->jobs[c->job].points : 0);
    if (S->f->mons[i].buff_block && lvl < FARM_JOB_MAX) lvl++; // PokeBlocco: +1 per un'ora
    return lvl;
}

// Stagione, meteo, giorno e notte, tratti legati all'ora, Lanterna e Zuppa.
static float time_part(const sim_state *S, unsigned i, const tctx *c) {
    const farm_mon *m = &S->f->mons[i];
    const fd_place *p = &S->fd->places[m->place];
    uint32_t types = S->mc[i].types, tr = S->mc[i].traits;
    const fd_tool *tool = m->tool >= 0 ? fd_tool_for(S->fd, m->tool) : NULL;
    bool lantern = tool && tool->fx == TOOL_FX_LANTERN;
    // Aure: Groudon e Kyogre fissano il meteo all'aperto, Rayquaza toglie temporali e malus.
    bool calm = farm_aura_on(&S->au, AURA_CALM);
    sim_weather w = c->w;
    if (p->outdoor && S->au.weather >= 0) w = (sim_weather)S->au.weather;
    if (calm && w == WEATHER_STORM) w = WEATHER_CLOUDY;
    bool night = c->night || (m->place < 64 && (S->au.night_places >> m->place & 1)) ||
                 festival_night(S->fd, c->fest, m->place); // Notte delle lanterne: la Grotta resta al buio
    float r = festival_prod_mult(S->fd, c->fest, m->place, place_output(S->f, S->fd, m->place));
    if (p->kind == PLACE_FIELD && !p->greenhouse && !(m->place < 64 && (S->season_free >> m->place & 1)))
        r *= fd_season_mult(S->fd, c->season, m->place, place_output(S->f, S->fd, m->place));
    if (p->outdoor) {
        switch (w) {
        case WEATHER_SUN:
            if (types & (BIT(T_FIRE) | BIT(T_GRASS))) r *= 1.2f;
            if (m->place < FD_MAX_PLACES) r *= S->tw.sun[m->place]; // Acquedotto
            break;
        case WEATHER_RAIN:
            if (types & BIT(T_WATER)) r *= 1.3f;
            else if ((types & BIT(T_FIRE)) && !calm) r *= 0.8f;
            break;
        case WEATHER_SNOW:
            if (types & BIT(T_ICE)) r *= 1.3f;
            break;
        case WEATHER_STORM:
            if (types & BIT(T_ELECTRIC)) r *= 1.3f;
            if (p->kind == PLACE_FIELD) r *= 0.9f;
            break;
        default: break;
        }
    } else if (w == WEATHER_STORM && !strcmp(p->key, "eolico")) {
        r *= 1.3f; // il Parco eolico e' al chiuso, ma il vento del temporale aiuta
    }
    if (tr & TRAIT_RAIN) r *= w == WEATHER_RAIN ? 1.15f : (w == WEATHER_SUN && !calm) ? 0.95f : 1.0f;
    if (night) {
        if (types & NIGHT_TYPES) r *= 1.25f;
        else if (!lantern && !(m->place < 64 && (S->lamp_places >> m->place & 1))) r *= 0.9f;
        r *= p->night_mult;
    } else {
        r *= lantern && p->day_mult < 1.0f ? 1.0f : p->day_mult;
    }
    int h = c->d.hour;
    if ((tr & TRAIT_EARLY) && h >= 6 && h < 10) r *= 1.2f;
    if ((tr & TRAIT_NIGHT_OWL) && (h >= 22 || h < 2)) r *= 1.2f;
    if (m->buff_soup && (types & NIGHT_TYPES)) r *= 1.1f;
    return r;
}

static float tool_part(const sim_state *S, unsigned i, const tctx *c) {
    const farm_mon *m = &S->f->mons[i];
    const fd_tool *t = m->tool >= 0 ? fd_tool_for(S->fd, m->tool) : NULL;
    if (!t) return 1.0f;
    if (t->fx == TOOL_FX_WINTER)
        return c->season == SEASON_WINTER && S->fd->places[m->place].outdoor ? 1.25f : t->prod;
    return (t->places >> skill_place(S->f, S->fd, m->place) & 1) ? t->prod : 1.0f;
}

// Lavoro di squadra (con tetto), coppie di amici, capo squadra e veterani.
static float company_part(const sim_state *S, unsigned i, const tctx *c) {
    const farm *f = S->f;
    const farm_mon *m = &f->mons[i];
    int p = m->place;
    unsigned n = S->wn[p];
    float team = S->mc[i].squad ? 0.10f : 0.0f, friends = 0.0f;
    for (unsigned q = 0; q < S->near_count; q++) {
        const near_pair *np = &S->near[q];
        if ((np->a != i && np->b != i) || np->pair < 0) continue;
        uint8_t fl = f->pairs[np->pair].flags;
        if (fl & FARM_PAIR_CLOSE) team += 0.10f;
        if (fl & FARM_PAIR_FRIENDS) friends += 0.10f;
    }
    // Amici lontani: dopo 3 giorni senza vedersi -5%, per altri 3 giorni.
    for (unsigned k = 0; k < S->mc[i].far_count; k++) {
        const farm_pair *pr = &f->pairs[S->far[S->mc[i].far_start + k]];
        int64_t apart = c->t - pr->last_together;
        if (apart > 3 * SIM_MINUTES_PER_DAY && apart <= 6 * SIM_MINUTES_PER_DAY) friends -= 0.05f;
    }
    // Capo squadra: il mestiere piu' alto nel luogo (a parita', il primo posto) da' +2% per livello.
    unsigned leader = S->wk[p][0], best = 0, vet_share = 0;
    for (unsigned k = 0; k < n; k++) {
        unsigned w = S->wk[p][k], lvl = job_level_now(S, w);
        if (lvl > best) best = lvl, leader = w;
        if (w != i && farm_mon_is_veteran(&f->mons[w]) && lvl > vet_share) vet_share = lvl;
    }
    if (n > 1 && leader != i) team += 0.02f * (float)best;
    float cap = 0.30f;
    if (S->mc[i].traits & TRAIT_SOCIAL) team *= 2.0f, cap *= 2.0f;
    if (team > cap) team = cap;
    float r = (1.0f + team) * (1.0f + friends);
    // Veterani: +5% a loro, e meta' del loro bonus di mestiere a chi non lo e'.
    if (farm_mon_is_veteran(m)) r *= 1.05f;
    else if (vet_share) r *= 1.0f + 0.025f * (float)vet_share;
    if (n == 1 && (S->mc[i].traits & TRAIT_LONER)) r *= 1.15f;
    return r;
}

// Resa all'ora del Pokemon `i` nel minuto descritto da `c`.
static float worker_rate(const sim_state *S, unsigned i, const tctx *c) {
    const farm_mon *m = &S->f->mons[i];
    float r = base_rate(S->f, S->fd, m->place) * S->mc[i].fixed;
    r *= 0.5f + m->level / 100.0f;
    r *= 1.0f + 0.05f * (float)job_level_now(S, i);
    r *= sim_energy_factor(m->energy);
    r *= time_part(S, i, c) * tool_part(S, i, c) * company_part(S, i, c);
    r *= 1.0f - farm_mon_boredom_ex(m, c->t, m->place < 64 && (S->decor_places >> m->place & 1)) / 100.0f;
    if (farm_mon_is_cold(m, c->t)) r *= 0.5f;
    if (m->place < FD_MAX_PLACES) r *= S->au.place_mult[m->place] * S->tw.prod[m->place];
    r *= build_boost(S->f, S->fd, m->place, c->t); // Concime e Batteria
    if (m->place < 64 && (S->au.local_boost >> m->place & 1)) r *= AURA_LOCAL_BONUS;
    r *= legacy_seed_mult(S->f); // Semi d'oro
    return r;
}

float sim_mon_rate(const farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int64_t minute) {
    if (mon >= f->mon_count || !is_worker(fd, &f->mons[mon])) return 0.0f;
    sim_state S;
    if (!state_init(&S, (farm *)f, fd, gd, false)) return 0.0f;
    tctx c;
    tctx_set(&c, minute, true);
    float r = worker_rate(&S, mon, &c);
    state_free(&S);
    return r;
}

// --- Avanzamento -----------------------------------------------------------------------

#ifndef DRAIN_PER_MIN
#define DRAIN_PER_MIN (4.0f / 60.0f)
#endif
#define REST_PER_MIN (10.0f / 60.0f)
#define EXP_PER_HOUR_PER_LEVEL 8u
#define SALT_COLD 0x434F4C44u

static bool makes_pokemon(const farmdata *fd, const fd_recipe *r) { return fd->res[r->product].cat == RES_POKEMON; }

// --- Qualita' ---------------------------------------------------------------------------
#define SALT_STARS 0x53544152u

// Probabilita' di un'unita' a 2 e a 3 stelle per il lavoratore: 6% per livello di
// mestiere per il 2, 4% per ogni livello sopra il 5 per il 3; +5% a entrambe con la
// natura che alza la statistica del luogo.
static void star_chances(const sim_state *S, unsigned i, float *p2, float *p3) {
    const farm_mon *m = &S->f->mons[i];
    unsigned lvl = job_level_now(S, i);
    float two = 0.06f * (float)lvl, three = lvl > 5 ? 0.04f * (float)(lvl - 5) : 0.0f;
    const fd_place *p = &S->fd->places[skill_place(S->f, S->fd, m->place)];
    if (p->stat >= PK_ATK) {
        unsigned nat = farm_mon_nature(m), up = nat / 5, down = nat % 5;
        if (up != down && up == (unsigned)(p->stat - PK_ATK)) two += 0.05f, three += 0.05f;
    }
    if (farm_perk(S->f, PERK_STARS)) two += LEGACY_STARS_BONUS; // miglioria "Tocco d'artista"
    *p2 = two;
    *p3 = three;
}

// Numero deterministico in [0, 1) per l'unita' k prodotta nel luogo al minuto t.
static float star_roll(const tctx *c, int64_t t, unsigned place, unsigned k) {
    uint32_t h = sim_day_seed(c->d.year, c->d.month, c->d.day, SALT_STARS ^ (uint32_t)t * 2654435761u ^ (place << 20) ^ k);
    return (float)(h % 10000u) / 10000.0f;
}

// Moltiplicatore delle risorse rare del lavoratore: Fortunato e strumenti (Canna, Ball).
static float rare_mult(const sim_state *S, unsigned i) {
    const farm_mon *m = &S->f->mons[i];
    float r = (S->mc[i].traits & TRAIT_LUCKY) ? 1.5f : 1.0f;
    const fd_tool *t = m->tool >= 0 ? fd_tool_for(S->fd, m->tool) : NULL;
    if (t && (t->places >> skill_place(S->f, S->fd, m->place) & 1)) r *= t->rare;
    return r;
}

// Risorsa rara del campo scelta con il numero `roll` in [0, 1), secondo i pesi di rare.tsv.
static int rare_pick(const fd_place *pd, float roll) {
    unsigned tot = 0;
    for (unsigned k = 0; k < pd->rare_n; k++) tot += pd->rare_w[k];
    unsigned x = (unsigned)(roll * (float)tot);
    for (unsigned k = 0; k < pd->rare_n; k++) {
        if (x < pd->rare_w[k]) return pd->rare[k];
        x -= pd->rare_w[k];
    }
    return pd->rare_n ? pd->rare[pd->rare_n - 1] : -1;
}

static unsigned field_stars(float roll, float p2, float p3) { return roll < p3 ? 3 : roll < p3 + p2 ? 2 : 1; }

static bool lab_try_start(farm *f, const farmdata *fd, int place) {
    farm_place *fp = &f->places[place];
    if (fp->batch || fp->choice < 0) return fp->batch;
    const fd_recipe *r = &fd->recipes[fp->choice];
    if (makes_pokemon(fd, r)) {
        if (!fd->rom || !fd->fossil_count) return false; // Laboratorio fossili chiuso senza ROM
    } else if (farm_stock_total(&fp->deposit) + r->qty > farm_capacity(f, fd, place)) {
        return false;
    }
    if (!legacy_charm_allowed(f, fd, r->product)) return false; // Amuleto: uno solo, dopo la Rifondazione
    for (unsigned i = 0; i < r->n_in; i++)
        if (farm_stock_count(&f->stock, r->in[i].res) < r->in[i].qty) return false;
    // Il prodotto parte dalla media delle stelle degli ingredienti, arrotondata per difetto.
    uint32_t stars = 0, units = 0;
    for (unsigned i = 0; i < r->n_in; i++) {
        uint32_t sum, qty = r->in[i].qty;
        if (farm_perk(f, PERK_INGREDIENTS)) {
            // Miglioria "Mani attente": ogni unita' ha il 10% di essere risparmiata. Il numero
            // dipende dalle unita' del prodotto gia' fatte: in media si risparmia il 10% esatto.
            uint32_t made = r->product < FARM_STATS_RES ? (uint32_t)f->stats.produced[r->product] : 0u;
            uint32_t h = (made + 1u) * 2654435761u ^ (uint32_t)place * 40503u ^ i * 97u;
            uint32_t save = qty * LEGACY_INGREDIENT_SAVE / 100u;
            if ((h >> 8) % 100u < qty * LEGACY_INGREDIENT_SAVE % 100u) save++;
            qty -= save < qty ? save : qty - 1u;
        }
        farm_stock_take_ex(&f->stock, r->in[i].res, qty, &sum);
        stars += sum;
        units += qty;
    }
    almanac_note_recipe(f, fp->choice); // Almanacco: ricetta usata
    fp->batch_stars = (uint8_t)(units ? stars / units : 1);
    if (fp->batch_stars < 1) fp->batch_stars = 1;
    fp->batch = true;
    fp->progress = 0;
    return true;
}

// A mezzanotte: piccola probabilita' di raffreddore, al massimo uno a settimana.
static void health_roll(farm *f, const farmdata *fd, const mon_cache *mc, float health, const tctx *c,
                        sim_report *rep) {
    int glacier = fd_place_find(fd, "ghiacciaio");
    for (unsigned i = 0; i < f->mon_count; i++) {
        farm_mon *m = &f->mons[i];
        if (m->origin == MON_LOAN || farm_mon_is_egg(m) || farm_mon_is_cold(m, c->t)) continue;
        if (m->last_cold && c->t - m->last_cold < 7 * SIM_MINUTES_PER_DAY) continue;
        unsigned chance = 15; // per mille
        if (c->w == WEATHER_RAIN || c->w == WEATHER_SNOW) chance += 10;
        if (glacier >= 0 && m->place == glacier) chance += 10;
        if (mc[i].traits & (TRAIT_TIRELESS | TRAIT_BRAVE)) chance /= 2;
        if (health < 1.0f) chance = (unsigned)((float)chance * health); // Ambulatorio
        if (sim_day_seed(c->d.year, c->d.month, c->d.day, SALT_COLD ^ m->pid ^ m->otid) % 1000 < chance) {
            m->cold_until = c->t + 3 * SIM_MINUTES_PER_DAY;
            m->last_cold = c->t;
            rep->colds++;
        }
    }
}

// Due Pokemon che hanno lavorato insieme in questo minuto: affiatati dopo 48 ore,
// amici dopo 7 giorni, se hanno ancora posto per un compagno.
static void pairs_update(sim_state *S, const tctx *c) {
    farm *f = S->f;
    for (unsigned q = 0; q < S->near_count; q++) {
        const near_pair *np = &S->near[q];
        if (np->pair < 0 || !S->mc[np->a].working || !S->mc[np->b].working) continue;
        farm_pair *pr = &f->pairs[np->pair];
        pr->minutes++;
        pr->last_together = c->t;
        const farm_mon *a = &f->mons[np->a], *b = &f->mons[np->b];
        if (pr->minutes == FARM_PAIR_CLOSE_MIN && farm_pair_count(f, a, FARM_PAIR_CLOSE) < FARM_CLOSE_MAX &&
            farm_pair_count(f, b, FARM_PAIR_CLOSE) < FARM_CLOSE_MAX)
            pr->flags |= FARM_PAIR_CLOSE;
        if (pr->minutes == FARM_PAIR_FRIENDS_MIN && farm_pair_count(f, a, FARM_PAIR_FRIENDS) < FARM_FRIENDS_MAX &&
            farm_pair_count(f, b, FARM_PAIR_FRIENDS) < FARM_FRIENDS_MAX)
            pr->flags |= FARM_PAIR_FRIENDS;
    }
}

// true se ha imparato mosse nuove (la resa delle mosse da lavoro puo' cambiare).
// place_level: livello del luogo (in missione di soccorso vale AWAY_RESCUE_EXP_LEVEL).
static bool gain_exp(const farmdata *fd, const gamedata *gd, farm_mon *m, unsigned place_level, sim_report *rep) {
    if (m->origin == MON_LOAN || ++m->exp_min < 60) return false;
    m->exp_min = 0;
    const gd_species *sp = gd ? gd_species_get(gd, m->species) : NULL;
    uint32_t max = sp ? gd_exp_for_level(sp->growth, 100) : UINT32_MAX;
    uint32_t add = EXP_PER_HOUR_PER_LEVEL * place_level;
    m->exp = m->exp > max - add ? max : m->exp + add;
    if (!sp) return false;
    uint8_t lvl = gd_level_from_exp(sp->growth, m->exp);
    if (lvl <= m->level) return false;
    unsigned from = m->level;
    m->level = lvl;
    rep->levelups++;
    // I Pokemon interni imparano subito le mosse (negli slot liberi); quelli della
    // banca le imparano al rientro, con pke_add_exp.
    unsigned learned = nursery_learn(m, fd, from, NULL);
    rep->moves_learned += learned;
    return learned > 0;
}

// Scuola: l'allievo (posto dispari) impara dal maestro (posto pari della stessa coppia)
// il mestiere scelto, 3 volte piu' in fretta, finche' non lo raggiunge.
static void school_minute(sim_state *S, unsigned i, unsigned job_pts) {
    farm *f = S->f;
    const farm_mon *m = &f->mons[i];
    unsigned pair = m->slot / 2u;
    if (pair >= FD_MAX_LEVEL) return;
    int place = f->sv.school_place[pair];
    int master = farm_slot_mon(f, m->place, m->slot - 1u);
    if (place < 0 || master < 0 || farm_mon_is_egg(&f->mons[master])) return;
    const farm_mon *x = &f->mons[master];
    uint32_t top = farm_job_points(f, x->pid, x->otid, place);
    if (farm_job_level(top) < SERVICES_SCHOOL_MASTER) return;
    int j = farm_job_index(f, m->pid, m->otid, place, true);
    if (j < 0 || f->jobs[j].points >= top) return;
    uint32_t add = job_pts * SERVICES_SCHOOL_MULT;
    f->jobs[j].points = f->jobs[j].points + add > top ? top : f->jobs[j].points + add;
}

// Energia persa in un minuto di lavoro (o di viaggio).
static float mon_drain(const sim_state *S, unsigned i, const tctx *c) {
    const farm_mon *m = &S->f->mons[i];
    const mon_cache *mc = &S->mc[i];
    const fd_tool *tool = m->tool >= 0 ? fd_tool_for(S->fd, m->tool) : NULL;
    float drain = DRAIN_PER_MIN;
    if (mc->traits & TRAIT_TIRELESS) drain *= 0.75f;
    if (mc->traits & TRAIT_GLUTTON) drain *= 1.1f;
    if (tool) drain *= tool->drain;
    if (farm_aura_on(&S->au, AURA_STAMINA)) drain *= AURA_STAMINA_MULT;
    if (farm_perk(S->f, PERK_ENERGY)) drain *= LEGACY_ENERGY_MULT; // miglioria "Pause ben fatte"
    if (m->buff_icecream && c->season == SEASON_SUMMER) drain = 0.0f;
    return drain;
}

static void mon_minute(sim_state *S, unsigned i, const tctx *c, sim_report *rep) {
    farm *f = S->f;
    farm_mon *m = &f->mons[i];
    const mon_cache *mc = &S->mc[i];
    if (farm_mon_is_egg(m)) {
        if (nursery_egg_minute(f, S->fd, S->gd, i, rep)) {
            S->dirty = true;
            if (!farm_mon_is_egg(&f->mons[i])) { // schiuso: registro degli eventi
                farm_event e = {.t = c->t, .kind = EV_HATCH, .place = -1, .res = -1, .species = f->mons[i].species};
                events_add(f, &e);
            }
        }
        return;
    }
    // Gli effetti del cibo durano ore vere.
    if (m->buff_soup) m->buff_soup--;
    if (m->buff_icecream) m->buff_icecream--;
    if (m->buff_block) m->buff_block--;
    const fd_tool *tool = m->tool >= 0 ? fd_tool_for(S->fd, m->tool) : NULL;
    float drain = mon_drain(S, i, c);
    unsigned job_pts = (mc->traits & TRAIT_STUDIOUS) ? 13 : FARM_JOB_POINTS_PER_MIN;
    if (farm_mon_is_away(m)) {
        // In viaggio: fatica e mestiere; in missione di soccorso anche EXP.
        m->energy -= drain;
        if (m->energy < 0.0f) m->energy = 0.0f;
        if (mc->job >= 0) f->jobs[mc->job].points += job_pts;
        if (f->trips[m->trip].kind == TRIP_RESCUE && gain_exp(S->fd, S->gd, m, AWAY_RESCUE_EXP_LEVEL, rep))
            S->dirty = true;
        return;
    }
    if (!mc->working) {
        float rest = REST_PER_MIN;
        farm_service_kind sk = m->place >= 0 ? farm_service_of(S->fd, m->place) : SERVICE_NONE;
        if (sk == SERVICE_SPA && services_spa_paid(f, S->fd, farm_aura_on(&S->au, AURA_SPA), c->t)) {
            rest *= SERVICES_SPA_REST;
        } else if (sk == SERVICE_GYM) {
            // Palestra: niente riposo e niente fatica, EXP x3 se il posto ha mangiato.
            if (services_gym_fed(f, S->fd, m->slot, c->t, NULL) &&
                gain_exp(S->fd, S->gd, m, SERVICES_GYM_EXP * f->places[m->place].level, rep))
                S->dirty = true;
            return;
        } else if (sk == SERVICE_SCHOOL && (m->slot & 1)) {
            school_minute(S, i, job_pts);
        }
        m->energy += rest;
        if (m->energy > FARM_ENERGY_MAX) m->energy = FARM_ENERGY_MAX;
        return;
    }
    m->energy -= drain;
    if (m->energy < 0.0f) m->energy = 0.0f;
    m->work_min++;
    if (mc->job >= 0 && !farm_mon_is_cold(m, c->t)) f->jobs[mc->job].points += job_pts;
    stats_work(f, m->place, c->t);
    registry_work(f, mc->reg, job_level_now(S, i), m->place);
    if (gain_exp(S->fd, S->gd, m, f->places[m->place].level, rep)) S->dirty = true;
    // +1 ogni 2 ore: 20 unita' al minuto, di piu' con Sciarpa colorata e Chic Ball (x2 con Ho-Oh).
    float fm = (tool ? tool->friend : 1.0f) * (farm_aura_on(&S->au, AURA_FRIENDS) ? 2.0f : 1.0f);
    m->friend_acc += (uint16_t)(20.0f * fm + 0.5f);
    if (m->friend_acc >= FARM_FRIEND_UNIT) {
        m->friend_acc -= FARM_FRIEND_UNIT;
        if (m->friendship < FARM_FRIENDSHIP_MAX) m->friendship++;
    }
    if (tool && --m->tool_min == 0) m->tool = -1; // strumento consumato
    // Umore: il luogo cambia dopo un turno (60 minuti) di lavoro altrove.
    if (m->mood_place < 0) {
        m->mood_place = m->place;
        m->mood_since = c->t;
    } else if (m->place == m->mood_place) {
        m->mood_other = -1;
        m->mood_other_min = 0;
    } else {
        if (m->mood_other != m->place) m->mood_other = m->place, m->mood_other_min = 0;
        if (++m->mood_other_min >= 60) {
            m->mood_place = m->place;
            m->mood_since = c->t;
            m->mood_other = -1;
            m->mood_other_min = 0;
        }
    }
}

void sim_advance(farm *f, const farmdata *fd, const gamedata *gd, int64_t now, sim_report *report) {
    sim_report dummy;
    sim_report *rep = report ? report : &dummy;
    memset(rep, 0, sizeof(*rep));
    if (now < f->last_seen) {
        // Orologio indietro: si aspetta che torni oltre l'ultimo minuto visto.
        rep->clock_back = true;
        return;
    }
    // Modalita' vacanza: il tempo e' fermo fino alla fine, poi riparte da li'.
    if (!vacation_resolve(f, now)) {
        rep->vacation = true;
        return;
    }
    if (now < f->last_seen) return; // fine anticipata con l'orologio indietro: si aspetta
    const int64_t max = (int64_t)legacy_offline_days(f) * SIM_MINUTES_PER_DAY; // 1 con "Senza recupero"
    if (now - f->last_seen > max) {
        rep->lost = now - f->last_seen - max;
        f->last_seen = now - max;
    }
    if (now == f->last_seen) return;

    sim_state S;
    if (!state_init(&S, f, fd, gd, true)) return;
    tctx c;
    bool first = true;
    for (int64_t t = f->last_seen + 1; t <= now; t++) {
        tctx_set(&c, t, first || (t % SIM_MINUTES_PER_DAY) == 0);
        if (c.d.hour == 0 && c.d.minute == 0) health_roll(f, fd, S.mc, S.tw.health, &c, rep);
        first = false;
        // Piani di turno: all'ora piena si applicano quelli di quell'ora, in ordine.
        if (c.d.minute == 0) {
            bool changed = false;
            for (unsigned k = 0; k < FARM_PLANS; k++)
                if (f->plans[k].used && f->plans[k].hour == c.d.hour) {
                    rep->plan_missing += farm_plan_apply(f, fd, k);
                    rep->plans_applied++;
                    changed = true;
                }
            if (changed) {
                state_free(&S);
                if (!state_init(&S, f, fd, gd, true)) {
                    f->last_seen = t - 1;
                    return;
                }
            }
        }

        for (unsigned i = 0; i < S.mon_count; i++) S.mc[i].working = false;
        for (unsigned p = 0; p < f->place_count; p++) {
            farm_place *fp = &f->places[p];
            const fd_place *pd = &fd->places[p];
            if (!fp->owned || fp->choice < 0 || pd->kind == PLACE_SERVICE || !S.wn[p]) continue;
            unsigned cap = farm_capacity(f, fd, (int)p);
            if (pd->kind == PLACE_FIELD && farm_stock_total(&fp->deposit) >= cap) continue;
            if (pd->kind == PLACE_LAB && (fp->broken || !lab_try_start(f, fd, (int)p))) continue; // guasto: fermo

            // Valore (prezzi base) di un'ora di lavoro a resa 1, per il Pokemon del mese.
            float unit_value;
            if (pd->kind == PLACE_FIELD) {
                unit_value = (float)fd->res[fp->choice].price;
            } else {
                const fd_recipe *rr = &fd->recipes[fp->choice];
                unit_value = (float)fd->res[rr->product].price * (float)rr->qty / rr->hours;
            }
            float sum = 0.0f, sum2 = 0.0f, sum3 = 0.0f, sumr = 0.0f;
            for (unsigned k = 0; k < S.wn[p]; k++) {
                unsigned i = S.wk[p][k];
                float w = worker_rate(&S, i, &c), p2, p3;
                f->mons[i].month_value += w / 60.0f * unit_value;
                star_chances(&S, i, &p2, &p3);
                sum += w;
                sum2 += w * p2;
                sum3 += w * p3;
                sumr += w * rare_mult(&S, i);
                S.mc[i].working = true;
            }
            // Probabilita' del luogo: media dei lavoratori pesata sulla loro resa.
            float q2 = sum > 0.0f ? sum2 / sum : 0.0f, q3 = sum > 0.0f ? sum3 / sum : 0.0f;
            // Risorse rare (campi dal livello 4): Esca, Semi rari e aura di Lugia le moltiplicano.
            float qr = build_rare_base(f, fd, (int)p);
            if (qr > 0.0f && sum > 0.0f) {
                qr *= sumr / sum * build_rare_boost(f, fd, (int)p, t);
                if (p < 64 && (S.au.rare_places >> p & 1)) qr *= 2.0f;
                if (farm_perk(f, PERK_RARE)) qr *= LEGACY_RARE_MULT;
            }
            unsigned unit = 0;
            if (pd->kind == PLACE_FIELD) {
                fp->acc += sum / 60.0f;
                while (fp->acc >= 1.0f) {
                    fp->acc -= 1.0f;
                    unsigned k = unit++;
                    unsigned st = field_stars(star_roll(&c, t, p, k), q2, q3);
                    farm_stock_add(&fp->deposit, fp->choice, st, 1);
                    stats_produced(f, fd, fp->choice, 1, t);
                    if (st > 1) rep->stars[st - 2]++;
                    if (fp->choice < 128) rep->produced[fp->choice]++;
                    if (qr > 0.0f && star_roll(&c, t, p, k | 0x10000u) < qr) {
                        int rr = rare_pick(pd, star_roll(&c, t, p, k | 0x20000u));
                        if (rr >= 0) {
                            farm_stock_add(&fp->deposit, rr, st, 1);
                            stats_produced(f, fd, rr, 1, t);
                            if (rr < 128) rep->produced[rr]++;
                            rep->rares++;
                        }
                    }
                    if (farm_stock_total(&fp->deposit) >= cap) {
                        fp->acc = 0.0f; // deposito pieno: la produzione si ferma
                        if (p < 64) rep->full_places |= 1ull << p;
                        break;
                    }
                }
            } else {
                const fd_recipe *r = &fd->recipes[fp->choice];
                fp->progress += sum / 60.0f * (farm_perk(f, PERK_LAB_SPEED) ? LEGACY_LAB_SPEED : 1.0f);
                if (makes_pokemon(fd, r)) {
                    // Fossile rianimato: serve un letto libero, altrimenti la partita aspetta.
                    if (fp->progress < r->hours) continue;
                    fp->progress = r->hours;
                    uint32_t seed = sim_day_seed(c.d.year, c.d.month, c.d.day, 0x464F5353u ^ (uint32_t)t ^ p);
                    if (nursery_fossil(f, fd, gd, seed) < 0) continue;
                    rep->fossils++;
                    rep->batches++;
                    fp->batch = false;
                    fp->progress = 0.0f;
                    lab_queue_next(f, fd, (int)p);
                    S.dirty = true;
                } else if (fp->progress >= r->hours) {
                    // Puo' salire di una stella con la probabilita' del 2 stelle nei campi.
                    unsigned st = fp->batch_stars ? fp->batch_stars : 1;
                    if (st < 3 && star_roll(&c, t, p, 0) < q2) st++;
                    if (legacy_is_charm(fd, r->product)) f->legacy.charm = true; // l'Amuleto non va in deposito
                    else farm_stock_add(&fp->deposit, r->product, st, r->qty);
                    stats_produced(f, fd, r->product, r->qty, t);
                    if (st > 1) rep->stars[st - 2] += r->qty;
                    fp->batch_stars = 0;
                    if (r->product < 128) rep->produced[r->product] += r->qty;
                    rep->batches++;
                    fp->batch = false;
                    fp->progress = 0.0f;
                    if (farm_stock_total(&fp->deposit) + r->qty > cap && p < 64) rep->full_places |= 1ull << p;
                    // Coda: la prossima ricetta (talenti e resa cambiano con il prodotto).
                    if (fp->queue[0] >= 0) {
                        lab_queue_next(f, fd, (int)p);
                        S.dirty = true;
                    }
                }
            }
        }
        pairs_update(&S, &c);
        for (unsigned i = 0; i < S.mon_count; i++) mon_minute(&S, i, &c, rep);
        if (nursery_daycare_minute(f, fd, gd, t, rep)) S.dirty = true;
        if (away_minute(f, fd, gd, t, rep)) S.dirty = true;
        orders_minute(f, fd, gd, t, rep);
        trade_minute(f, fd, gd, t, rep);
        town_minute(f, fd, t, rep);
        services_minute(f, fd, t, rep);
        incident_minute(f, fd, gd, &S.au, t, rep);
        stats_minute(f, fd, t, rep);
        story_minute(f, fd, gd, t, rep);
        events_minute(f, t);
        rep->simulated++;
        if (S.dirty) {
            state_free(&S);
            if (!state_init(&S, f, fd, gd, true)) {
                f->last_seen = t;
                return;
            }
        }
    }
    f->last_seen = now;
    state_free(&S);
    stats_add_report(f, rep);
}

// --- Previsione (fase 11, blocco 4) -------------------------------------------------------
// Stessa resa di sim_advance (worker_rate) con l'energia che cala come in mon_minute, ma
// senza toccare la partita: l'energia dei lavoratori si tiene a parte e si mette nella
// partita solo per la durata di worker_rate, poi si rimette com'era.
// Passi di 1 minuto per la prima ora, poi di FORECAST_STEP: l'evento si colloca dentro il
// passo in proporzione, cosi' l'errore resta di pochi minuti anche oltre l'ora.

#define FORECAST_STEP 10u

void sim_place_forecast(const farm *f, const farmdata *fd, const gamedata *gd, int place, int64_t minute,
                        unsigned horizon, sim_forecast *out) {
    memset(out, 0, sizeof(*out));
    out->next_min = out->full_min = out->queue_min = -1;
    if (place < 0 || (unsigned)place >= f->place_count) return;
    const farm_place *fp = &f->places[place];
    const fd_place *pd = &fd->places[place];
    if (!fp->owned || pd->kind == PLACE_SERVICE) return;
    farm *mf = (farm *)f; // solo per l'energia, rimessa subito com'era
    sim_state S;
    if (!state_init(&S, mf, fd, gd, false)) return;
    unsigned n = S.wn[place];
    out->workers = (uint8_t)n;
    float e[MAX_WORKERS];
    for (unsigned k = 0; k < n; k++) {
        e[k] = f->mons[S.wk[place][k]].energy;
        if (e[k] < 50.0f) out->tired++;
    }
    if (!n || fp->choice < 0) {
        state_free(&S);
        return;
    }
    float lab_mult = pd->kind == PLACE_LAB && farm_perk(f, PERK_LAB_SPEED) ? LEGACY_LAB_SPEED : 1.0f;
    // Laboratorio: ore di lavoro della partita in corso e di quelle in coda.
    float hours[1 + FARM_LAB_QUEUE];
    unsigned nb = 0, b = 0;
    if (pd->kind == PLACE_LAB) {
        hours[nb++] = fd->recipes[fp->choice].hours;
        for (unsigned q = 0; q < FARM_LAB_QUEUE && fp->queue[q] >= 0; q++) hours[nb++] = fd->recipes[fp->queue[q]].hours;
    }
    uint32_t cap = farm_capacity(f, fd, place), stored = farm_stock_total(&fp->deposit);
    float acc = fp->acc, prog = fp->batch ? fp->progress : 0.0f;
    tctx c;
    unsigned el = 0;
    while (el < horizon) {
        unsigned step = el < 60 ? 1u : FORECAST_STEP;
        tctx_set(&c, minute + el + 1, true);
        float sum = 0.0f;
        for (unsigned k = 0; k < n; k++) {
            unsigned i = S.wk[place][k];
            float keep = mf->mons[i].energy;
            mf->mons[i].energy = e[k];
            sum += worker_rate(&S, i, &c);
            e[k] -= mon_drain(&S, i, &c) * (float)step;
            if (e[k] < 0.0f) e[k] = 0.0f;
            mf->mons[i].energy = keep;
        }
        float gain = sum / 60.0f * (float)step * lab_mult;
        if (el == 0) out->rate = sum * lab_mult;
        if (gain <= 0.0f) {
            el += step;
            continue;
        }
        if (pd->kind == PLACE_FIELD) {
            float before = acc;
            acc += gain;
            if (acc >= 1.0f) {
                if (out->next_min < 0) out->next_min = (int32_t)(el + ceilf((1.0f - before) / gain * (float)step));
                unsigned units = (unsigned)acc;
                acc -= (float)units;
                if (stored + units >= cap) {
                    // Minuto in cui si fa l'ultima unita' che riempie il deposito.
                    float need = (float)(cap - stored) - before;
                    out->full_min = (int32_t)(el + ceilf(need / gain * (float)step));
                    break;
                }
                stored += units;
            }
        } else {
            float before = prog;
            prog += gain;
            if (prog >= hours[b]) {
                int32_t at = (int32_t)(el + ceilf((hours[b] - before) / gain * (float)step));
                if (b == 0) out->next_min = at;
                prog -= hours[b];
                if (++b >= nb) {
                    if (nb > 1) out->queue_min = at;
                    break;
                }
            }
        }
        el += step;
    }
    if (out->next_min == 0) out->next_min = 1;
    state_free(&S);
}
