#include "sim.h"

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

float sim_mon_static(const farm *f, const farmdata *fd, const gamedata *gd, unsigned mon) {
    const farm_mon *m = &f->mons[mon];
    if (m->place < 0) return 0.0f;
    const fd_place *p = &fd->places[m->place];
    float r = 1.0f;
    // Tipo: x1,5 se almeno un tipo e' favorito, nessun malus.
    if (mon_types(gd, m->species) & p->types) r *= 1.5f;
    // Livello.
    r *= 0.5f + m->level / 100.0f;
    // Natura e IV della statistica del luogo. Natura = 5 * (statistica alzata) +
    // (statistica abbassata), nell'ordine Att, Dif, Vel, AtSp, DfSp.
    if (p->stat >= PK_ATK) {
        unsigned nat = farm_mon_nature(m), up = nat / 5, down = nat % 5, st = (unsigned)(p->stat - PK_ATK);
        if (up != down) r *= up == st ? 1.1f : down == st ? 0.9f : 1.0f;
        r *= 1.0f + m->ivs[p->stat] / 310.0f;
    }
    r *= fd_talent_mult(fd, m->species, m->place, place_output(f, fd, m->place));
    return r;
}

// Parte che cambia con l'ora: stagione, meteo, giorno e notte.
static float time_mult(const farmdata *fd, int place, int output, uint32_t types, const sim_date *d,
                       sim_weather w) {
    const fd_place *p = &fd->places[place];
    float r = 1.0f;
    if (p->kind == PLACE_FIELD) r *= fd_season_mult(fd, sim_season(d), place, output);
    if (p->outdoor) {
        switch (w) {
        case WEATHER_SUN:
            if (types & (BIT(T_FIRE) | BIT(T_GRASS))) r *= 1.2f;
            break;
        case WEATHER_RAIN:
            if (types & BIT(T_WATER)) r *= 1.3f;
            else if (types & BIT(T_FIRE)) r *= 0.8f;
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
    bool night = sim_is_night(d->hour);
    if (night) r *= types & (BIT(T_DARK) | BIT(T_GHOST) | BIT(T_PSYCHIC)) ? 1.25f : 0.9f;
    r *= night ? p->night_mult : p->day_mult;
    return r;
}

static float base_rate(const farm *f, const farmdata *fd, int place) {
    const farm_place *fp = &f->places[place];
    if (fp->choice < 0) return 0.0f;
    float speed = fd_level_speed(fp->level);
    if (fd->places[place].kind == PLACE_FIELD) return fd->res[fp->choice].rate * speed;
    if (fd->places[place].kind == PLACE_LAB) return speed; // ore di lavoro all'ora
    return 0.0f;
}

static float job_factor(uint32_t minutes) { return 1.0f + 0.05f * (float)(farm_job_level(minutes) - 1); }

float sim_mon_rate(const farm *f, const farmdata *fd, const gamedata *gd, unsigned mon, int64_t minute) {
    const farm_mon *m = &f->mons[mon];
    if (m->place < 0) return 0.0f;
    sim_date d;
    sim_date_from_minutes(minute, &d);
    sim_weather w = sim_weather_for(d.year, d.month, d.day);
    return base_rate(f, fd, m->place) * sim_mon_static(f, fd, gd, mon) *
           job_factor(farm_job_minutes(f, m->pid, m->otid, m->place)) * sim_energy_factor(m->energy) *
           time_mult(fd, m->place, place_output(f, fd, m->place), mon_types(gd, m->species), &d, w);
}

// --- Avanzamento -----------------------------------------------------------------------

#define DRAIN_PER_MIN (4.0f / 60.0f)
#define REST_PER_MIN (10.0f / 60.0f)

// Dati per Pokemon calcolati una volta per chiamata.
typedef struct {
    float fixed;     // sim_mon_static * base_rate
    uint32_t types;
    int job;         // indice in f->jobs, -1 se libero
    bool working;    // ha lavorato in questo minuto
} mon_cache;

static bool lab_try_start(farm *f, const farmdata *fd, int place) {
    farm_place *fp = &f->places[place];
    if (fp->batch || fp->choice < 0) return fp->batch;
    const fd_recipe *r = &fd->recipes[fp->choice];
    if (farm_stock_total(&fp->deposit) + r->qty > farm_capacity(f, place)) return false;
    for (unsigned i = 0; i < r->n_in; i++)
        if (farm_stock_count(&f->stock, r->in[i].res) < r->in[i].qty) return false;
    for (unsigned i = 0; i < r->n_in; i++) farm_stock_take(&f->stock, r->in[i].res, r->in[i].qty);
    fp->batch = true;
    fp->progress = 0;
    return true;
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
    const int64_t max = (int64_t)SIM_MAX_OFFLINE_DAYS * SIM_MINUTES_PER_DAY;
    if (now - f->last_seen > max) {
        rep->lost = now - f->last_seen - max;
        f->last_seen = now - max;
    }
    if (now == f->last_seen) return;

    mon_cache *mc = calloc(f->mon_count ? f->mon_count : 1, sizeof(*mc));
    if (!mc) return;
    // Le voci dei mestieri si creano prima del ciclo: dentro, gli indici restano validi.
    for (unsigned i = 0; i < f->mon_count; i++) {
        const farm_mon *m = &f->mons[i];
        mc[i].types = mon_types(gd, m->species);
        mc[i].job = -1;
        if (m->place < 0) continue;
        mc[i].fixed = sim_mon_static(f, fd, gd, i) * base_rate(f, fd, m->place);
        mc[i].job = farm_job_index(f, m->pid, m->otid, m->place, true);
    }
    // Moltiplicatori dell'ora per luogo, ricalcolati quando cambia l'ora.
    float *tm = calloc(fd->place_count * 32, sizeof(float));
    if (!tm) {
        free(mc);
        return;
    }

    int last_hour_key = -1;
    sim_date d;
    sim_weather w = WEATHER_CLOUDY;
    for (int64_t t = f->last_seen + 1; t <= now; t++) {
        sim_date_from_minutes(t, &d);
        int hour_key = d.day * 24 + d.hour;
        if (hour_key != last_hour_key) {
            if (last_hour_key < 0 || d.hour == 0) w = sim_weather_for(d.year, d.month, d.day);
            last_hour_key = hour_key;
            // Una voce per luogo e per combinazione dei tipi che contano (5 bit).
            for (unsigned p = 0; p < fd->place_count; p++) {
                if (!f->places[p].owned || fd->places[p].kind == PLACE_SERVICE) continue;
                int out = place_output(f, fd, (int)p);
                for (unsigned c = 0; c < 32; c++) {
                    uint32_t types = (c & 1 ? BIT(T_FIRE) : 0) | (c & 2 ? BIT(T_GRASS) : 0) |
                                     (c & 4 ? BIT(T_WATER) : 0) | (c & 8 ? BIT(T_ICE) : 0) |
                                     (c & 16 ? BIT(T_ELECTRIC) : 0);
                    tm[p * 32 + c] = time_mult(fd, (int)p, out, types, &d, w);
                }
            }
        }

        // Somma delle rese per luogo in questo minuto.
        for (unsigned i = 0; i < f->mon_count; i++) mc[i].working = false;
        for (unsigned p = 0; p < f->place_count; p++) {
            farm_place *fp = &f->places[p];
            const fd_place *pd = &fd->places[p];
            if (!fp->owned || fp->choice < 0 || pd->kind == PLACE_SERVICE) continue;
            unsigned cap = farm_capacity(f, (int)p);
            if (!farm_place_workers(f, (int)p)) continue;
            if (pd->kind == PLACE_FIELD && farm_stock_total(&fp->deposit) >= cap) continue;
            if (pd->kind == PLACE_LAB && !lab_try_start(f, fd, (int)p)) continue;

            float sum = 0.0f;
            bool any = false;
            for (unsigned i = 0; i < f->mon_count; i++) {
                farm_mon *m = &f->mons[i];
                if (m->place != (int)p) continue;
                uint32_t ty = mc[i].types;
                unsigned c = (ty & BIT(T_FIRE) ? 1 : 0) | (ty & BIT(T_GRASS) ? 2 : 0) | (ty & BIT(T_WATER) ? 4 : 0) |
                             (ty & BIT(T_ICE) ? 8 : 0) | (ty & BIT(T_ELECTRIC) ? 16 : 0);
                float night = 1.0f;
                if (sim_is_night(d.hour) && (ty & (BIT(T_DARK) | BIT(T_GHOST) | BIT(T_PSYCHIC))))
                    night = 1.25f / 0.9f; // tm usa il x0,9 dei tipi non notturni
                uint32_t jm = mc[i].job >= 0 ? f->jobs[mc[i].job].minutes : 0;
                sum += mc[i].fixed * tm[p * 32 + c] * night * job_factor(jm) * sim_energy_factor(m->energy);
                mc[i].working = any = true;
            }
            if (!any) continue;

            if (pd->kind == PLACE_FIELD) {
                fp->acc += sum / 60.0f;
                while (fp->acc >= 1.0f) {
                    fp->acc -= 1.0f;
                    farm_stock_add(&fp->deposit, fp->choice, 1, 1);
                    if (fp->choice < 128) rep->produced[fp->choice]++;
                    if (farm_stock_total(&fp->deposit) >= cap) {
                        fp->acc = 0.0f; // deposito pieno: la produzione si ferma
                        if (p < 64) rep->full_places |= 1ull << p;
                        break;
                    }
                }
            } else {
                const fd_recipe *r = &fd->recipes[fp->choice];
                fp->progress += sum / 60.0f;
                if (fp->progress >= r->hours) {
                    farm_stock_add(&fp->deposit, r->product, 1, r->qty);
                    if (r->product < 128) rep->produced[r->product] += r->qty;
                    rep->batches++;
                    fp->batch = false;
                    fp->progress = 0.0f;
                    if (farm_stock_total(&fp->deposit) + r->qty > cap && p < 64) rep->full_places |= 1ull << p;
                }
            }
        }

        // Energia e mestieri.
        for (unsigned i = 0; i < f->mon_count; i++) {
            farm_mon *m = &f->mons[i];
            if (mc[i].working) {
                m->energy -= DRAIN_PER_MIN;
                if (m->energy < 0.0f) m->energy = 0.0f;
                m->work_min++;
                if (mc[i].job >= 0) f->jobs[mc[i].job].minutes++;
            } else {
                m->energy += REST_PER_MIN;
                if (m->energy > FARM_ENERGY_MAX) m->energy = FARM_ENERGY_MAX;
            }
        }
        rep->simulated++;
    }
    f->last_seen = now;
    free(tm);
    free(mc);
}
