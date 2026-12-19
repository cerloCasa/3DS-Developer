// Test del nucleo della Pokefattoria: dati, partita, simulazione del tempo.
//
//   make -C tests farmtest && tests/farmtest [dati_fattoria] [dati_unbound] [cartella_temporanea]
//
// Senza argomenti usa ../romfs/data/fattoria, ../romfs/data/unbound e /tmp.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "farm.h"
#include "farmdata.h"
#include "gamedata.h"
#include "gbarom.h"
#include "gen3text.h"
#include "roster.h"
#include "savefile.h"
#include "sim.h"

static int g_fail, g_checks;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            g_fail++;                                                      \
            printf("  FALLITO %s:%d: %s -- ", __FILE__, __LINE__, #cond);  \
            printf(__VA_ARGS__);                                           \
            printf("\n");                                                  \
        }                                                                  \
    } while (0)

static farmdata FD;
static gamedata GD;
static char TMP[256];

static int P(const char *key) {
    int i = fd_place_find(&FD, key);
    if (i < 0) printf("luogo %s mancante\n", key), exit(2);
    return i;
}
static int R(const char *key) {
    int i = fd_res_find(&FD, key);
    if (i < 0) printf("risorsa %s mancante\n", key), exit(2);
    return i;
}
static int mon_by_name(const farm *f, const char *name) {
    for (unsigned i = 0; i < f->mon_count; i++)
        if (!strcmp(gd_species_name(&GD, f->mons[i].species), name)) return (int)i;
    printf("%s non trovato\n", name), exit(2);
}

// PID con la natura indicata e soli tratti che non toccano resa e fatica.
static uint32_t calm_pid(unsigned nature, uint32_t from) {
    const uint32_t ok = TRAIT_LUCKY | TRAIT_BRAVE | TRAIT_SOCIAL;
    for (uint32_t pid = from - from % 25 + nature;; pid += 25)
        if (!(farm_traits(pid) & ~ok)) return pid;
}

// PID con la natura indicata e il tratto indicato (o senza, se want e' 0 e avoid lo esclude).
static uint32_t pid_with(unsigned nature, uint32_t want, uint32_t avoid) {
    for (uint32_t pid = 1000 - 1000 % 25 + nature;; pid += 25) {
        uint32_t t = farm_traits(pid);
        if ((t & want) == want && !(t & avoid)) return pid;
    }
}

static unsigned species_id(const char *name) {
    for (unsigned id = 1; id < GD.species_count; id++)
        if (GD.species[id].name && !strcmp(GD.species[id].name, name)) return id;
    printf("specie %s mancante\n", name), exit(2);
}

static unsigned move_id(const char *name) {
    for (unsigned id = 1; id < GD.moves.count; id++)
        if (GD.moves.names[id] && !strcmp(GD.moves.names[id], name)) return id;
    printf("mossa %s mancante\n", name), exit(2);
}

static bool same_state(const farm *a, const farm *b) {
    uint8_t *da, *db;
    size_t na, nb;
    if (!farm_serialize(a, &FD, &da, &na) || !farm_serialize(b, &FD, &db, &nb)) return false;
    bool same = na == nb && !memcmp(da, db, na);
    free(da);
    free(db);
    return same;
}

static void copy_farm(farm *dst, const farm *src) {
    uint8_t *d;
    size_t n;
    if (!farm_serialize(src, &FD, &d, &n)) exit(3);
    if (farm_deserialize(dst, &FD, d, n) != FARM_OK) exit(3);
    free(d);
}

// 10 giugno 2026 alle 8: estate (Bacche x1,25) e giorno.
static int64_t T0;

// --- Test -------------------------------------------------------------------------

static void test_data(void) {
    printf("dati\n");
    CHECK(FD.place_count == 34, "%u luoghi", FD.place_count);
    unsigned fields = 0, labs = 0, services = 0;
    for (unsigned i = 0; i < FD.place_count; i++) {
        fields += FD.places[i].kind == PLACE_FIELD;
        labs += FD.places[i].kind == PLACE_LAB;
        services += FD.places[i].kind == PLACE_SERVICE;
    }
    CHECK(fields == 13 && labs == 10 && services == 11, "%u campi, %u lab, %u servizi", fields, labs, services);
    for (unsigned i = 0; i < FD.recipe_count; i++) {
        const fd_recipe *r = &FD.recipes[i];
        CHECK(FD.res[r->product].cat != RES_RAW, "la ricetta %s produce una risorsa grezza", FD.res[r->product].key);
        for (unsigned k = 0; k < r->n_in; k++)
            CHECK(r->in[k].res != r->product, "%s usa se stessa", FD.res[r->product].key);
    }
    // Ogni prodotto non grezzo si puo' fare in qualche laboratorio.
    for (unsigned i = 0; i < FD.res_count; i++) {
        if (FD.res[i].cat == RES_RAW) continue;
        bool made = false;
        for (unsigned k = 0; k < FD.recipe_count; k++) made |= FD.recipes[k].product == (int)i;
        CHECK(made, "%s non ha una ricetta", FD.res[i].key);
    }
    CHECK(FD.talent_count >= 20, "%u talenti risolti", FD.talent_count);
    unsigned combee_id = 0;
    for (unsigned id = 1; id < GD.species_count; id++)
        if (GD.species[id].name && !strcmp(GD.species[id].name, "Combee")) combee_id = id;
    CHECK(fd_talent_mult(&FD, combee_id, P("bosco"), R("miele")) == 2.0f, "talento di Combee sul Miele");
    CHECK(fd_talent_mult(&FD, combee_id, P("bosco"), R("legna")) == 1.0f, "Combee sulla Legna");
    CHECK(fd_season_mult(&FD, SEASON_WINTER, P("orto"), R("bacche")) == 0.8f, "Bacche d'inverno");
    CHECK(fd_season_mult(&FD, SEASON_WINTER, P("ghiacciaio"), R("ghiaccio")) == 1.25f, "Ghiacciaio d'inverno");
}

static void test_calendar(void) {
    printf("calendario\n");
    sim_date d;
    sim_date_from_minutes(0, &d);
    CHECK(d.year == 1970 && d.month == 1 && d.day == 1 && d.wday == 4, "1/1/1970 giovedi'");
    int64_t m = sim_minutes_from_date(2026, 12, 19, 1, 52);
    sim_date_from_minutes(m, &d);
    CHECK(d.year == 2026 && d.month == 12 && d.day == 19 && d.hour == 1 && d.minute == 52 && d.wday == 6,
          "19/12/2026 sabato, letto %d/%d/%d %d", d.day, d.month, d.year, d.wday);
    CHECK(sim_minutes_from_3ds_ms(25567ULL * 86400000ULL) == 0, "orologio del 3DS");
    // Andata e ritorno su 30 anni, un giorno alla volta.
    bool ok = true;
    for (int64_t day = sim_minutes_from_date(2000, 1, 1, 0, 0); day < sim_minutes_from_date(2030, 1, 1, 0, 0);
         day += SIM_MINUTES_PER_DAY) {
        sim_date_from_minutes(day + 750, &d);
        if (sim_minutes_from_date(d.year, d.month, d.day, d.hour, d.minute) != day + 750) ok = false;
    }
    CHECK(ok, "andata e ritorno delle date");
    CHECK(sim_is_night(20) && sim_is_night(5) && !sim_is_night(6) && !sim_is_night(19), "notte dalle 20 alle 6");
}

