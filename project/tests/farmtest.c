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
    CHECK(farm_job_level(0) == 1 && farm_job_level(600) == 2 && farm_job_level(500 * 60) == 10, "livelli del mestiere");
    farm_free(&f);
}

static void test_production(void) {
    printf("produzione\n");
    farm f;
    farm_new(&f, &FD, &GD, T0); // 10 giugno, ore 8
    int b = mon_by_name(&f, "Bidoof");
    sim_date d;
    sim_date_from_minutes(T0 + 1, &d);
    sim_weather w = sim_weather_for(d.year, d.month, d.day);
    // Bidoof (Normale) nell'Orto: niente tipo favorito, livello 5, Prudente (+Dif. Sp., la
    // statistica dell'Orto), IV 15, Bacche d'estate x1,25; il meteo tocca solo il temporale.
    double rate = 2.0 * 0.55 * 1.1 * (1 + 15 / 310.0) * 1.25 * (w == WEATHER_STORM ? 0.9 : 1.0);
    CHECK(fabs(sim_mon_rate(&f, &FD, &GD, (unsigned)b, T0 + 1) - rate) < 1e-4, "resa %.4f attesa %.4f",
          sim_mon_rate(&f, &FD, &GD, (unsigned)b, T0 + 1), rate);
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 10 * 60, &rep); // fino alle 18: sempre giorno, energia sopra 50
    uint32_t got = farm_stock_count(&f.places[P("orto")].deposit, R("bacche"));
    CHECK(rep.simulated == 600, "%lld minuti", (long long)rep.simulated);
    CHECK(got == (uint32_t)floor(rate * 10 + 1e-6), "%u Bacche in 10 ore, attese %.2f", got, rate * 10);
    CHECK(rep.produced[R("bacche")] == got, "report");
    CHECK(fabsf(f.mons[b].energy - 60.0f) < 0.01f, "energia %.3f dopo 10 ore", f.mons[b].energy);
    CHECK(f.mons[b].work_min == 600 && farm_job_minutes(&f, f.mons[b].pid, f.mons[b].otid, P("orto")) == 600,
          "mestiere");
    // Gli altri due sono liberi: riposano gia' a energia piena.
    CHECK(f.mons[mon_by_name(&f, "Combee")].energy == 100.0f, "riposo");

    // Due giorni: il deposito (24 al livello 1) si riempie e si ferma.
    sim_advance(&f, &FD, &GD, T0 + 3 * SIM_MINUTES_PER_DAY, &rep);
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
            CHECK(farm_job_minutes(&f, m->pid, m->otid, m->place) == m->work_min, "mestiere di %s",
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
    test_files();

    printf("%s: %d controlli, %d falliti\n", g_fail ? "FALLITO" : "OK", g_checks, g_fail);
    farmdata_free(&FD);
    gamedata_free(&GD);
    return g_fail ? 1 : 0;
}