static void test_weather(void) {
    printf("meteo\n");
    unsigned count[SEASON_COUNT][WEATHER_COUNT] = {{0}}, days[SEASON_COUNT] = {0};
    for (int64_t t = sim_minutes_from_date(2020, 1, 1, 12, 0); t < sim_minutes_from_date(2040, 1, 1, 0, 0);
         t += SIM_MINUTES_PER_DAY) {
        sim_date d;
        sim_date_from_minutes(t, &d);
        sim_weather w = sim_weather_for(d.year, d.month, d.day);
        CHECK(w == sim_weather_for(d.year, d.month, d.day), "meteo non deterministico");
        count[sim_season(&d)][w]++;
        days[sim_season(&d)]++;
    }
    CHECK(!count[SEASON_SUMMER][WEATHER_SNOW] && !count[SEASON_SPRING][WEATHER_SNOW], "neve fuori stagione");
    CHECK(!count[SEASON_WINTER][WEATHER_STORM], "temporali d'inverno");
    double sun = 100.0 * count[SEASON_SUMMER][WEATHER_SUN] / days[SEASON_SUMMER];
    double snow = 100.0 * count[SEASON_WINTER][WEATHER_SNOW] / days[SEASON_WINTER];
    CHECK(fabs(sun - 55) < 5, "sole d'estate %.1f%%", sun);
    CHECK(fabs(snow - 35) < 5, "neve d'inverno %.1f%%", snow);
}

static void test_new_farm(void) {
    printf("partita nuova\n");
    farm f;
    CHECK(farm_new(&f, &FD, &GD, T0), "farm_new");
    CHECK(f.mon_count == 3, "%u Pokemon", f.mon_count);
    CHECK(f.places[P("orto")].owned && f.places[P("dormitorio")].owned, "luoghi iniziali");
    CHECK(!f.places[P("pascolo")].owned, "Pascolo gia' comprato");
    int b = mon_by_name(&f, "Bidoof");
    CHECK(f.mons[b].place == P("orto") && f.mons[b].level == 5, "Bidoof nell'Orto");
    CHECK(farm_mon_nature(&f.mons[b]) == 23, "natura di Bidoof %u", farm_mon_nature(&f.mons[b]));
    CHECK(f.mons[b].exp == gd_exp_for_level(gd_species_get(&GD, f.mons[b].species)->growth, 5), "EXP di livello 5");
    CHECK(f.places[P("orto")].choice == R("bacche"), "l'Orto produce Bacche");
    CHECK(!farm_set_choice(&f, &FD, P("orto"), R("erbe")), "Erbe al livello 1");
    f.places[P("orto")].level = 3;
    CHECK(farm_set_choice(&f, &FD, P("orto"), R("erbe")), "Erbe al livello 3");
    CHECK(farm_assign(&f, &FD, (unsigned)mon_by_name(&f, "Combee"), P("pascolo"), 0) == ASSIGN_NOT_OWNED, "Pascolo");
    CHECK(farm_assign(&f, &FD, (unsigned)mon_by_name(&f, "Combee"), P("orto"), 0) == ASSIGN_TAKEN, "posto occupato");
    CHECK(farm_assign(&f, &FD, (unsigned)mon_by_name(&f, "Combee"), P("orto"), 3) == ASSIGN_NO_SLOT, "quarto posto al livello 3");
    CHECK(farm_assign(&f, &FD, (unsigned)mon_by_name(&f, "Combee"), P("dormitorio"), 0) == ASSIGN_NOT_WORK, "servizio");
    CHECK(farm_job_level(0) == 1 && farm_job_level(6000) == 2 && farm_job_level(500 * 600) == 10, "livelli del mestiere");
    farm_free(&f);
}

static void test_production(void) {
    printf("produzione\n");
    farm f;
    farm_new(&f, &FD, &GD, T0); // 10 giugno, ore 8
    int b = mon_by_name(&f, "Bidoof");
    f.mons[b].pid = calm_pid(23, f.mons[b].pid); // stessa natura, tratti neutri
    sim_date d;
    sim_date_from_minutes(T0 + 1, &d);
    sim_weather w = sim_weather_for(d.year, d.month, d.day);
    // Bidoof (Normale) nell'Orto: niente tipo favorito, livello 5, Prudente (+Dif. Sp., la
    // statistica dell'Orto), IV 15, mestiere 1 (+5%), Bacche d'estate x1,25; il meteo
    // tocca solo il temporale.
    double rate = 2.0 * 0.55 * 1.1 * (1 + 15 / 310.0) * 1.05 * 1.25 * (w == WEATHER_STORM ? 0.9 : 1.0);
    CHECK(fabs(sim_mon_rate(&f, &FD, &GD, (unsigned)b, T0 + 1) - rate) < 1e-4, "resa %.4f attesa %.4f",
          sim_mon_rate(&f, &FD, &GD, (unsigned)b, T0 + 1), rate);
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 10 * 60, &rep); // fino alle 18: sempre giorno, energia sopra 50
    uint32_t got = farm_stock_count(&f.places[P("orto")].deposit, R("bacche"));
    CHECK(rep.simulated == 600, "%lld minuti", (long long)rep.simulated);
    CHECK(got == (uint32_t)floor(rate * 10 + 1e-6), "%u Bacche in 10 ore, attese %.2f", got, rate * 10);
    CHECK(rep.produced[R("bacche")] == got, "report");
    CHECK(fabsf(f.mons[b].energy - 60.0f) < 0.01f, "energia %.3f dopo 10 ore", f.mons[b].energy);
    CHECK(f.mons[b].work_min == 600 && farm_job_points(&f, f.mons[b].pid, f.mons[b].otid, P("orto")) == 6000,
          "mestiere");
    CHECK(farm_job_level(6000) == 2, "mestiere 2 dopo 10 ore");
    CHECK(f.mons[b].exp == gd_exp_for_level(gd_species_get(&GD, f.mons[b].species)->growth, 5) + 80,
          "EXP: 8 all'ora per livello del luogo");
    CHECK(f.mons[b].friendship == 75, "amicizia %u: +1 ogni 2 ore", f.mons[b].friendship);
    // Gli altri due sono liberi: riposano gia' a energia piena.
    CHECK(f.mons[mon_by_name(&f, "Combee")].energy == 100.0f, "riposo");

    // Due giorni: il deposito (24 al livello 1) si riempie e si ferma.
    sim_advance(&f, &FD, &GD, T0 + 3 * SIM_MINUTES_PER_DAY, &rep); // 20, 6, 20, 6
    got = farm_stock_count(&f.places[P("orto")].deposit, R("bacche"));
    CHECK(got == 24, "deposito %u", got);
    CHECK(rep.full_places & (1ull << P("orto")), "deposito pieno nel report");
    // Fermo, Bidoof riposa: energia di nuovo piena.
    CHECK(f.mons[b].energy == 100.0f, "energia %.2f col deposito pieno", f.mons[b].energy);

    CHECK(farm_collect(&f, P("orto")) == 24, "raccolta");
    CHECK(farm_stock_count(&f.stock, R("bacche")) == 24 && !farm_stock_total(&f.places[P("orto")].deposit),
          "magazzino");
    CHECK(farm_stock_take(&f.stock, R("bacche"), 10) && farm_stock_count(&f.stock, R("bacche")) == 14, "prelievo");
    CHECK(!farm_stock_take(&f.stock, R("bacche"), 15) && farm_stock_count(&f.stock, R("bacche")) == 14,
          "prelievo oltre il disponibile");

    // Senza lavoro l'energia risale di 10 all'ora.
    f.mons[b].energy = 20.0f;
    farm_unassign(&f, (unsigned)b);
    sim_advance(&f, &FD, &GD, f.last_seen + 180, NULL);
    CHECK(fabsf(f.mons[b].energy - 50.0f) < 0.01f, "energia %.3f dopo 3 ore di riposo", f.mons[b].energy);
    farm_free(&f);
}

static void test_lab(void) {
    printf("laboratorio\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int cucina = P("cucina");
    f.places[cucina].owned = true;
    int c = mon_by_name(&f, "Combee");
    CHECK(farm_assign(&f, &FD, (unsigned)c, cucina, 0) == ASSIGN_OK, "Combee in Cucina");
    CHECK(f.places[cucina].choice == fd_recipe_find(&FD, cucina, R("succo")), "ricetta iniziale");
    // Senza ingredienti non succede nulla e Combee riposa.
    sim_advance(&f, &FD, &GD, T0 + 120, NULL);
    CHECK(!f.places[cucina].batch && !farm_stock_total(&f.places[cucina].deposit), "lavoro senza ingredienti");
    CHECK(f.mons[c].energy == 100.0f, "Combee ha lavorato senza ingredienti");

    farm_stock_add(&f.stock, R("bacche"), 1, 40);
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 120 + 8 * 60, &rep);
    uint32_t succhi = farm_stock_count(&f.places[cucina].deposit, R("succo"));
    uint32_t left = farm_stock_count(&f.stock, R("bacche"));
    CHECK(succhi > 0 && succhi == rep.batches, "%u Succhi, %u partite", succhi, rep.batches);
    CHECK(40 - left == 3 * succhi + (f.places[cucina].batch ? 3 : 0), "Bacche usate %u per %u Succhi", 40 - left,
          succhi);
    CHECK(left < 3 || f.places[cucina].batch || farm_stock_total(&f.places[cucina].deposit) >= 24,
          "la Cucina si e' fermata con %u Bacche", left);

    // Cambio di ricetta a meta': gli ingredienti tornano in magazzino.
    farm_stock_add(&f.stock, R("latte"), 1, 10);
    farm_stock_add(&f.stock, R("bacche"), 1, 10);
    farm_collect(&f, cucina);
    f.places[cucina].batch = false;
    sim_advance(&f, &FD, &GD, f.last_seen + 1, NULL);
    CHECK(f.places[cucina].batch, "partita avviata");
    uint32_t before = farm_stock_count(&f.stock, R("bacche"));
    CHECK(farm_set_choice(&f, &FD, cucina, fd_recipe_find(&FD, cucina, R("frullato"))), "Frullato");
    CHECK(farm_stock_count(&f.stock, R("bacche")) == before + 3 && !f.places[cucina].batch, "Bacche restituite");
    farm_free(&f);
}

static void test_clock_and_cap(void) {
    printf("orologio e assenza\n");
    farm f, g;
    farm_new(&f, &FD, &GD, T0);
    sim_advance(&f, &FD, &GD, T0 + 300, NULL);
    copy_farm(&g, &f);
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 200, &rep);
    CHECK(rep.clock_back && !rep.simulated && same_state(&f, &g), "orologio all'indietro");
    sim_advance(&f, &FD, &GD, T0 + 300, &rep);
    CHECK(!rep.simulated && same_state(&f, &g), "stesso minuto");
    sim_advance(&f, &FD, &GD, T0 + 360, &rep);
    CHECK(rep.simulated == 60, "riparte dopo l'ultimo minuto visto");
    farm_free(&g);

    int64_t now = f.last_seen + 10 * SIM_MINUTES_PER_DAY;
    sim_advance(&f, &FD, &GD, now, &rep);
    CHECK(rep.simulated == 7 * SIM_MINUTES_PER_DAY, "%lld minuti simulati", (long long)rep.simulated);
    CHECK(rep.lost == 3 * SIM_MINUTES_PER_DAY, "%lld minuti persi", (long long)rep.lost);
    CHECK(f.last_seen == now, "ultimo minuto visto");
    farm_free(&f);
}

// Una fattoria piu' ricca: Miniera, Bosco con il Miele, Cucina con le Bacche.
static void rich_farm(farm *f, int64_t start) {
    farm_new(f, &FD, &GD, start);
    f->places[P("miniera")].owned = true;
    f->places[P("bosco")].owned = true;
    f->places[P("bosco")].level = 3;
    f->places[P("cucina")].owned = true;
    farm_set_choice(f, &FD, P("bosco"), R("miele"));
    farm_assign(f, &FD, (unsigned)mon_by_name(f, "Roggenrola"), P("miniera"), 0);
    farm_assign(f, &FD, (unsigned)mon_by_name(f, "Combee"), P("bosco"), 0);
    static const uint8_t IV[6] = {31, 31, 31, 31, 31, 31};
    unsigned machamp = 0, sneasel = 0;
    for (unsigned id = 1; id < GD.species_count; id++) {
        if (GD.species[id].name && !strcmp(GD.species[id].name, "Machamp") && !machamp) machamp = id;
        if (GD.species[id].name && !strcmp(GD.species[id].name, "Sneasel") && !sneasel) sneasel = id;
    }
    int m = farm_add_internal(f, &GD, (uint16_t)machamp, 40, 0x1234567, IV);
    farm_assign(f, &FD, (unsigned)m, P("cucina"), 0);
    int s = farm_add_internal(f, &GD, (uint16_t)sneasel, 30, 0x7654321, IV); // Buio: lavora meglio di notte
    farm_assign(f, &FD, (unsigned)s, P("miniera"), 1);
    farm_stock_add(&f->stock, R("bacche"), 1, 500);
    // Fase 3: mosse da lavoro, strumento, cibo e preferito.
    farm_mon *rog = &f->mons[mon_by_name(f, "Roggenrola")];
    rog->moves[0] = (uint16_t)move_id("Rock Smash");
    rog->moves[1] = (uint16_t)move_id("Strength");
    farm_stock_add(&f->stock, R("attrezzi"), 1, 2);
    farm_stock_add(&f->stock, R("zuppa"), 1, 1);
    farm_give_tool(f, &FD, (unsigned)mon_by_name(f, "Roggenrola"), R("attrezzi"));
    farm_feed(f, &FD, (unsigned)s, R("zuppa"));
    farm_set_favorite(f, (unsigned)m, true);
}

static void test_determinism(void) {
    printf("determinismo\n");
    farm a, b;
    rich_farm(&a, T0);
    rich_farm(&b, T0);
    int64_t end = T0 + 6 * SIM_MINUTES_PER_DAY + 17;
    sim_advance(&a, &FD, &GD, end, NULL);
    // Passi casuali, con salvataggio e ricaricamento ogni tanto.
    srand(42);
    unsigned steps = 0;
    while (b.last_seen < end) {
        int64_t next = b.last_seen + 1 + rand() % 700;
        if (next > end) next = end;
        sim_advance(&b, &FD, &GD, next, NULL);
        if (++steps % 3 == 0) {
            farm c;
            copy_farm(&c, &b);
            farm_free(&b);
            b = c;
        }
    }
    CHECK(same_state(&a, &b), "un passo solo e %u passi danno stati diversi", steps);
    CHECK(farm_stock_total(&a.places[P("miniera")].deposit) > 0, "la Miniera non ha prodotto");
    CHECK(farm_stock_total(&a.places[P("cucina")].deposit) > 0, "la Cucina non ha prodotto");
    CHECK(farm_stock_count(&a.places[P("bosco")].deposit, R("miele")) > 0, "il Bosco non ha prodotto Miele");
    farm_free(&a);
    farm_free(&b);
}

static void test_weeks(void) {
    printf("quattro settimane\n");
    farm f;
    rich_farm(&f, T0);
    uint64_t produced = 0;
    for (int day = 1; day <= 28; day++) {
        sim_report rep;
        sim_advance(&f, &FD, &GD, T0 + (int64_t)day * SIM_MINUTES_PER_DAY, &rep);
        CHECK(rep.simulated == SIM_MINUTES_PER_DAY, "giorno %d", day);
        for (unsigned r = 0; r < FD.res_count && r < 128; r++) produced += rep.produced[r];
        farm_collect_all(&f);
        farm_stock_add(&f.stock, R("bacche"), 1, 60);
    }
    printf("  prodotte %llu unita' in 28 giorni\n", (unsigned long long)produced);
    CHECK(produced > 28 * 20, "produzione troppo bassa");
    for (unsigned i = 0; i < f.mon_count; i++) {
        const farm_mon *m = &f.mons[i];
        CHECK(m->energy >= 0 && m->energy <= 100, "energia %.2f", m->energy);
        if (m->place >= 0)
            CHECK(farm_job_points(&f, m->pid, m->otid, m->place) <= m->work_min * 13, "mestiere di %s",
                  gd_species_name(&GD, m->species));
    }
    farm_free(&f);
}

static void write_raw(const char *path, const uint8_t *d, size_t n) {
    FILE *fp = fopen(path, "wb");
    if (!fp) exit(4);
    fwrite(d, 1, n, fp);
    fclose(fp);
}

// --- Fase 3 ---------------------------------------------------------------------------

static void test_traits_and_tastes(void) {
    printf("tratti e gusti\n");
    unsigned seen[TRAIT_COUNT] = {0}, two = 0, n = 20000;
    for (uint32_t pid = 0; pid < n; pid++) {
        uint32_t t = farm_traits(pid * 2654435761u);
        unsigned c = 0;
        for (unsigned k = 0; k < TRAIT_COUNT; k++)
            if (t >> k & 1) seen[k]++, c++;
        CHECK(c == 1 || c == 2, "%u tratti", c);
        two += c == 2;
        CHECK(t == farm_traits(pid * 2654435761u), "tratti non fissi");
    }
    for (unsigned k = 0; k < TRAIT_COUNT; k++) CHECK(seen[k] > n / 20, "tratto %s raro", farm_trait_name(k));
    CHECK(two > n * 4 / 10 && two < n * 6 / 10, "%u con due tratti", two);

    farm f;
    farm_new(&f, &FD, &GD, T0);
    unsigned b = (unsigned)mon_by_name(&f, "Bidoof"); // Prudente: ama l'amaro, non sopporta il secco
    f.mons[b].pid = calm_pid(23, 0);
    CHECK(farm_liked_flavor(&f.mons[b]) == FLAVOR_BITTER && farm_disliked_flavor(&f.mons[b]) == FLAVOR_DRY, "gusti");
    f.mons[b].pid = calm_pid(6, 0); // Docile: neutra
    CHECK(farm_liked_flavor(&f.mons[b]) == FLAVOR_NONE, "natura neutra");
    f.mons[b].pid = calm_pid(23, 0);

    CHECK(farm_feed(&f, &FD, b, R("zuppa")) == ACT_NO_STOCK, "cibo che manca");
    CHECK(farm_feed(&f, &FD, b, R("bacche")) == ACT_WRONG_ITEM, "le Bacche non sono cibo");
    farm_stock_add(&f.stock, R("zuppa"), 1, 1);
    farm_stock_add(&f.stock, R("formaggio"), 1, 1);
    farm_stock_add(&f.stock, R("pokeblocco"), 1, 1);
    f.mons[b].energy = 10;
    f.mons[b].mood_place = P("orto");
    f.mons[b].mood_since = T0 - 5 * SIM_MINUTES_PER_DAY;
    CHECK(farm_feed(&f, &FD, b, R("zuppa")) == ACT_OK, "Zuppa");
    CHECK(fabsf(f.mons[b].energy - 70) < 0.01f && f.mons[b].friendship == 73, "cibo preferito: energia %.1f, "
          "amicizia %u", f.mons[b].energy, f.mons[b].friendship);
    CHECK(f.mons[b].buff_soup == 720 && f.mons[b].mood_since == f.last_seen, "effetti della Zuppa");
    f.mons[b].energy = 10;
    farm_feed(&f, &FD, b, R("formaggio"));
    CHECK(fabsf(f.mons[b].energy - 25) < 0.01f && f.mons[b].friendship == 73, "cibo sgradito");
    farm_feed(&f, &FD, b, R("pokeblocco"));
    CHECK(f.mons[b].friendship == 78 && f.mons[b].buff_block == 60, "PokeBlocco");
    farm_free(&f);
}

static void test_bonuses(void) {
    printf("bonus di resa\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int mine = P("miniera");
    f.places[mine].owned = true;
    f.places[mine].level = 5;
    unsigned r = (unsigned)mon_by_name(&f, "Roggenrola");
    f.mons[r].pid = calm_pid(3, 0); // Decisa, tratti neutri
    CHECK(farm_give_tool(&f, &FD, r, R("attrezzi")) == ACT_NOT_WORKING, "strumento a chi non lavora");
    farm_assign(&f, &FD, r, mine, 0);
    int64_t t = T0 + 1;
    float base = sim_mon_rate(&f, &FD, &GD, r, t);
    CHECK(base > 0, "resa base");

    // Mosse da lavoro: +20% ciascuna, al massimo 2.
    f.mons[r].moves[0] = (uint16_t)move_id("Rock Smash");
    CHECK(fabsf(sim_mon_rate(&f, &FD, &GD, r, t) / base - 1.2f) < 1e-4, "una mossa");
    f.mons[r].moves[1] = (uint16_t)move_id("Strength");
    f.mons[r].moves[2] = (uint16_t)move_id("Dig");
    CHECK(fabsf(sim_mon_rate(&f, &FD, &GD, r, t) / base - 1.4f) < 1e-4, "tre mosse contano come due");
    memset(f.mons[r].moves, 0, sizeof(f.mons[r].moves));

    // Strumento: Attrezzi +25% in Miniera, consumati con le ore di lavoro.
    CHECK(farm_give_tool(&f, &FD, r, R("attrezzi")) == ACT_NO_STOCK, "strumento che manca");
    farm_stock_add(&f.stock, R("attrezzi"), 1, 1);
    CHECK(farm_give_tool(&f, &FD, r, R("attrezzi")) == ACT_OK && f.mons[r].tool_min == 48 * 60, "Attrezzi");
    CHECK(fabsf(sim_mon_rate(&f, &FD, &GD, r, t) / base - 1.25f) < 1e-4, "Attrezzi +25%%");
    f.mons[r].tool_min = 5;
    sim_advance(&f, &FD, &GD, T0 + 10, NULL);
    CHECK(f.mons[r].tool == -1 && !f.mons[r].tool_min, "strumento consumato");
    t = f.last_seen;
    base = sim_mon_rate(&f, &FD, &GD, r, t);

    // Raffreddore: meta' resa. La Pozione lo accorcia a un giorno, la Superpozione lo cura.
    f.mons[r].cold_until = t + 3 * SIM_MINUTES_PER_DAY;
    CHECK(fabsf(sim_mon_rate(&f, &FD, &GD, r, t) / base - 0.5f) < 1e-4, "raffreddore");
    farm_stock_add(&f.stock, R("pozione"), 1, 1);
    farm_stock_add(&f.stock, R("superpozione"), 1, 1);
    farm_give_tool(&f, &FD, r, R("pozione"));
    CHECK(f.mons[r].cold_until == t + SIM_MINUTES_PER_DAY, "Pozione");
    farm_give_tool(&f, &FD, r, R("superpozione"));
    CHECK(!farm_mon_is_cold(&f.mons[r], t), "Superpozione");
    f.mons[r].tool = -1;

    // Veterano: +5% dopo 1.000 ore.
    f.mons[r].work_min = FARM_VETERAN_MIN;
    CHECK(fabsf(sim_mon_rate(&f, &FD, &GD, r, t) / base - 1.05f) < 1e-4, "veterano");
    f.mons[r].work_min = 0;

    // Umore: -5% al quarto giorno di fila nello stesso luogo, -15% dal sesto.
    f.mons[r].mood_place = (int16_t)mine;
    f.mons[r].mood_since = t - 3 * SIM_MINUTES_PER_DAY - 10;
    CHECK(farm_mon_boredom(&f.mons[r], t) == 5, "noia al quarto giorno");
    CHECK(fabsf(sim_mon_rate(&f, &FD, &GD, r, t) / base - 0.95f) < 1e-4, "umore -5%%");
    f.mons[r].mood_since = t - 8 * SIM_MINUTES_PER_DAY;
    CHECK(farm_mon_boredom(&f.mons[r], t) == 15, "noia dopo una settimana");
    f.mons[r].mood_since = t;

    // Squadra di tipi: Roccia, Lotta e Terra, ognuno con un tipo favorito diverso.
    static const uint8_t IV[6] = {10, 10, 10, 10, 10, 10};
    int machamp = farm_add_internal(&f, &GD, (uint16_t)species_id("Machamp"), 30, calm_pid(0, 7000), IV);
    int excadrill = farm_add_internal(&f, &GD, (uint16_t)species_id("Excadrill"), 30, calm_pid(0, 9000), IV);
    farm_assign(&f, &FD, (unsigned)machamp, mine, 1);
    farm_assign(&f, &FD, (unsigned)excadrill, mine, 2);
    float squad = sim_mon_rate(&f, &FD, &GD, r, t);
    // Roggenrola e' nel primo posto e tutti hanno mestiere 1: e' lui il capo, non riceve il bonus del capo.
    CHECK(fabsf(squad / base - 1.10f) < 1e-4, "squadra di tipi %.4f", squad / base);
    float mach = sim_mon_rate(&f, &FD, &GD, (unsigned)machamp, t);
    f.mons[machamp].species = (uint16_t)species_id("Chansey"); // Normale: la squadra si rompe
    float mach2 = sim_mon_rate(&f, &FD, &GD, (unsigned)machamp, t);
    CHECK(fabsf(sim_mon_rate(&f, &FD, &GD, r, t) / base - 1.0f) < 1e-4, "senza squadra");
    f.mons[machamp].species = (uint16_t)species_id("Machamp");
    // Machamp: squadra +10% e capo +2% (Roggenrola, mestiere 1).
    CHECK(mach > mach2, "Machamp con e senza squadra");

    // Solitario: +15% se e' solo nel luogo.
    farm_unassign(&f, (unsigned)machamp);
    farm_unassign(&f, (unsigned)excadrill);
    f.mons[r].pid = pid_with(3, TRAIT_LONER, ~(uint32_t)(TRAIT_LONER | TRAIT_LUCKY | TRAIT_BRAVE));
    CHECK(fabsf(sim_mon_rate(&f, &FD, &GD, r, t) / base - 1.15f) < 1e-4, "Solitario");
    farm_free(&f);
}

static void test_pairs(void) {
    printf("coppie\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int mine = P("miniera");
    f.places[mine].owned = true;
    f.places[mine].level = 5;
    unsigned a = (unsigned)mon_by_name(&f, "Roggenrola"), b = (unsigned)mon_by_name(&f, "Combee");
    farm_assign(&f, &FD, a, mine, 0);
    farm_assign(&f, &FD, b, mine, 1);
    // A passi di 6 ore, raccogliendo: la Miniera non si ferma mai.
    for (int64_t t = T0; t < T0 + 8 * SIM_MINUTES_PER_DAY; t += 360) {
        sim_advance(&f, &FD, &GD, t + 360, NULL);
        farm_collect(&f, mine);
        if (f.last_seen - T0 == 3 * SIM_MINUTES_PER_DAY) {
            int k = farm_pair_index(&f, &f.mons[a], &f.mons[b], false);
            CHECK(k >= 0 && (f.pairs[k].flags & FARM_PAIR_CLOSE) && !(f.pairs[k].flags & FARM_PAIR_FRIENDS),
                  "affiatati dopo 48 ore");
        }
    }
    int k = farm_pair_index(&f, &f.mons[b], &f.mons[a], false);
    CHECK(k >= 0 && f.pairs[k].minutes == 8 * SIM_MINUTES_PER_DAY, "minuti insieme %u", k >= 0 ? f.pairs[k].minutes : 0);
    CHECK(k >= 0 && (f.pairs[k].flags & FARM_PAIR_FRIENDS), "amici dopo 7 giorni");
    CHECK(farm_pair_count(&f, &f.mons[a], FARM_PAIR_FRIENDS) == 1, "un amico");
    // Separati: dopo 3 giorni sono un po' giu', dopo altri 3 passa.
    farm_unassign(&f, b);
    int64_t t = f.last_seen;
    float near = sim_mon_rate(&f, &FD, &GD, a, t + 1);
    float far = sim_mon_rate(&f, &FD, &GD, a, t + 4 * SIM_MINUTES_PER_DAY);
    float later = sim_mon_rate(&f, &FD, &GD, a, t + 7 * SIM_MINUTES_PER_DAY);
    (void)near;
    CHECK(far < later, "amici lontani: %.3f contro %.3f", far, later);
    farm_free(&f);
}

static void test_health(void) {
    printf("salute\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    static const uint8_t IV[6] = {0};
    for (unsigned i = 0; i < 9; i++) farm_add_internal(&f, &GD, 25, 10, 5000 + i * 7919, IV);
    unsigned colds = 0;
    int64_t *last = calloc(f.mon_count, sizeof(int64_t));
    for (int day = 1; day <= 365; day++) {
        sim_report rep;
        sim_advance(&f, &FD, &GD, T0 + (int64_t)day * SIM_MINUTES_PER_DAY, &rep);
        colds += rep.colds;
        for (unsigned i = 0; i < f.mon_count; i++) {
            if (f.mons[i].last_cold != last[i]) {
                CHECK(!last[i] || f.mons[i].last_cold - last[i] >= 7 * SIM_MINUTES_PER_DAY, "due raffreddori in 7 giorni");
                last[i] = f.mons[i].last_cold;
            }
        }
    }
    printf("  %u raffreddori in un anno su %u Pokemon\n", colds, f.mon_count);
    CHECK(colds > 12 * 2 && colds < 12 * 15, "raffreddori: %u", colds);
    free(last);
    farm_free(&f);
}

static void test_dorm_and_names(void) {
    printf("dormitorio e soprannomi\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    CHECK(farm_beds(&f, &FD) == 6 && farm_beds_used(&f) == 3, "letti");
    f.places[P("dormitorio")].level = 5;
    CHECK(farm_beds(&f, &FD) == 30, "letti al livello 5");
    unsigned b = (unsigned)mon_by_name(&f, "Bidoof");
    CHECK(farm_rename(&f, &GD, b, "Pippo") == ACT_OK && !strcmp(f.mons[b].nickname, "Pippo"), "soprannome");
    CHECK(f.mons[b].flags & FARM_MON_NICKNAMED, "flag del soprannome");
    CHECK(farm_rename(&f, &GD, b, "Àé ♂!") == ACT_OK, "accenti e simboli Gen3");
    CHECK(farm_rename(&f, &GD, b, "日本") == ACT_BAD_NAME, "caratteri fuori dal set");
    CHECK(farm_rename(&f, &GD, b, "Abcdefghijk") == ACT_BAD_NAME, "11 caratteri");
    CHECK(farm_rename(&f, &GD, b, "Abcdefghij") == ACT_OK, "10 caratteri");
    CHECK(farm_rename(&f, &GD, b, "") == ACT_OK && !strcmp(f.mons[b].nickname, "Bidoof") &&
              !(f.mons[b].flags & FARM_MON_NICKNAMED), "nome della specie");
    f.mons[b].origin = MON_BANK;
    CHECK(farm_rename(&f, &GD, b, "Pippo") == ACT_NOT_INTERNAL, "Pokemon della banca");
    uint8_t enc[10];
    char back[64];
    CHECK(gen3_text_encode("Àé ♂!", enc, 10), "codifica");
    gen3_text_decode(enc, 10, back, sizeof(back));
    CHECK(!strcmp(back, "Àé ♂!"), "andata e ritorno: %s", back);
    farm_set_favorite(&f, b, true);
    CHECK(f.mons[b].flags & FARM_MON_FAVORITE, "preferito");
    farm_free(&f);
}

static void test_files(void) {
    printf("file della partita\n");
    char path[300], tmp[310];
    snprintf(path, sizeof(path), "%s/farmtest.pkf", TMP);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    remove(path);
    remove(tmp);

    farm f, g;
    farm_status st = farm_load(&g, &FD, path);
    CHECK(st == FARM_NEW, "file assente: %s", farm_status_str(st));

    rich_farm(&f, T0);
    sim_advance(&f, &FD, &GD, T0 + 2000, NULL);
    f.money = 123456789012LL;
    f.reputation = 4;
    CHECK(farm_save(&f, &FD, path), "salvataggio");
    st = farm_load(&g, &FD, path);
    CHECK(st == FARM_OK && same_state(&f, &g), "rilettura: %s", farm_status_str(st));
    CHECK(g.money == 123456789012LL && g.reputation == 4, "denaro e reputazione");
    farm_free(&g);

    size_t n;
    uint8_t *orig = savefile_read(path, &n);
    uint8_t *bad = malloc(n + 64);

    // Un byte cambiato: il CRC non torna, il file resta com'e'.
    memcpy(bad, orig, n);
    bad[n / 2] ^= 0x40;
    write_raw(path, bad, n);
    st = farm_load(&g, &FD, path);
    CHECK(st == FARM_ERR_CORRUPT, "byte cambiato: %s", farm_status_str(st));
    size_t n2;
    uint8_t *after = savefile_read(path, &n2);
    CHECK(after && n2 == n && !memcmp(after, bad, n), "il file danneggiato e' stato toccato");
    free(after);

    // File troncato (scrittura interrotta senza savefile_write).
    write_raw(path, orig, n - 7);
    CHECK(farm_load(&g, &FD, path) == FARM_ERR_CORRUPT, "file troncato");
    write_raw(path, orig, 20);
    CHECK(farm_load(&g, &FD, path) == FARM_ERR_CORRUPT, "solo header");

    // Versione piu' nuova.
    memcpy(bad, orig, n);
    wr16(bad + 8, FARM_VERSION + 1);
    write_raw(path, bad, n);
    CHECK(farm_load(&g, &FD, path) == FARM_ERR_VERSION, "versione futura");

    // Sezione sconosciuta in coda: si salta.
    memcpy(bad, orig, n);
    memcpy(bad + n, "ZZZZ", 4);
    wr32(bad + n + 4, 8);
    memset(bad + n + 8, 0xAB, 8);
    size_t nn = n + 16;
    wr32(bad + 16, (uint32_t)(nn - 32));
    wr32(bad + 12, crc32_buf(bad + 32, nn - 32));
    write_raw(path, bad, nn);
    st = farm_load(&g, &FD, path);
    CHECK(st == FARM_OK && same_state(&f, &g), "sezione sconosciuta: %s", farm_status_str(st));
    if (st == FARM_OK) farm_free(&g);

    // Interruzione fra la rimozione del vecchio file e la rinomina del nuovo.
    remove(path);
    write_raw(tmp, orig, n);
    st = farm_load(&g, &FD, path);
    CHECK(st == FARM_OK && same_state(&f, &g), "recupero del .tmp: %s", farm_status_str(st));
    if (st == FARM_OK) farm_free(&g);
    CHECK(!savefile_exists(tmp), ".tmp rimasto");

    // .tmp incompleto accanto all'originale: vince l'originale.
    write_raw(path, orig, n);
    write_raw(tmp, orig, n / 3);
    st = farm_load(&g, &FD, path);
    CHECK(st == FARM_OK && same_state(&f, &g), "originale con .tmp avanzato: %s", farm_status_str(st));
    if (st == FARM_OK) farm_free(&g);

    free(bad);
    free(orig);
    remove(path);
    remove(tmp);
    farm_free(&f);
}


// --- Agenzia, congedo e piani di turno (fase 3, blocco 2) ------------------------

static uint16_t *BST;
static unsigned BST_N;
static bool BST_ROM;

// BST dalla ROM se c'e' (variabile FARMTEST_ROM), altrimenti una tabella sintetica.
static void load_bst(void) {
    BST_N = GD.species_count;
    BST = calloc(BST_N, sizeof(uint16_t));
    const char *path = getenv("FARMTEST_ROM");
    gbarom rom;
    if (path && gbarom_open(&rom, path)) {
        for (unsigned id = 1; id < BST_N; id++) {
            gbarom_breeding b;
            if (!gbarom_species_breeding(&rom, id, &b)) continue;
            unsigned sum = 0;
            for (int k = 0; k < 6; k++) sum += b.base[k];
            BST[id] = (uint16_t)sum;
        }
        gbarom_close(&rom);
        BST_ROM = true;
    } else {
        for (unsigned id = 1; id < BST_N; id++) BST[id] = (uint16_t)(200 + (id * 37u) % 500);
    }
    printf("  BST %s\n", BST_ROM ? "dalla ROM" : "sintetici (FARMTEST_ROM non impostata)");
}

static void test_agency(void) {
    printf("agenzia\n");
    roster_pool pool;
    CHECK(roster_pool_build(&pool, &GD, &FD, BST, BST_N), "roster_pool_build");
    CHECK(FD.legend_count >= 92, "%u leggendari, %u nomi sconosciuti", FD.legend_count, FD.legend_unknown);
    CHECK(FD.legend_unknown == 0, "%u nomi di leggendari sconosciuti", FD.legend_unknown);
    unsigned total = 0;
    for (int t = 0; t < TIER_COUNT; t++) {
        printf("  %-10s %u specie\n", roster_tier_name((roster_tier)t), pool.n[t]);
        CHECK(pool.n[t] > 0, "fascia %d vuota", t);
        total += pool.n[t];
        for (unsigned k = 0; k < pool.n[t]; k++) {
            unsigned id = pool.ids[t][k];
            CHECK(!fd_is_legend(&FD, id), "leggendario %s in vendita", GD.species[id].name);
            CHECK(roster_tier_of(BST[id]) == t, "%s nella fascia sbagliata", GD.species[id].name);
            // Forma base: nessuna specie con ID minore ha lo stesso numero.
            for (unsigned j = 1; j < id; j++)
                if (GD.species[j].dex == GD.species[id].dex) {
                    CHECK(false, "%s non e' la forma base", GD.species[id].name);
                    break;
                }
        }
    }
    CHECK(total > 300, "solo %u specie in vendita", total);
    unsigned mewtwo = species_id("Mewtwo");
    CHECK(mewtwo && fd_is_legend(&FD, mewtwo), "Mewtwo non e' leggendario");

    // Prezzi.
    CHECK(roster_price(399, 30, false) <= 1500 && roster_price(180, 5, false) >= 300, "prezzi comuni");
    CHECK(roster_price(580, 5, false) >= 80000 && roster_price(720, 30, false) <= 150000, "prezzi rarissimi");
    CHECK(roster_price(450, 10, true) == 5 * roster_price(450, 10, false), "cromatico x5");
    CHECK(roster_price(450, 30, false) > roster_price(450, 5, false), "il livello non conta");

    // Offerte: deterministiche, distribuite per fascia, fasce bloccate escluse.
    farm_offer a[ROSTER_OFFERS], b[ROSTER_OFFERS];
    roster_offers_for_day(&pool, 2026, 6, 10, 10, ROSTER_OFFERS, a);
    roster_offers_for_day(&pool, 2026, 6, 10, 10, ROSTER_OFFERS, b);
    CHECK(!memcmp(a, b, sizeof(a)), "offerte non deterministiche");
    roster_offers_for_day(&pool, 2026, 6, 11, 10, ROSTER_OFFERS, b);
    CHECK(memcmp(a, b, sizeof(a)), "stesse offerte in due giorni");
    unsigned tiers[TIER_COUNT] = {0}, shiny = 0, n = 0, locked = 0;
    bool range_ok = true, level_ok = true;
    for (int day = 0; day < 4000; day++) {
        sim_date d;
        sim_date_from_minutes(T0 + (int64_t)day * SIM_MINUTES_PER_DAY, &d);
        roster_offers_for_day(&pool, d.year, d.month, d.day, 10, ROSTER_OFFERS, a);
        for (int k = 0; k < ROSTER_OFFERS; k++, n++) {
            int t = roster_tier_of(BST[a[k].species]);
            tiers[t]++;
            shiny += a[k].shiny;
            if (a[k].level < ROSTER_LEVEL_MIN || a[k].level > ROSTER_LEVEL_MAX) level_ok = false;
            if (a[k].price != roster_price(BST[a[k].species], a[k].level, a[k].shiny)) range_ok = false;
            for (int s = 0; s < 6; s++)
                if (a[k].ivs[s] > 31) range_ok = false;
        }
        roster_offers_for_day(&pool, d.year, d.month, d.day, 0, ROSTER_OFFERS, b);
        for (int k = 0; k < ROSTER_OFFERS; k++) locked += roster_tier_of(BST[b[k].species]) != TIER_COMMON;
    }
    static const double WANT[TIER_COUNT] = {70, 22, 7, 1};
    for (int t = 0; t < TIER_COUNT; t++) {
        double pct = 100.0 * tiers[t] / n;
        printf("  %-10s %.2f%%\n", roster_tier_name((roster_tier)t), pct);
        CHECK(fabs(pct - WANT[t]) < WANT[t] * 0.2 + 0.3, "fascia %d al %.2f%%", t, pct);
    }
    double sp = 100.0 * shiny / n;
    printf("  cromatici %.2f%%\n", sp);
    CHECK(fabs(sp - 1.0) < 0.35, "cromatici al %.2f%%", sp);
    CHECK(level_ok && range_ok, "livelli, prezzi o IV fuori misura");
    CHECK(!locked, "%u offerte di fasce bloccate a reputazione 0", locked);

    // Offerte salvate nella partita: fisse per il giorno.
    farm f;
    farm_new(&f, &FD, &GD, T0);
    CHECK(f.agency_day == -1 && !f.offer_count, "agenzia mai aperta");
    roster_refresh(&f, &pool);
    CHECK(f.offer_count == ROSTER_OFFERS && f.agency_day == T0 / SIM_MINUTES_PER_DAY, "prime offerte");
    memcpy(a, f.offers, sizeof(a));
    f.offers[1].taken = true;
    sim_advance(&f, &FD, &GD, T0 + 600, NULL);
    roster_refresh(&f, &pool);
    CHECK(f.offers[1].taken && f.offers[0].pid == a[0].pid, "le offerte sono cambiate nello stesso giorno");
    sim_advance(&f, &FD, &GD, T0 + SIM_MINUTES_PER_DAY, NULL);
    roster_refresh(&f, &pool);
    CHECK(!f.offers[1].taken && f.offers[0].pid != a[0].pid, "offerte del giorno dopo");

    // Assunzione.
    f.money = 0;
    CHECK(roster_hire(&f, &FD, &GD, 9, NULL) == HIRE_BAD_OFFER, "offerta inesistente");
    CHECK(roster_hire(&f, &FD, &GD, 0, NULL) == HIRE_NO_MONEY, "senza soldi");
    f.money = 10000000;
    f.offers[0].shiny = true;
    unsigned before = f.mon_count;
    int m = -1;
    CHECK(roster_hire(&f, &FD, &GD, 0, &m) == HIRE_OK, "assunzione");
    CHECK(f.mon_count == before + 1 && m == (int)before, "Pokemon non aggiunto");
    CHECK(f.money == 10000000 - (int64_t)f.offers[0].price, "prezzo non pagato");
    CHECK(f.mons[m].species == f.offers[0].species && f.mons[m].level == f.offers[0].level &&
              f.mons[m].pid == f.offers[0].pid && (f.mons[m].flags & FARM_MON_SHINY),
          "dati del Pokemon assunto");
    CHECK(roster_hire(&f, &FD, &GD, 0, NULL) == HIRE_TAKEN, "assunto due volte");
    static const uint8_t IV0[6] = {0};
    while (farm_beds_used(&f) < farm_beds(&f, &FD)) farm_add_internal(&f, &GD, f.offers[2].species, 5, 77, IV0);
    CHECK(roster_hire(&f, &FD, &GD, 1, NULL) == HIRE_NO_BED, "Dormitorio pieno");

    // Congedo.
    int bid = mon_by_name(&f, "Bidoof");
    farm_job_add(&f, f.mons[bid].pid, f.mons[bid].otid, P("orto"), 1000);
    farm_set_favorite(&f, (unsigned)bid, true);
    CHECK(roster_dismiss(&f, &FD, &pool, (unsigned)bid, NULL) == DISMISS_FAVORITE, "congedo di un preferito");
    farm_set_favorite(&f, (unsigned)bid, false);
    f.mons[bid].origin = MON_BANK;
    CHECK(roster_dismiss(&f, &FD, &pool, (unsigned)bid, NULL) == DISMISS_NOT_INTERNAL, "congedo di uno della banca");
    f.mons[bid].origin = MON_INTERNAL;
    CHECK(roster_dismiss(&f, &FD, &pool, 999, NULL) == DISMISS_BAD, "indice non valido");
    uint32_t bid_id = f.mons[bid].id;
    unsigned bspecies = f.mons[bid].species, blevel = f.mons[bid].level;
    int64_t money = f.money;
    before = f.mon_count;
    roster_dismiss_gain g;
    CHECK(roster_dismiss(&f, &FD, &pool, (unsigned)bid, &g) == DISMISS_OK, "congedo");
    CHECK(f.mon_count == before - 1 && farm_mon_find(&f, bid_id) < 0, "il Pokemon e' ancora in fattoria");
    CHECK(g.money == roster_price(BST[bspecies], blevel, false) * ROSTER_DISMISS_PERCENT / 100 &&
              f.money == money + g.money,
          "denaro del congedo");
    CHECK(g.res >= 0 && FD.res[g.res].place == P("orto") && FD.res[g.res].level <= f.places[P("orto")].level &&
              g.qty == ROSTER_DISMISS_QTY,
          "risorsa del congedo");
    CHECK(farm_stock_count(&f.stock, g.res) >= ROSTER_DISMISS_QTY, "risorsa non nel magazzino");
    // Senza mestiere: solo denaro.
    int last = (int)f.mon_count - 1;
    CHECK(roster_dismiss(&f, &FD, &pool, (unsigned)last, &g) == DISMISS_OK && g.res == -1 && !g.qty,
          "congedo senza mestiere");
    farm_free(&f);
    roster_pool_free(&pool);
}

static void plan_farm(farm *f) {
    rich_farm(f, T0);
    // Piano 0 (alle 20): Sneasel e Roggenrola in Miniera, Combee a riposo.
    // Piano 1 (alle 6): com'e' adesso.
    farm_plan_store(f, 1, "Giorno", 6);
    int c = mon_by_name(f, "Combee");
    farm_unassign(f, (unsigned)c);
    farm_plan_store(f, 0, "Notte", 20);
    farm_plan_apply(f, &FD, 1);
}

static void test_plans(void) {
    printf("piani di turno\n");
    farm f;
    plan_farm(&f);
    int c = mon_by_name(&f, "Combee");
    CHECK(f.mons[c].place == P("bosco"), "il piano del giorno non ha rimesso Combee");
    CHECK(!farm_plan_store(&f, FARM_PLANS, "x", 1) && !farm_plan_store(&f, 0, "x", 24), "piano non valido accettato");
    CHECK(!strcmp(f.plans[0].name, "Notte") && f.plans[0].hour == 20 && f.plans[1].count == 5, "piani salvati");

    // Un giorno: alle 20 la notte, alle 6 il giorno.
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 13 * 60, &rep); // 21:00
    CHECK(rep.plans_applied == 1 && !rep.plan_missing && f.mons[c].place < 0, "piano delle 20");
    sim_advance(&f, &FD, &GD, T0 + 23 * 60, &rep); // 7:00
    CHECK(rep.plans_applied == 1 && f.mons[c].place == P("bosco"), "piano delle 6");
    sim_advance(&f, &FD, &GD, T0 + 3 * SIM_MINUTES_PER_DAY, &rep); // 20, 6, 20, 6
    CHECK(rep.plans_applied == 4, "%u piani fino al terzo giorno", rep.plans_applied);

    // Un Pokemon che non c'e' piu': il suo posto resta vuoto.
    farm_remove_mon(&f, (unsigned)c);
    sim_advance(&f, &FD, &GD, T0 + 3 * SIM_MINUTES_PER_DAY + 23 * 60, &rep);
    CHECK(rep.plan_missing == 1, "%u posti mancanti", rep.plan_missing);
    farm_plan_delete(&f, 0);
    farm_plan_delete(&f, 1);
    sim_advance(&f, &FD, &GD, T0 + 5 * SIM_MINUTES_PER_DAY, &rep);
    CHECK(!rep.plans_applied, "piani cancellati ancora attivi");
    farm_free(&f);

    // Determinismo con i piani, con passi che cadono proprio sulle ore piene.
    farm a, b;
    plan_farm(&a);
    plan_farm(&b);
    int64_t end = T0 + 3 * SIM_MINUTES_PER_DAY + 5;
    sim_advance(&a, &FD, &GD, end, NULL);
    srand(7);
    while (b.last_seen < end) {
        int64_t next = b.last_seen + 1 + rand() % 400;
        if (rand() % 3 == 0) next = (next / 60) * 60; // fine esatta su un'ora piena
        if (next <= b.last_seen) next = b.last_seen + 1;
        if (next > end) next = end;
        sim_advance(&b, &FD, &GD, next, NULL);
        farm t;
        copy_farm(&t, &b);
        farm_free(&b);
        b = t;
    }
    CHECK(same_state(&a, &b), "i piani rompono il determinismo");
    farm_free(&a);
    farm_free(&b);
}

static void test_agency_file(void) {
    printf("agenzia e piani nel file\n");
    roster_pool pool;
    roster_pool_build(&pool, &GD, &FD, BST, BST_N);
    farm f, g;
    plan_farm(&f);
    roster_refresh(&f, &pool);
    f.offers[2].taken = true;
    f.offers[3].shiny = true;
    copy_farm(&g, &f);
    CHECK(same_state(&f, &g), "andata e ritorno");
    CHECK(g.agency_day == f.agency_day && g.offer_count == ROSTER_OFFERS, "giorno dell'agenzia");
    bool same = true;
    for (unsigned k = 0; k < ROSTER_OFFERS; k++) {
        const farm_offer *x = &f.offers[k], *y = &g.offers[k];
        same &= x->species == y->species && x->level == y->level && x->pid == y->pid && x->shiny == y->shiny &&
                x->taken == y->taken && x->price == y->price && !memcmp(x->ivs, y->ivs, 6);
    }
    CHECK(same, "offerte rilette diverse");
    same = true;
    for (unsigned k = 0; k < FARM_PLANS; k++) {
        const farm_plan *x = &f.plans[k], *y = &g.plans[k];
        same &= x->used == y->used && x->hour == y->hour && x->count == y->count && !strcmp(x->name, y->name) &&
                true;
        for (unsigned j = 0; same && j < x->count; j++)
            same &= x->e[j].mon == y->e[j].mon && x->e[j].place == y->e[j].place && x->e[j].slot == y->e[j].slot;
    }
    CHECK(same, "piani riletti diversi");
    farm_free(&f);
    farm_free(&g);
    roster_pool_free(&pool);
}

int main(int argc, char **argv) {
    const char *fdir = argc > 1 ? argv[1] : "../romfs/data/fattoria";
    const char *udir = argc > 2 ? argv[2] : "../romfs/data/unbound";
    snprintf(TMP, sizeof(TMP), "%s", argc > 3 ? argv[3] : "/tmp");
    if (!gamedata_load(&GD, udir)) {
        printf("dati di Unbound non trovati in %s\n", udir);
        return 2;
    }
    if (!farmdata_load(&FD, fdir, &GD)) {
        printf("dati della fattoria: %s\n", FD.error[0] ? FD.error : fdir);
        return 2;
    }
    T0 = sim_minutes_from_date(2026, 6, 10, 8, 0);

    test_data();
    test_calendar();
    test_weather();
    test_new_farm();
    test_production();
    test_lab();
    test_clock_and_cap();
    test_determinism();
    test_weeks();
    test_traits_and_tastes();
    test_bonuses();
    test_pairs();
    test_health();
    test_dorm_and_names();
    test_files();
    load_bst();
    test_agency();
    test_plans();
    test_agency_file();
    free(BST);

    printf("%s: %d controlli, %d falliti\n", g_fail ? "FALLITO" : "OK", g_checks, g_fail);
    farmdata_free(&FD);
    gamedata_free(&GD);
    return g_fail ? 1 : 0;
}
