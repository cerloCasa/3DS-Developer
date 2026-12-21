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
#include "farm_bank.h"
#include "exchange.h"
#include "market.h"
#include "mail.h"
#include "orders.h"
#include "gazette.h"
#include "build.h"
#include "decor.h"
#include "lab.h"
#include "services.h"
#include "town.h"
#include "trade.h"
#include "farmdata.h"
#include "incident.h"
#include "diary.h"
#include "stats.h"
#include "guide.h"
#include "legacy.h"
#include "story.h"
#include "festival.h"
#include "summary.h"
#include "gamedata.h"
#include "gbarom.h"
#include "gen3text.h"
#include "farmrom.h"
#include "nursery.h"
#include "aura.h"
#include "away.h"
#include "pkedit.h"
#include "roster.h"
#include "savefile.h"
#include "sim.h"
#include "unbound.h"
#include "vacation.h"
#include "notify.h"
#include "minigame.h"
#include "lists.h"
#include "events.h"
#include "endday.h"
#include "autoassign.h"
#include "placeinfo.h"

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
static uint8_t INC_CHANCE; // probabilita' degli imprevisti di fattoria.ini (nei test sono spenti)
static unsigned GOAL_COUNT; // obiettivi di obiettivi.tsv (spenti tranne nel test del Diario)
static unsigned GUIDE_COUNT; // compiti di guida.tsv (spenti: con la guida gli ordini sono facili e danno ₽)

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
    // Ogni prodotto non grezzo si puo' fare in qualche laboratorio (i Semi rari li vende solo il venditore).
    for (unsigned i = 0; i < FD.res_count; i++) {
        if (FD.res[i].cat == RES_RAW || !strcmp(FD.res[i].key, "semi")) continue;
        const fd_decor *dec = fd_decor_of(&FD, (int)i);
        if (dec && dec->price) continue;                     // decorazioni del Falegname
        if (dec && !strncmp(FD.res[i].key, "ric_", 4)) continue; // ricordi delle feste (premi del Diario)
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
static gbarom ROM;      // aperta per tutto il test se BST_ROM
static farmrom FROM;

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
        ROM = rom;
        BST_ROM = farmrom_load(&FROM, &ROM, &GD);
        if (!BST_ROM) gbarom_close(&ROM);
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
    roster_refresh(&f, &FD, &pool);
    CHECK(f.offer_count == ROSTER_OFFERS && f.agency_day == T0 / SIM_MINUTES_PER_DAY, "prime offerte");
    memcpy(a, f.offers, sizeof(a));
    f.offers[1].taken = true;
    sim_advance(&f, &FD, &GD, T0 + 600, NULL);
    roster_refresh(&f, &FD, &pool);
    CHECK(f.offers[1].taken && f.offers[0].pid == a[0].pid, "le offerte sono cambiate nello stesso giorno");
    sim_advance(&f, &FD, &GD, T0 + SIM_MINUTES_PER_DAY, NULL);
    roster_refresh(&f, &FD, &pool);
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
    roster_refresh(&f, &FD, &pool);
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


// --- Pensione, uova, fossili, Caramelle e pietre (fase 3, blocco 3) -------------------

// Pokemon interno del sesso voluto ('M', 'F' o 0 = qualsiasi).
static int add_mon(farm *f, const char *name, unsigned level, char gender, uint32_t from) {
    static const uint8_t IV[6] = {10, 10, 10, 10, 10, 10};
    unsigned sp = species_id(name);
    for (uint32_t pid = from;; pid += 7) {
        farm_mon tmp = {0};
        tmp.species = (uint16_t)sp;
        tmp.pid = pid;
        if (!gender || farm_mon_gender(&tmp, &GD) == gender) {
            int m = farm_add_internal(f, &GD, (uint16_t)sp, (uint8_t)level, pid, IV);
            farmrom_initial_moves(&FROM, sp, level, f->mons[m].moves);
            return m;
        }
    }
}

static int free_slot(const farm *f, int place) {
    for (unsigned s = 0; s < farm_place_slots(f, &FD, place); s++)
        if (farm_slot_mon(f, place, s) < 0) return (int)s;
    return -1;
}

static void daycare_farm(farm *f, bool knot) {
    farm_new(f, &FD, &GD, T0);
    f->places[P("pensione")].owned = true;
    f->places[P("dormitorio")].level = 5;
    int a = add_mon(f, "Charizard", 36, 'F', 100);
    int b = add_mon(f, "Ditto", 30, 0, 200);
    for (int k = 0; k < 6; k++) f->mons[a].ivs[k] = 31, f->mons[b].ivs[k] = 31;
    farm_assign(f, &FD, (unsigned)a, P("pensione"), 0);
    farm_assign(f, &FD, (unsigned)b, P("pensione"), 1);
    farm_stock_add(&f->stock, R("torta"), 1, 50);
    farm_stock_add(&f->stock, R("pietrastante"), 1, 1);
    farm_give_tool(f, &FD, (unsigned)a, R("pietrastante"));
    if (knot) {
        farm_stock_add(&f->stock, R("filorosso"), 1, 1);
        farm_give_tool(f, &FD, (unsigned)b, R("filorosso"));
    }
    farm_job_add(f, f->mons[a].pid, f->mons[a].otid, P("orto"), farm_job_points_for(9));
}

static void test_farmrom(void) {
    printf("dati della ROM per la fattoria\n");
    unsigned charm = species_id("Charmander"), meleon = species_id("Charmeleon"), izard = species_id("Charizard");
    CHECK(FROM.prevo[meleon] == charm && FROM.prevo[izard] == meleon && !FROM.prevo[charm], "evoluzioni di Charmander");
    CHECK(farmrom_base(&FROM, izard) == charm, "forma base di Charizard");
    CHECK(FROM.egg_cycles[charm] >= 5 && FROM.egg_cycles[charm] <= 40, "cicli di Charmander %u", FROM.egg_cycles[charm]);
    CHECK(farmrom_is_ditto(&FROM, species_id("Ditto")) && !farmrom_is_ditto(&FROM, charm), "Ditto");
    CHECK(farmrom_undiscovered(&FROM, species_id("Mewtwo")) && farmrom_undiscovered(&FROM, species_id("Pichu")),
          "gruppo Sconosciuto");
    uint16_t m[4];
    farmrom_initial_moves(&FROM, charm, 1, m);
    CHECK(m[0] != 0, "Charmander senza mosse al livello 1");
    CHECK(FD.fossil_count == 15 && FD.fossil_unknown == 0, "%u fossili, %u sconosciuti", FD.fossil_count,
          FD.fossil_unknown);
}

static void test_breeding(void) {
    printf("pensione e uova\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int cm = add_mon(&f, "Charmander", 20, 'M', 1), cf = add_mon(&f, "Charmander", 20, 'F', 1);
    int cm2 = add_mon(&f, "Charmander", 20, 'M', 5000), sq = add_mon(&f, "Squirtle", 20, 'F', 1);
    int pg = add_mon(&f, "Pidgey", 20, 'F', 1), dt = add_mon(&f, "Ditto", 20, 0, 1), dt2 = add_mon(&f, "Ditto", 20, 0, 9);
    int mw = add_mon(&f, "Mewtwo", 70, 0, 1), pc = add_mon(&f, "Pichu", 5, 'F', 1);
    struct {
        int a, b;
        breed_check want;
    } cases[] = {
        {cm, cf, BREED_OK}, {cm, cm2, BREED_GENDER}, {cm, sq, BREED_OK}, {cm, pg, BREED_GROUP},
        {cm, dt, BREED_OK}, {dt, dt2, BREED_DITTOS}, {mw, dt, BREED_LEGEND}, {pc, cm, BREED_UNDISCOVERED},
    };
    for (unsigned k = 0; k < sizeof(cases) / sizeof(cases[0]); k++) {
        breed_check got = nursery_compatible(&f, &FD, &GD, (unsigned)cases[k].a, (unsigned)cases[k].b);
        CHECK(got == cases[k].want, "caso %u: %s invece di %s", k, nursery_check_str(got),
              nursery_check_str(cases[k].want));
    }
    CHECK(nursery_egg_species(&f, &FD, &GD, (unsigned)cm, (unsigned)sq) == species_id("Squirtle"), "uovo della madre");
    CHECK(nursery_chain_mult(0) == 1 && nursery_chain_mult(5) == 2 && nursery_chain_mult(15) == 4 &&
              nursery_chain_mult(30) == 6 && nursery_chain_mult(500) == 6,
          "catena delle schiuse");
    // Senza ROM la pensione e' chiusa.
    f.places[P("pensione")].owned = true;
    FD.rom = NULL;
    CHECK(farm_assign(&f, &FD, (unsigned)cm, P("pensione"), 0) == ASSIGN_NO_ROM, "pensione senza ROM");
    FD.rom = &FROM;
    CHECK(farm_assign(&f, &FD, (unsigned)cm, P("pensione"), 2) == ASSIGN_NO_SLOT, "terzo posto al livello 1");
    CHECK(farm_assign(&f, &FD, (unsigned)cm, P("pensione"), 1) == ASSIGN_OK, "posto in pensione");
    farm_free(&f);

    // Una coppia con la Pietrastante: uova ogni 12-24 ore, con la natura della madre.
    daycare_farm(&f, false);
    int mom = mon_by_name(&f, "Charizard");
    unsigned nature = farm_mon_nature(&f.mons[mom]);
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 12 * 60 - 1, &rep);
    CHECK(rep.eggs == 0, "uovo prima di 12 ore");
    sim_advance(&f, &FD, &GD, T0 + 3 * SIM_MINUTES_PER_DAY, &rep);
    unsigned eggs = 0, nat_ok = 0, iv_ok = 0;
    for (unsigned i = 0; i < f.mon_count; i++) {
        const farm_mon *m = &f.mons[i];
        if (!farm_mon_is_egg(m)) continue;
        eggs++;
        nat_ok += farm_mon_nature(m) == nature;
        unsigned perfect = 0;
        for (int k = 0; k < 6; k++) perfect += m->ivs[k] == 31;
        iv_ok += perfect >= 3;
        CHECK(m->species == species_id("Charmander") && m->level == 1 && m->place < 0, "uovo sbagliato");
        CHECK(m->egg_left == FROM.egg_cycles[m->species] * 60u, "ore alla schiusa %u", m->egg_left);
        CHECK(farm_job_level(farm_job_points(&f, m->pid, m->otid, P("orto"))) == 3, "mestiere ereditato");
    }
    printf("  %u uova in 3 giorni\n", eggs);
    CHECK(eggs >= 3 && eggs <= 6, "%u uova in 3 giorni", eggs);
    CHECK(nat_ok == eggs && iv_ok == eggs, "natura %u/%u, IV %u/%u", nat_ok, eggs, iv_ok, eggs);
    CHECK(farm_stock_count(&f.stock, R("torta")) == 50 - eggs, "torte consumate");
    CHECK(f.daycare[0].chain == eggs, "catena %u", f.daycare[0].chain);

    // Schiusa in un posto di lavoro.
    int egg = -1;
    for (unsigned i = 0; i < f.mon_count && egg < 0; i++)
        if (farm_mon_is_egg(&f.mons[i])) egg = (int)i;
    CHECK(farm_feed(&f, &FD, (unsigned)egg, R("torta")) == ACT_EGG, "un uovo mangia");
    CHECK(farm_assign(&f, &FD, (unsigned)egg, P("pensione"), 2) == ASSIGN_NOT_HERE, "uovo in pensione");
    int slot = free_slot(&f, P("orto"));
    CHECK(farm_assign(&f, &FD, (unsigned)egg, P("orto"), (unsigned)slot) == ASSIGN_OK, "uovo nell'Orto");
    uint32_t eid = f.mons[egg].id;
    int64_t hatch = f.last_seen + f.mons[egg].egg_left;
    farm_stock_take(&f.stock, R("torta"), farm_stock_count(&f.stock, R("torta"))); // niente piu' uova
    farm_collect_all(&f); // l'Orto pieno non lavora
    sim_advance(&f, &FD, &GD, hatch - 1, &rep);
    egg = farm_mon_find(&f, eid);
    CHECK(farm_mon_is_egg(&f.mons[egg]) && rep.eggs == 0, "schiuso troppo presto o uova senza cibo");
    farm_collect_all(&f);
    sim_advance(&f, &FD, &GD, hatch + 60, &rep);
    const farm_mon *baby = &f.mons[egg];
    CHECK(!farm_mon_is_egg(baby) && rep.hatched == 1, "non si e' schiuso");
    CHECK(baby->moves[0] && baby->friendship >= NURSERY_HATCH_FRIENDSHIP && baby->level == 1, "piccolo appena nato");
    CHECK(baby->work_min > 0, "il piccolo non lavora");
    CHECK(!strcmp(baby->nickname, "Charmander"), "nome %s", baby->nickname);

    // Cambiare un genitore azzera la catena; un letto in meno ferma le uova.
    int d2 = add_mon(&f, "Ditto", 30, 0, 777);
    int ditto = mon_by_name(&f, "Ditto");
    farm_unassign(&f, (unsigned)ditto);
    farm_assign(&f, &FD, (unsigned)d2, P("pensione"), 1);
    farm_stock_add(&f.stock, R("torta"), 1, 50);
    sim_advance(&f, &FD, &GD, f.last_seen + 2, &rep);
    CHECK(f.daycare[0].active && f.daycare[0].chain == 0, "la catena non e' ripartita");
    f.places[P("dormitorio")].level = 1;
    sim_advance(&f, &FD, &GD, f.last_seen + 3 * SIM_MINUTES_PER_DAY, &rep);
    CHECK(rep.eggs == 0, "uova con il Dormitorio pieno");
    farm_free(&f);

    // Filo Rosso: 5 IV dai genitori.
    daycare_farm(&f, true);
    sim_advance(&f, &FD, &GD, T0 + 4 * SIM_MINUTES_PER_DAY, &rep);
    unsigned five = 0;
    eggs = 0;
    for (unsigned i = 0; i < f.mon_count; i++) {
        if (!farm_mon_is_egg(&f.mons[i])) continue;
        unsigned perfect = 0;
        for (int k = 0; k < 6; k++) perfect += f.mons[i].ivs[k] == 31;
        eggs++;
        five += perfect >= 5;
    }
    CHECK(eggs && five == eggs, "Filo Rosso: %u/%u", five, eggs);
    farm_free(&f);

    // Determinismo con pensione e schiuse, salvando e ricaricando.
    farm a, b;
    daycare_farm(&a, false);
    daycare_farm(&b, false);
    for (farm *x = &a; x; x = x == &a ? &b : NULL) {
        int e = add_mon(x, "Charmander", 1, 'M', 55);
        x->mons[e].flags |= FARM_MON_EGG;
        x->mons[e].egg_left = 600;
        farm_assign(x, &FD, (unsigned)e, P("orto"), (unsigned)free_slot(x, P("orto")));
    }
    int64_t end = T0 + 3 * SIM_MINUTES_PER_DAY + 11;
    sim_advance(&a, &FD, &GD, end, &rep);
    CHECK(rep.hatched == 1 && rep.eggs >= 2, "determinismo: %u schiuse, %u uova", rep.hatched, rep.eggs);
    srand(99);
    while (b.last_seen < end) {
        int64_t nx = b.last_seen + 1 + rand() % 500;
        sim_advance(&b, &FD, &GD, nx > end ? end : nx, NULL);
        farm t;
        copy_farm(&t, &b);
        farm_free(&b);
        b = t;
    }
    CHECK(same_state(&a, &b), "la pensione rompe il determinismo");
    farm_free(&a);
    farm_free(&b);
}

static void test_fossils(void) {
    printf("laboratorio fossili\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int lab = P("fossili");
    f.places[lab].owned = true;
    int rec = -1;
    for (unsigned r = 0; r < FD.recipe_count; r++)
        if (FD.recipes[r].place == lab) rec = (int)r;
    CHECK(rec >= 0 && farm_set_choice(&f, &FD, lab, rec), "ricetta del fossile");
    int w = add_mon(&f, "Alakazam", 50, 0, 3);
    farm_assign(&f, &FD, (unsigned)w, lab, 0);
    farm_stock_add(&f.stock, R("fossile"), 1, 2);
    farm_stock_add(&f.stock, R("energia"), 1, 10);
    FD.rom = NULL;
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 60, &rep);
    CHECK(farm_stock_count(&f.stock, R("fossile")) == 2, "senza ROM il fossile e' stato preso");
    FD.rom = &FROM;
    unsigned before = f.mon_count;
    sim_advance(&f, &FD, &GD, T0 + 4 * SIM_MINUTES_PER_DAY, &rep);
    CHECK(rep.fossils >= 1 && f.mon_count == before + rep.fossils, "%u fossili rianimati", rep.fossils);
    const farm_mon *m = &f.mons[before];
    bool listed = false;
    for (unsigned k = 0; k < FD.fossil_count; k++) listed |= FD.fossils[k] == m->species;
    CHECK(listed && m->level == NURSERY_FOSSIL_LEVEL && m->moves[0] && m->origin == MON_INTERNAL,
          "fossile rianimato sbagliato");
    printf("  rianimato %s\n", GD.species[m->species].name);
    // Dormitorio pieno: la partita finita aspetta un letto.
    farm_stock_add(&f.stock, R("fossile"), 1, 1);
    farm_stock_add(&f.stock, R("energia"), 1, 5);
    while (farm_beds_used(&f) < farm_beds(&f, &FD)) add_mon(&f, "Pidgey", 5, 0, 1);
    before = f.mon_count;
    sim_advance(&f, &FD, &GD, T0 + 10 * SIM_MINUTES_PER_DAY, &rep);
    CHECK(rep.fossils == 0 && f.mon_count == before, "fossile senza letto");
    farm_remove_mon(&f, f.mon_count - 1);
    sim_advance(&f, &FD, &GD, f.last_seen + 1, &rep);
    CHECK(rep.fossils == 1, "fossile dopo aver liberato un letto");
    farm_free(&f);
}

static void test_items(void) {
    printf("Caramelle Rare e pietre\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    f.places[P("dormitorio")].level = 5;
    int ch = add_mon(&f, "Charmander", 5, 'M', 1);
    nursery_result res;
    CHECK(nursery_use_candy(&f, &FD, &GD, (unsigned)ch, &res) == ACT_NO_STOCK, "Caramella senza scorte");
    farm_stock_add(&f.stock, R("caramella"), 1, 30);
    // Mosse attese: quelle dei livelli raggiunti, negli slot liberi.
    uint16_t want[4];
    memcpy(want, f.mons[ch].moves, sizeof(want));
    farmrom_learn_levels(&FROM, f.mons[ch].species, 5, 25, want, NULL);
    for (int k = 0; k < 20; k++) CHECK(nursery_use_candy(&f, &FD, &GD, (unsigned)ch, &res) == ACT_OK, "Caramella");
    const farm_mon *m = &f.mons[ch];
    uint8_t g = GD.species[m->species].growth;
    CHECK(m->level == 25 && m->exp == gd_exp_for_level(g, 25), "livello %u dopo 20 Caramelle", m->level);
    CHECK(!memcmp(m->moves, want, sizeof(want)), "mosse imparate con le Caramelle");
    CHECK(farm_stock_count(&f.stock, R("caramella")) == 10, "Caramelle consumate");
    f.mons[ch].level = 100;
    CHECK(nursery_use_candy(&f, &FD, &GD, (unsigned)ch, NULL) == ACT_MAX_LEVEL, "livello 100");
    f.mons[ch].level = 25;
    FD.rom = NULL;
    CHECK(nursery_use_candy(&f, &FD, &GD, (unsigned)ch, NULL) == ACT_NO_ROM, "senza ROM");
    FD.rom = &FROM;

    // Pietre.
    farm_stock_add(&f.stock, R("pietrafocaia"), 1, 3);
    farm_stock_add(&f.stock, R("pietrafolgore"), 1, 3);
    farm_stock_add(&f.stock, R("pietralunare"), 1, 3);
    CHECK(nursery_use_stone(&f, &FD, &GD, (unsigned)ch, R("pietrafocaia"), NULL) == ACT_NO_EFFECT, "Charmander e Pietrafocaia");
    int pk = add_mon(&f, "Pikachu", 20, 0, 1), ev = add_mon(&f, "Eevee", 20, 0, 1), cl = add_mon(&f, "Clefairy", 20, 0, 1);
    farm_rename(&f, &GD, (unsigned)ev, "Fiammetta");
    uint32_t pid = f.mons[pk].pid;
    farm_job_add(&f, pid, f.mons[pk].otid, P("orto"), 5000);
    CHECK(nursery_use_stone(&f, &FD, &GD, (unsigned)pk, R("pietrafolgore"), &res) == ACT_OK, "Pikachu e Pietrafolgore");
    CHECK(!strcmp(GD.species[f.mons[pk].species].name, "Raichu") && !strcmp(f.mons[pk].nickname, "Raichu") &&
              f.mons[pk].level == 20 && f.mons[pk].pid == pid && res.species_from == species_id("Pikachu"),
          "Raichu");
    CHECK(farm_job_points(&f, pid, f.mons[pk].otid, P("orto")) == 5000, "mestiere perso con l'evoluzione");
    CHECK(nursery_use_stone(&f, &FD, &GD, (unsigned)ev, R("pietrafocaia"), NULL) == ACT_OK &&
              !strcmp(GD.species[f.mons[ev].species].name, "Flareon") && !strcmp(f.mons[ev].nickname, "Fiammetta"),
          "Flareon con soprannome");
    CHECK(nursery_use_stone(&f, &FD, &GD, (unsigned)cl, R("pietralunare"), NULL) == ACT_OK &&
              !strcmp(GD.species[f.mons[cl].species].name, "Clefable"),
          "Clefable");
    CHECK(farm_stock_count(&f.stock, R("pietrafocaia")) == 2, "pietra non consumata o consumata due volte");
    CHECK(nursery_use_stone(&f, &FD, &GD, (unsigned)cl, R("caramella"), NULL) == ACT_NO_EFFECT, "Caramella come pietra");

    // In simulazione un interno che sale di livello impara le mosse negli slot liberi.
    int c2 = add_mon(&f, "Charmander", 5, 'M', 31);
    farm_mon *x = &f.mons[c2];
    memset(x->moves, 0, sizeof(x->moves));
    x->moves[0] = 1;
    unsigned lvl = 0;
    const gbarom_learn *ls = FROM.learn + FROM.learn_start[x->species];
    for (unsigned k = 0; k < FROM.learn_count[x->species] && !lvl; k++)
        if (ls[k].level > 5 && ls[k].move != 1) lvl = ls[k].level;
    x->exp = gd_exp_for_level(GD.species[x->species].growth, lvl) - 1;
    x->exp_min = 59;
    farm_assign(&f, &FD, (unsigned)c2, P("orto"), (unsigned)free_slot(&f, P("orto")));
    sim_report rep;
    sim_advance(&f, &FD, &GD, f.last_seen + 1, &rep);
    CHECK(f.mons[c2].level == lvl && rep.moves_learned >= 1 && f.mons[c2].moves[1], "mossa al livello %u", lvl);
    farm_free(&f);
}

static void test_records(void) {
    printf("record: creazione, EXP ed evoluzione\n");
    pke_trainer t = {0};
    t.otid = 0x12345678;
    gen3_text_encode("Rosso", t.ot_name, 7);
    t.language = 2;
    t.game = 4;
    pke_newmon n = {0};
    n.species = (uint16_t)species_id("Charmander");
    n.level = 10;
    n.pid = 0xCAFE1234;
    n.shiny = true;
    for (int k = 0; k < 6; k++) n.ivs[k] = (uint8_t)(k * 5);
    n.hidden_ability = true;
    n.friendship = 120;
    uint8_t rec[58];
    CHECK(pke_create_mon(rec, &GD, &ROM, &t, &n) == PKE_OK, "pke_create_mon");
    pk_mon pm;
    unbound_decode_box(rec, &pm);
    CHECK(pm.species == n.species && pke_level(rec, &GD) == 10 && pke_is_shiny(rec) && !pke_is_egg(rec), "dati");
    CHECK(pm.pid % 25 == n.pid % 25 && (pm.pid & 1) == (n.pid & 1) && pm.hidden_ability, "natura e abilita'");
    CHECK(pke_gender(rec, &GD) == farm_mon_gender(&(farm_mon){.species = n.species, .pid = n.pid}, &GD), "genere");
    bool ivs_ok = true;
    for (int k = 0; k < 6; k++) ivs_ok &= pm.ivs[k] == n.ivs[k];
    CHECK(ivs_ok && pm.friendship == 120, "IV o amicizia");
    uint16_t mv[4];
    pke_moves(rec, mv);
    CHECK(mv[0] != 0, "mosse iniziali");
    n.nickname = "Fiammella";
    uint8_t named[58];
    pke_create_mon(named, &GD, &ROM, &t, &n);
    n.nickname = "Nome troppo lungo";
    CHECK(pke_create_mon(named, &GD, &ROM, &t, &n) == PKE_BAD_ARGS, "soprannome troppo lungo");

    pke_levelup lu;
    uint8_t g = GD.species[n.species].growth;
    CHECK(pke_add_exp(rec, &GD, &ROM, 1, &lu) == PKE_OK && lu.from == 10 && lu.to == 10, "EXP senza livello");
    uint32_t need = gd_exp_for_level(g, 16) - gd_exp_for_level(g, 10) - 1;
    CHECK(pke_add_exp(rec, &GD, &ROM, need, &lu) == PKE_OK && lu.to == 16 && pke_level(rec, &GD) == 16, "EXP fino al 16");
    CHECK(pke_add_exp(rec, &GD, &ROM, 0xFFFFFFFFu, &lu) == PKE_OK && pke_level(rec, &GD) == 100, "EXP al massimo");
    CHECK(pke_add_exp(rec, &GD, &ROM, 5, &lu) == PKE_LIMIT, "oltre il 100");

    CHECK(pke_evolve(rec, &GD, &ROM, species_id("Charizard"), &lu) == PKE_BAD_ARGS, "salto di un'evoluzione");
    CHECK(pke_evolve(rec, &GD, &ROM, species_id("Charmeleon"), &lu) == PKE_OK, "pke_evolve");
    unbound_decode_box(rec, &pm);
    CHECK(pm.species == species_id("Charmeleon") && pke_level(rec, &GD) == 100 && pke_is_shiny(rec), "evoluto");
    CHECK(!strcmp(pm.nickname, "Charmeleon"), "nome dopo l'evoluzione: %s", pm.nickname);
    CHECK(pke_evolve(named, &GD, &ROM, species_id("Charmeleon"), &lu) == PKE_OK, "evoluzione con soprannome");
    unbound_decode_box(named, &pm);
    CHECK(!strcmp(pm.nickname, "Fiammella"), "soprannome perso: %s", pm.nickname);
}


// --- Esplorazioni, soccorso, prestiti e aure (fase 3, blocco 4) ------------------------

static int add_plain(farm *f, const char *name, unsigned level, uint32_t pid) {
    static const uint8_t IV[6] = {15, 15, 15, 15, 15, 15};
    return farm_add_internal(f, &GD, (uint16_t)species_id(name), (uint8_t)level, pid, IV);
}

// Primo giorno dal 10 giugno 2026 con il meteo voluto (alle 12).
static int64_t day_with(sim_weather w) {
    for (int k = 0; k < 400; k++) {
        sim_date d;
        int64_t t = T0 + (int64_t)k * SIM_MINUTES_PER_DAY + 4 * 60;
        sim_date_from_minutes(t, &d);
        if (sim_weather_for(d.year, d.month, d.day) == w) return t;
    }
    printf("meteo %d mai trovato\n", w), exit(2);
}

static void aura_farm(farm *f) {
    farm_new(f, &FD, &GD, T0);
    f->places[P("dormitorio")].level = 5;
    for (unsigned p = 0; p < FD.place_count; p++)
        if (FD.places[p].kind != PLACE_SERVICE) f->places[p].owned = true, f->places[p].level = 3;
    farm_set_choice(f, &FD, P("miniera"), R("minerale"));
    farm_set_choice(f, &FD, P("grotta"), R("minifunghi"));
}

static float rate_of(const farm *f, int m, int64_t t) { return sim_mon_rate(f, &FD, &GD, (unsigned)m, t); }

static void test_auras(void) {
    printf("aure dei leggendari\n");
    CHECK(fd_legend_aura(&FD, species_id("Groudon"))->kind == AURA_SUN, "aura di Groudon");
    CHECK(fd_legend_aura(&FD, species_id("Mewtwo"))->kind == AURA_NONE, "Mewtwo senza aura");
    CHECK(!fd_legend_aura(&FD, species_id("Pikachu")), "Pikachu leggendario");
    const fd_aura *rr = fd_legend_aura(&FD, species_id("Regirock"));
    CHECK(rr->kind == AURA_PLACE && rr->place == P("miniera") && rr->mult == 1.5f, "aura di Regirock");

    farm f;
    aura_farm(&f);
    int w = add_plain(&f, "Geodude", 30, calm_pid(0, 1000));
    farm_assign(&f, &FD, (unsigned)w, P("miniera"), 1);
    int64_t t = T0 + 4 * 60;
    float base = rate_of(&f, w, t);
    int reg = add_plain(&f, "Regirock", 40, 7);
    farm_assign(&f, &FD, (unsigned)reg, P("orto"), 1);
    CHECK(fabs(rate_of(&f, w, t) / base - 1.5f) < 1e-4, "Miniera x1,5 con Regirock: %.3f", rate_of(&f, w, t) / base);
    farm_aura_state au;
    farm_auras(&f, &FD, &au);
    CHECK(au.active_count == 1 && farm_aura_on(&au, AURA_PLACE), "aure attive");
    // Un leggendario a riposo, in pensione o in un uovo non conta.
    farm_unassign(&f, (unsigned)reg);
    CHECK(fabs(rate_of(&f, w, t) - base) < 1e-4, "aura di un leggendario a riposo");
    farm_free(&f);

    // Groudon: sole all'aperto anche quando piove (Fuoco: x1,2 invece di x0,8).
    aura_farm(&f);
    int ch = add_plain(&f, "Charmander", 20, calm_pid(0, 3000));
    farm_assign(&f, &FD, (unsigned)ch, P("orto"), 1);
    int64_t rain = day_with(WEATHER_RAIN);
    base = rate_of(&f, ch, rain);
    int gr = add_plain(&f, "Groudon", 50, 11);
    farm_assign(&f, &FD, (unsigned)gr, P("miniera"), 1);
    CHECK(fabs(rate_of(&f, ch, rain) / base - 1.5f) < 1e-3, "Groudon con la pioggia: %.3f", rate_of(&f, ch, rain) / base);
    int ky = add_plain(&f, "Kyogre", 50, 13);
    farm_assign(&f, &FD, (unsigned)ky, P("miniera"), 2);
    farm_auras(&f, &FD, &au);
    CHECK(au.weather == WEATHER_SUN, "Groudon e Kyogre: vince il primo");
    farm_free(&f);

    // Rayquaza: niente temporali (campo x0,9 tolto).
    aura_farm(&f);
    w = add_plain(&f, "Bidoof", 20, calm_pid(0, 5000));
    farm_assign(&f, &FD, (unsigned)w, P("orto"), 1);
    int64_t storm = day_with(WEATHER_STORM);
    base = rate_of(&f, w, storm);
    int ray = add_plain(&f, "Rayquaza", 50, 17);
    farm_assign(&f, &FD, (unsigned)ray, P("miniera"), 1);
    CHECK(fabs(rate_of(&f, w, storm) * 0.9f / base - 1.0f) < 1e-3, "Rayquaza col temporale");
    farm_free(&f);

    // Celebi: l'Orto d'inverno non perde il 20%.
    aura_farm(&f);
    w = add_plain(&f, "Bidoof", 20, calm_pid(0, 5000));
    farm_assign(&f, &FD, (unsigned)w, P("orto"), 1);
    int64_t winter = sim_minutes_from_date(2027, 1, 12, 12, 0);
    sim_date wd;
    sim_date_from_minutes(winter, &wd);
    base = rate_of(&f, w, winter);
    int ce = add_plain(&f, "Celebi", 50, 19);
    farm_assign(&f, &FD, (unsigned)ce, P("miniera"), 1);
    float want = 1.0f / fd_season_mult(&FD, SEASON_WINTER, P("orto"), R("bacche"));
    CHECK(fabs(rate_of(&f, w, winter) / base - want) < 1e-3, "Celebi d'inverno: %.3f", rate_of(&f, w, winter) / base);
    farm_free(&f);

    // Darkrai: la Grotta e' sempre di notte.
    aura_farm(&f);
    w = add_plain(&f, "Zubat", 20, calm_pid(0, 7000));
    farm_assign(&f, &FD, (unsigned)w, P("grotta"), 0);
    int64_t noon = T0 + 4 * 60, evening = T0 + 13 * 60;
    float at_night = rate_of(&f, w, evening);
    int dk = add_plain(&f, "Darkrai", 50, 23);
    farm_assign(&f, &FD, (unsigned)dk, P("miniera"), 1);
    CHECK(fabs(rate_of(&f, w, noon) / at_night - 1.0f) < 1e-3, "Darkrai: %.3f", rate_of(&f, w, noon) / at_night);
    farm_free(&f);

    // Limite di 3 aure; un leggendario senza aura da' +10% al suo luogo.
    aura_farm(&f);
    const char *legends[] = {"Regirock", "Regice", "Registeel", "Moltres", "Mewtwo"};
    for (unsigned k = 0; k < 5; k++) {
        int m = add_plain(&f, legends[k], 50, 31 + k);
        static const char *const AT[] = {"orto", "lago", "prato", "bosco", "frutteto"};
        CHECK(farm_assign(&f, &FD, (unsigned)m, P(AT[k]), (unsigned)free_slot(&f, P(AT[k]))) == ASSIGN_OK, "%s", legends[k]);
    }
    farm_auras(&f, &FD, &au);
    CHECK(au.active_count == 3 && au.place_mult[P("cratere")] == 1.0f, "Moltres oltre le 3 aure");
    CHECK((au.local_boost >> P("bosco") & 1) && (au.local_boost >> P("frutteto") & 1), "+10%% ai luoghi");
    CHECK(au.place_mult[P("ghiacciaio")] == 1.5f && au.place_mult[P("fucina")] == 1.5f, "aure di Regice e Registeel");
    farm_free(&f);

    // Cresselia (fatica -30%), Ho-Oh (amicizia x2), Mew (un'offerta in piu').
    aura_farm(&f);
    w = add_plain(&f, "Bidoof", 20, calm_pid(0, 5000));
    farm_assign(&f, &FD, (unsigned)w, P("orto"), 1);
    farm g;
    copy_farm(&g, &f);
    int cr = add_plain(&g, "Cresselia", 50, 41), ho = add_plain(&g, "Ho-Oh", 50, 43), mew = add_plain(&g, "Mew", 50, 47);
    farm_assign(&g, &FD, (unsigned)cr, P("miniera"), 1);
    farm_assign(&g, &FD, (unsigned)ho, P("miniera"), 2);
    farm_assign(&g, &FD, (unsigned)mew, P("lago"), 0);
    sim_advance(&f, &FD, &GD, T0 + 60, NULL);
    sim_advance(&g, &FD, &GD, T0 + 60, NULL);
    float drop_f = FARM_ENERGY_MAX - f.mons[w].energy, drop_g = FARM_ENERGY_MAX - g.mons[w].energy;
    CHECK(fabs(drop_g / drop_f - AURA_STAMINA_MULT) < 1e-3, "Cresselia: fatica %.2f contro %.2f", drop_g, drop_f);
    uint32_t fr_f = f.mons[w].friendship * FARM_FRIEND_UNIT + f.mons[w].friend_acc;
    uint32_t fr_g = g.mons[w].friendship * FARM_FRIEND_UNIT + g.mons[w].friend_acc;
    CHECK(fr_g - 70 * FARM_FRIEND_UNIT == 2 * (fr_f - 70 * FARM_FRIEND_UNIT), "Ho-Oh: amicizia %u contro %u", fr_g, fr_f);
    roster_pool pool;
    roster_pool_build(&pool, &GD, &FD, BST, BST_N);
    roster_refresh(&g, &FD, &pool);
    roster_refresh(&f, &FD, &pool);
    CHECK(g.offer_count == ROSTER_OFFERS + 1 && f.offer_count == ROSTER_OFFERS, "Mew all'Agenzia");
    roster_pool_free(&pool);
    farm_free(&f);
    farm_free(&g);
}

static void explore_farm(farm *f) {
    farm_new(f, &FD, &GD, T0);
    f->reputation = 10;
    f->places[P("dormitorio")].level = 5;
}

static int region_of(const char *key) {
    for (unsigned i = 0; i < FD.region_count; i++)
        if (!strcmp(FD.regions[i].key, key)) return (int)i;
    printf("regione %s mancante\n", key), exit(2);
}

static void test_explore(void) {
    printf("esplorazioni\n");
    CHECK(FD.region_count == 5, "%u regioni", FD.region_count);
    farm f;
    explore_farm(&f);
    int forest = region_of("foresta");
    unsigned bid = (unsigned)mon_by_name(&f, "Bidoof"), comb = (unsigned)mon_by_name(&f, "Combee");
    unsigned rog = (unsigned)mon_by_name(&f, "Roggenrola");
    unsigned team[3] = {comb, bid, rog};
    f.reputation = 0;
    CHECK(away_explore(&f, &FD, &GD, forest, 8, team, 2) == AWAY_LOCKED, "regione bloccata");
    f.reputation = 10;
    CHECK(away_explore(&f, &FD, &GD, forest, 5, team, 2) == AWAY_HOURS, "5 ore");
    CHECK(away_explore(&f, &FD, &GD, forest, 8, team, 0) == AWAY_TEAM, "squadra vuota");
    unsigned dup[2] = {comb, comb};
    CHECK(away_explore(&f, &FD, &GD, forest, 8, dup, 2) == AWAY_UNAVAILABLE, "Pokemon ripetuto");
    unsigned only_bid[1] = {bid};
    CHECK(away_explore(&f, &FD, &GD, forest, 8, only_bid, 1) == AWAY_TYPES, "Bidoof nella Foresta");
    CHECK(away_explore(&f, &FD, &GD, forest, 8, team, 2) == AWAY_OK, "partenza");
    CHECK(farm_mon_is_away(&f.mons[comb]) && f.mons[comb].place < 0 && f.mons[bid].place < 0, "in viaggio");
    CHECK(farm_assign(&f, &FD, comb, P("orto"), 1) == ASSIGN_AWAY, "assegnato in viaggio");
    farm_stock_add(&f.stock, R("succo"), 1, 1);
    CHECK(farm_feed(&f, &FD, comb, R("succo")) == ACT_AWAY, "cibo in viaggio");
    CHECK(away_explore(&f, &FD, &GD, forest, 8, team, 2) == AWAY_UNAVAILABLE, "gia' in viaggio");
    // Tre esplorazioni al massimo.
    int bugs[3];
    for (int k = 0; k < 3; k++) bugs[k] = add_plain(&f, "Caterpie", 10, 900 + k);
    for (int k = 0; k < 2; k++) {
        unsigned one[1] = {(unsigned)bugs[k]};
        CHECK(away_explore(&f, &FD, &GD, forest, 4, one, 1) == AWAY_OK, "esplorazione %d", k + 2);
    }
    unsigned last[1] = {(unsigned)bugs[2]};
    CHECK(away_explore(&f, &FD, &GD, forest, 4, last, 1) == AWAY_BUSY, "quarta esplorazione");

    uint32_t before = 0;
    for (unsigned k = 0; k < FD.regions[forest].loot_count; k++)
        before += farm_stock_count(&f.stock, FD.regions[forest].loot[k]);
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 8 * 60, &rep);
    uint32_t after = 0;
    for (unsigned k = 0; k < FD.regions[forest].loot_count; k++)
        after += farm_stock_count(&f.stock, FD.regions[forest].loot[k]);
    printf("  bottino: %u unita' da 3 viaggi\n", rep.loot);
    CHECK(rep.trips == 3 && rep.loot > 0 && after - before == rep.loot, "bottino %u, magazzino +%u", rep.loot,
          after - before);
    CHECK(!farm_mon_is_away(&f.mons[comb]) && f.mons[comb].place < 0, "non e' tornato a riposo");
    CHECK(f.mons[comb].energy < FARM_ENERGY_MAX - 25, "energia in viaggio %.1f", f.mons[comb].energy);
    uint32_t pts = farm_job_points(&f, f.mons[comb].pid, f.mons[comb].otid, FARM_JOB_EXPLORER);
    CHECK(pts == 8 * 60 * FARM_JOB_POINTS_PER_MIN || pts == 8 * 60 * 13, "punti da esploratore %u", pts);
    farm_free(&f);
}

// Pokemon di un tipo (prima specie che lo ha).
static int add_of_type(farm *f, unsigned type, uint32_t pid) {
    for (unsigned id = 1; id < GD.species_count; id++)
        if (GD.species[id].dex && (away_species_types(&GD, id) >> type & 1) && !fd_is_legend(&FD, id)) {
            static const uint8_t IV[6] = {0};
            return farm_add_internal(f, &GD, (uint16_t)id, 20, pid, IV);
        }
    return -1;
}

static void test_rescue(void) {
    printf("missioni di soccorso\n");
    farm f;
    explore_farm(&f);
    f.reputation = 1;
    away_rescue_refresh(&f, &FD);
    unsigned none[1] = {0};
    CHECK(!f.rescue.count && away_rescue_accept(&f, &FD, &GD, none, 1) == AWAY_NO_OFFER, "soccorso con reputazione 1");
    // Una missione di tipo e una di mestiere, cercando i giorni.
    bool seen_type = false, seen_job = false;
    for (int day = 1; day < 60 && !(seen_type && seen_job); day++) {
        farm g;
        explore_farm(&g);
        g.last_seen = T0 + (int64_t)day * SIM_MINUTES_PER_DAY;
        away_rescue_refresh(&g, &FD);
        const farm_rescue r = g.rescue;
        if ((r.kind == RESCUE_TYPE && seen_type) || (r.kind == RESCUE_JOB && seen_job)) {
            farm_free(&g);
            continue;
        }
        unsigned team[2];
        unsigned n = r.count;
        for (unsigned k = 0; k < n; k++) {
            int m = r.kind == RESCUE_TYPE ? add_of_type(&g, r.type, 100 + k) : add_plain(&g, "Machop", 20, 100 + k);
            team[k] = (unsigned)m;
        }
        if (r.kind == RESCUE_JOB) {
            CHECK(away_rescue_accept(&g, &FD, &GD, team, n) == AWAY_REQUIREMENT, "mestiere troppo basso");
            farm_job_add(&g, g.mons[team[0]].pid, g.mons[team[0]].otid, r.place, farm_job_points_for(r.job_level));
        }
        int64_t money = g.money;
        uint32_t stock = r.res >= 0 ? farm_stock_count(&g.stock, r.res) : 0;
        uint32_t exp = g.mons[team[0]].exp;
        uint32_t job = r.kind == RESCUE_JOB ? farm_job_points(&g, g.mons[team[0]].pid, g.mons[team[0]].otid, r.place) : 0;
        CHECK(away_rescue_accept(&g, &FD, &GD, team, n) == AWAY_OK, "missione accettata");
        CHECK(away_rescue_accept(&g, &FD, &GD, team, n) == AWAY_TAKEN, "missione accettata due volte");
        sim_report rep;
        sim_advance(&g, &FD, &GD, g.last_seen + r.hours * 60, &rep);
        // Il premio arriva per posta: i punti reputazione subito.
        CHECK(rep.rescues == 1 && g.money == money && g.rep_points == r.rep, "premio del soccorso");
        int letter = -1;
        for (unsigned k = 0; k < g.mail_count; k++)
            if (g.mail[k].kind == MAIL_RESCUE) letter = (int)k;
        CHECK(letter >= 0 && mail_has_prize(&g.mail[letter]) && g.mail[letter].money == r.money, "lettera del soccorso");
        CHECK(letter >= 0 && mail_claim(&g, &FD, &GD, (unsigned)letter, NULL) == MAIL_CLAIM_OK && g.money == money + r.money,
              "premio ritirato");
        CHECK(r.res < 0 || farm_stock_count(&g.stock, r.res) == stock + r.qty, "prodotto del soccorso");
        CHECK(letter >= 0 && mail_claim(&g, &FD, &GD, (unsigned)letter, NULL) == MAIL_CLAIM_NOTHING, "ritirato due volte");
        CHECK(g.mons[team[0]].exp > exp, "nessuna EXP in missione");
        if (r.kind == RESCUE_JOB)
            CHECK(farm_job_points(&g, g.mons[team[0]].pid, g.mons[team[0]].otid, r.place) > job, "mestiere fermo");
        seen_type |= r.kind == RESCUE_TYPE;
        seen_job |= r.kind == RESCUE_JOB;
        farm_free(&g);
    }
    CHECK(seen_type && seen_job, "missioni trovate: tipo %d, mestiere %d", seen_type, seen_job);
    farm_free(&f);
}

static void test_loans(void) {
    printf("prestiti\n");
    roster_pool pool;
    roster_pool_build(&pool, &GD, &FD, BST, BST_N);
    farm f;
    explore_farm(&f);
    f.places[P("miniera")].owned = true;
    unsigned offers = 0, days = 0;
    int64_t first = -1;
    for (int day = 0; day < 200; day++) {
        f.last_seen = T0 + (int64_t)day * SIM_MINUTES_PER_DAY;
        roster_loan_refresh(&f, &FD, &pool);
        days++;
        if (f.loan.species) {
            offers++;
            if (first < 0) first = f.last_seen;
            CHECK(f.loan.level >= 40 && f.loan.level <= 70 && f.loan.job_level >= 5 && f.loan.job_level <= 9, "prestito");
            CHECK((f.loan.money > 0) != (f.loan.res >= 0 && f.loan.qty > 0), "prezzo del prestito");
            CHECK(f.places[f.loan.place].owned, "mestiere in un luogo non posseduto");
        }
    }
    printf("  %u offerte in %u giorni\n", offers, days);
    CHECK(offers > days / 4 && offers < days * 3 / 5, "%u prestiti in %u giorni", offers, days);

    f.last_seen = first;
    f.loan.day = -1;
    roster_loan_refresh(&f, &FD, &pool);
    f.money = 0;
    f.loan.money = 1000, f.loan.res = -1; // prezzo in ₽ per il test
    CHECK(roster_loan_accept(&f, &FD, &GD, NULL) == LOAN_NO_MONEY, "prestito senza soldi");
    f.money = 5000;
    unsigned beds = farm_beds_used(&f);
    int m = -1;
    CHECK(roster_loan_accept(&f, &FD, &GD, &m) == LOAN_OK && f.money == 4000, "prestito");
    CHECK(roster_loan_accept(&f, &FD, &GD, NULL) == LOAN_TAKEN, "prestito preso due volte");
    const farm_mon *x = &f.mons[m];
    CHECK(x->origin == MON_LOAN && farm_beds_used(&f) == beds, "il prestito occupa un letto");
    CHECK(farm_job_level(farm_job_points(&f, x->pid, x->otid, f.loan.place)) == f.loan.job_level, "mestiere del prestito");
    CHECK(x->loan_until == first + f.loan.hours * 60, "scadenza del prestito");
    roster_pool p2 = pool;
    (void)p2;
    farm_free(&f);

    // Lavora senza EXP, non si congeda, non va in pensione, torna dal proprietario.
    explore_farm(&f);
    f.places[P("miniera")].owned = true;
    f.places[P("pensione")].owned = true;
    f.last_seen = first;
    f.money = 1000000;
    farm_stock_add(&f.stock, f.loan.res >= 0 ? f.loan.res : 0, 1, 0);
    roster_loan_refresh(&f, &FD, &pool);
    f.loan.res = -1, f.loan.money = 100;
    roster_loan_accept(&f, &FD, &GD, &m);
    uint32_t id = f.mons[m].id, exp = f.mons[m].exp;
    int64_t until = f.mons[m].loan_until;
    int place = f.loan.place;
    CHECK(farm_assign(&f, &FD, (unsigned)m, P("pensione"), 0) == ASSIGN_NOT_HERE, "prestito in pensione");
    CHECK(roster_dismiss(&f, &FD, &pool, (unsigned)m, NULL) == DISMISS_NOT_INTERNAL, "prestito congedato");
    CHECK(farm_assign(&f, &FD, (unsigned)m, place, (unsigned)free_slot(&f, place)) == ASSIGN_OK, "prestito al lavoro");
    unsigned team[1] = {(unsigned)m};
    CHECK(away_explore(&f, &FD, &GD, region_of("foresta"), 4, team, 1) == AWAY_UNAVAILABLE, "prestito in esplorazione");
    sim_report rep;
    sim_advance(&f, &FD, &GD, until - 1, &rep);
    m = farm_mon_find(&f, id);
    CHECK(m >= 0 && f.mons[m].exp == exp && f.mons[m].work_min > 0, "il prestito prende EXP o non lavora");
    sim_advance(&f, &FD, &GD, until, &rep);
    CHECK(farm_mon_find(&f, id) < 0 && rep.loans_ended == 1, "il prestito non e' tornato");
    farm_free(&f);
    roster_pool_free(&pool);
}

static void test_gifts_and_file(void) {
    printf("regali e viaggi nel file\n");
    farm f;
    explore_farm(&f);
    f.gifts[0] = (farm_gift){GIFT_EGG, (uint16_t)species_id("Oddish"), 1, 1234, {1, 2, 3, 4, 5, 6}, T0 + 24 * 60};
    f.gifts[1] = (farm_gift){GIFT_WILD, (uint16_t)species_id("Caterpie"), 12, 99, {6, 5, 4, 3, 2, 1}, T0 + 60};
    f.rep_points = 7;
    unsigned team[2] = {(unsigned)mon_by_name(&f, "Combee"), (unsigned)mon_by_name(&f, "Bidoof")};
    away_explore(&f, &FD, &GD, region_of("foresta"), 24, team, 2);
    f.reputation = 4;
    away_rescue_refresh(&f, &FD);
    farm g;
    copy_farm(&g, &f);
    CHECK(same_state(&f, &g) && g.rep_points == 7 && g.trips[0].kind == TRIP_EXPLORE && g.gifts[1].level == 12 &&
              g.rescue.day == f.rescue.day && farm_mon_is_away(&g.mons[team[0]]),
          "viaggi, regali e offerte nel file");
    farm_free(&g);
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 61, &rep);
    CHECK(f.gifts[1].kind == GIFT_NONE && rep.gifts_lost == 1, "regalo non scaduto");
    {
        // Anche senza ROM (le mosse vengono da li', l'uovo no).
        int m = -1;
        CHECK(away_gift_accept(&f, &FD, &GD, 0, &m) == ACT_OK && farm_mon_is_egg(&f.mons[m]) &&
                  f.mons[m].species == species_id("Oddish") && f.mons[m].egg_left > 0,
              "uovo accolto");
        CHECK(f.gifts[0].kind == GIFT_NONE, "regalo rimasto");
    }
    // Determinismo con un viaggio in corso, salvando e ricaricando.
    farm a, b;
    explore_farm(&a);
    explore_farm(&b);
    for (farm *x = &a; x; x = x == &a ? &b : NULL) {
        unsigned t2[2] = {(unsigned)mon_by_name(x, "Combee"), (unsigned)mon_by_name(x, "Roggenrola")};
        away_explore(x, &FD, &GD, region_of("foresta"), 24, t2, 2);
    }
    int64_t end = T0 + 2 * SIM_MINUTES_PER_DAY;
    sim_advance(&a, &FD, &GD, end, NULL);
    srand(5);
    while (b.last_seen < end) {
        int64_t nx = b.last_seen + 1 + rand() % 300;
        sim_advance(&b, &FD, &GD, nx > end ? end : nx, NULL);
        farm t;
        copy_farm(&t, &b);
        farm_free(&b);
        b = t;
    }
    CHECK(same_state(&a, &b), "i viaggi rompono il determinismo");
    farm_free(&a);
    farm_free(&b);
    farm_free(&f);
}


// --- Fase 4: scambi con la banca ---------------------------------------------------------

static char FB_BANK[300], FB_FARM[300], FB_JRN[300], FB_FOREIGN[300], FB_BAK[300];

static void fb_paths(void) {
    char dir[280];
    snprintf(dir, sizeof(dir), "%s/fbank", TMP);
    savefile_mkdirs(dir);
    snprintf(FB_BANK, sizeof(FB_BANK), "%s/banca.pkb", dir);
    snprintf(FB_FARM, sizeof(FB_FARM), "%s/fattoria.pkf", dir);
    snprintf(FB_JRN, sizeof(FB_JRN), "%s/scambio.jrn", dir);
    snprintf(FB_FOREIGN, sizeof(FB_FOREIGN), "%s/journal.dat", dir);
    snprintf(FB_BAK, sizeof(FB_BAK), "%s/backup", dir);
    remove(FB_BANK), remove(FB_FARM), remove(FB_JRN), remove(FB_FOREIGN);
}

static const pke_trainer OTHER = {.otid = 0xAAAA5555, .ot_name = {0xC6, 0xC9, 0xCC, 0xFF}, .language = 2, .game = 4};

// Record di un Pokemon "del gioco" (altro allenatore) da mettere nella banca.
static void bank_record(uint8_t rec[58], const char *name, unsigned level, uint32_t pid) {
    pke_newmon n = {.species = (uint16_t)species_id(name), .level = (uint8_t)level, .pid = pid,
                    .ivs = {31, 20, 10, 31, 5, 0}, .friendship = 70, .moves = {33, 45}, .met_level = 5,
                    .met_location = 10};
    pke_status st = pke_create_mon(rec, &GD, NULL, &OTHER, &n);
    if (st != PKE_OK) printf("record di prova: %s\n", pke_status_str(st)), exit(2);
}

static void bank_put(bank *b, unsigned box, unsigned slot, pk_format fmt, const uint8_t *rec, size_t n) {
    bank_slot *s = &b->boxes[box].slots[slot];
    memset(s, 0, sizeof(*s));
    s->present = true;
    s->format = (uint8_t)fmt;
    memcpy(s->raw, rec, n);
}

static bool disk_slot(unsigned box, unsigned slot, uint8_t out[58]) {
    bank b;
    memset(&b, 0, sizeof(b));
    bool has = false;
    if (bank_load(&b, FB_BANK) == BANK_OK && box < b.box_count) {
        has = b.boxes[box].slots[slot].present;
        if (has && out) memcpy(out, b.boxes[box].slots[slot].raw, 58);
    }
    bank_free(&b);
    return has;
}

static int disk_mon(uint32_t id) {
    farm f;
    if (farm_load(&f, &FD, FB_FARM) != FARM_OK) return -2;
    int i = farm_mon_find(&f, id);
    farm_free(&f);
    return i;
}

static void set_trainer(farm *f) {
    f->trainer.known = true;
    f->trainer.otid = 0x0BADF00D;
    gen3_text_encode("ROSSO", f->trainer.ot_name, 7);
    f->trainer.gender = 0;
    f->trainer.language = 2;
    f->trainer.game = 4;
}

static void test_bank(void) {
    printf("scambi con la banca\n");
    fb_paths();
    farm f;
    farm_new(&f, &FD, &GD, T0);
    CHECK(farm_save(&f, &FD, FB_FARM), "salvataggio iniziale");

    // Ball: dal nome inglese delle risorse (con o senza accento).
    CHECK(fbank_ball_of(&FD, R("pokeball")) == 3, "Poke Ball %d", fbank_ball_of(&FD, R("pokeball")));
    CHECK(fbank_ball_of(&FD, R("megaball")) == 2, "Great Ball");
    CHECK(fbank_ball_of(&FD, R("ultraball")) == 1, "Ultra Ball");
    CHECK(fbank_ball_of(&FD, R("chicball")) == 10, "Luxury Ball");
    CHECK(fbank_ball_of(&FD, R("legna")) == -1, "la legna non e' una Ball");

    bank b;
    bank_init_empty(&b, 2);
    uint8_t pika[58], party[100] = {1};
    bank_record(pika, "Pikachu", 20, 0x12345678);
    bank_put(&b, 0, 3, PK_FMT_UNBOUND_BOX, pika, 58);
    bank_put(&b, 0, 4, PK_FMT_UNBOUND_PARTY, party, 100);
    CHECK(bank_save(&b, FB_BANK), "banca di prova");
    bank_free(&b);

    fbank_ctx c;
    fbank_init(&c, &f, &FD, &GD, NULL, FB_BANK, FB_FARM, FB_JRN, NULL);
    const char *foreign[] = {FB_FOREIGN, NULL};
    c.foreign_journals = foreign;
    CHECK(fbank_open(&c) == FBANK_OK, "apertura");

    // Arrivo.
    int mi = -1;
    CHECK(fbank_receive(&c, 0, 4, &mi) == FBANK_ERR_FORMAT, "formato della squadra");
    CHECK(fbank_receive(&c, 0, 5, &mi) == FBANK_ERR_EMPTY, "posto vuoto");
    CHECK(fbank_receive(&c, 9, 0, &mi) == FBANK_ERR_ARGS, "box inesistente");
    unsigned before = f.mon_count;
    CHECK(fbank_receive(&c, 0, 3, &mi) == FBANK_OK, "arrivo");
    CHECK(mi == (int)before && f.mon_count == before + 1, "Pokemon aggiunto");
    farm_mon *m = &f.mons[mi];
    CHECK(m->origin == MON_BANK && m->species == species_id("Pikachu") && m->level == 20, "dati dell'arrivo");
    CHECK(m->pid == 0x12345678 && m->otid == OTHER.otid && m->ivs[0] == 31 && m->moves[0] == 33, "identita'");
    CHECK(m->bank_box == 0 && m->bank_slot == 3 && m->energy == FARM_ENERGY_MAX, "posto d'origine");
    CHECK(!disk_slot(0, 3, NULL), "la banca su disco l'ha perso");
    CHECK(disk_mon(m->id) == mi, "la fattoria su disco l'ha");
    CHECK(!savefile_exists(FB_JRN), "journal cancellato");
    uint32_t pika_id = m->id;

    // In fattoria guadagna EXP, amicizia e un mestiere; poi torna nella banca.
    const gd_species *sp = gd_species_get(&GD, m->species);
    m->exp = gd_exp_for_level(sp->growth, 23) + 5;
    m->level = 23;
    m->friendship = 150;
    farm_job_add(&f, m->pid, m->otid, P("orto"), 1234);
    CHECK(fbank_send(&c, (unsigned)mi, 0, 4, -1) == FBANK_ERR_OCCUPIED, "posto occupato");
    CHECK(fbank_send(&c, (unsigned)mi, 1, 0, R("ultraball")) == FBANK_OK, "rientro");
    uint8_t rec[58];
    CHECK(disk_slot(1, 0, rec), "di nuovo nella banca");
    pk_mon pm;
    unbound_decode_box(rec, &pm);
    CHECK(pm.pid == 0x12345678 && pm.otid == OTHER.otid && pm.species == species_id("Pikachu"), "stesso Pokemon");
    CHECK(pm.exp == gd_exp_for_level(sp->growth, 23) + 5 && pm.friendship == 150, "EXP %u amicizia %u", pm.exp,
          pm.friendship);
    CHECK(pm.ball == 3, "torna nella sua Ball (%u), non nella Ultra Ball", pm.ball);
    CHECK(farm_stock_count(&f.stock, R("ultraball")) == 0, "nessuna Ball consumata");
    CHECK(farm_mon_find(&f, pika_id) < 0 && disk_mon(pika_id) == -1, "uscito dalla fattoria");
    CHECK(farm_job_points(&f, 0x12345678, OTHER.otid, P("orto")) == 1234, "il mestiere resta");

    // Ritorna in fattoria: il mestiere e' ancora suo.
    CHECK(fbank_receive(&c, 1, 0, &mi) == FBANK_OK, "secondo arrivo");
    CHECK(f.mons[mi].level == 23 && f.mons[mi].friendship == 150, "livello conservato");
    CHECK(farm_job_level(farm_job_points(&f, f.mons[mi].pid, f.mons[mi].otid, P("orto"))) >= 1, "mestiere ritrovato");
    farm_remove_mon(&f, (unsigned)mi); // (solo in memoria: torna disponibile per altri test)

    // Interni: serve l'allenatore.
    int ev = add_plain(&f, "Eevee", 15, 0x00C0FFEE);
    f.mons[ev].flags |= FARM_MON_SHINY | FARM_MON_NICKNAMED;
    snprintf(f.mons[ev].nickname, sizeof(f.mons[ev].nickname), "Bolla");
    farm_job_add(&f, 0x00C0FFEE, 0, P("orto"), 777);
    CHECK(fbank_send(&c, (unsigned)ev, 0, 0, -1) == FBANK_ERR_NO_TRAINER, "senza allenatore");
    set_trainer(&f);
    CHECK(fbank_send(&c, (unsigned)ev, 0, 0, R("megaball")) == FBANK_ERR_NO_BALL, "Ball finita");
    CHECK(fbank_send(&c, (unsigned)ev, 0, 0, R("legna")) == FBANK_ERR_ARGS, "non e' una Ball");
    farm_stock_add(&f.stock, R("chicball"), 1, 1);
    CHECK(fbank_send(&c, (unsigned)ev, 0, 0, R("chicball")) == FBANK_OK, "spedizione dell'interno");
    CHECK(disk_slot(0, 0, rec), "interno nella banca");
    unbound_decode_box(rec, &pm);
    CHECK(pm.species == species_id("Eevee") && pm.otid == 0x0BADF00D && pm.ball == 10, "Eevee del giocatore, Chic Ball");
    CHECK(pke_is_shiny(rec), "resta cromatico");
    CHECK(pm.pid % 25 == 0x00C0FFEE % 25, "stessa natura");
    CHECK(!strcmp(pm.nickname, "Bolla"), "soprannome %s", pm.nickname);
    CHECK(pke_level(rec, &GD) == 15 && pm.met_location == FBANK_MET_LOCATION, "livello e luogo d'incontro");
    CHECK(!memcmp(pm.ot_name, "ROSSO", 6), "allenatore %s", pm.ot_name);
    CHECK(farm_stock_count(&f.stock, R("chicball")) == 0, "Chic Ball consumata");
    CHECK(farm_job_points(&f, pm.pid, 0x0BADF00D, P("orto")) == 777, "mestiere passato al PID definitivo");
    CHECK(pm.pid == 0x00C0FFEE || farm_job_points(&f, 0x00C0FFEE, 0, P("orto")) == 0, "vecchia chiave vuota");

    // Interno non cromatico con un PID che lo sarebbe con questo allenatore: resta normale.
    uint32_t spid;
    CHECK(pke_find_pid(0x5000, 0x0BADF00D, 7, true, 0, 0, -1, &spid), "PID cromatico");
    int nm = add_plain(&f, "Bulbasaur", 10, spid);
    CHECK(fbank_send(&c, (unsigned)nm, 0, 1, -1) == FBANK_OK, "spedizione normale");
    CHECK(disk_slot(0, 1, rec) && !pke_is_shiny(rec), "non diventa cromatico");
    unbound_decode_box(rec, &pm);
    CHECK(pm.ball == 3 && pm.pid % 25 == 7, "Poke Ball gratuita, stessa natura");

    // Uova, prestiti e Pokemon in viaggio non partono.
    int egg = add_plain(&f, "Eevee", 1, 99);
    f.mons[egg].flags |= FARM_MON_EGG;
    CHECK(fbank_send(&c, (unsigned)egg, 0, 2, -1) == FBANK_ERR_BUSY, "uovo");
    f.mons[egg].flags &= (uint8_t)~FARM_MON_EGG;
    f.mons[egg].origin = MON_LOAN;
    CHECK(fbank_send(&c, (unsigned)egg, 0, 2, -1) == FBANK_ERR_BUSY, "prestito");
    f.mons[egg].origin = MON_INTERNAL;
    f.mons[egg].trip = 0;
    CHECK(fbank_send(&c, (unsigned)egg, 0, 2, -1) == FBANK_ERR_BUSY, "in viaggio");
    f.mons[egg].trip = -1;

    // Pokebanca a meta' di un'operazione.
    savefile_write(FB_FOREIGN, "x", 1);
    CHECK(fbank_send(&c, (unsigned)egg, 0, 2, -1) == FBANK_ERR_POKEBANCA, "journal della Pokebanca");
    CHECK(fbank_open(&c) == FBANK_ERR_POKEBANCA, "apertura con il journal della Pokebanca");
    remove(FB_FOREIGN);
    CHECK(fbank_open(&c) == FBANK_OK, "riapertura");

    // banca.pkb cambiata da fuori (la Pokebanca e' stata usata nel frattempo).
    bank_load(&b, FB_BANK);
    bank_rename_box(&b, 1, "Cambiata");
    bank_record(pika, "Pikachu", 30, 0x22222222);
    bank_put(&b, 1, 5, PK_FMT_UNBOUND_BOX, pika, 58);
    bank_save(&b, FB_BANK);
    bank_free(&b);
    CHECK(fbank_receive(&c, 1, 5, &mi) == FBANK_ERR_EMPTY, "in memoria la banca vecchia");
    CHECK(fbank_send(&c, (unsigned)egg, 0, 2, -1) == FBANK_ERR_CHANGED, "banca cambiata");
    CHECK(fbank_open(&c) == FBANK_OK, "rilettura");

    // Backup: uno per file a sessione.
    c.backup_dir = FB_BAK;
    CHECK(fbank_receive(&c, 1, 5, &mi) == FBANK_OK, "arrivo con i backup");
    CHECK(c.bank_backed_up && c.farm_backed_up, "backup fatti");
    c.backup_dir = NULL;
    uint32_t pika2 = f.mons[mi].id;

    // --- Spegnimento a meta' dell'arrivo: si completa. ---
    bank_load(&b, FB_BANK);
    bank_record(pika, "Pikachu", 40, 0x33333333);
    bank_put(&b, 1, 6, PK_FMT_UNBOUND_BOX, pika, 58);
    bank_save(&b, FB_BANK);
    bank_free(&b);
    CHECK(fbank_open(&c) == FBANK_OK, "rilettura 2");
    fbank_test_crash = 1;
    CHECK(fbank_receive(&c, 1, 6, &mi) == FBANK_ERR_PENDING, "arrivo interrotto");
    fbank_test_crash = 0;
    uint32_t crashed = f.mons[mi].id;
    CHECK(savefile_exists(FB_JRN) && disk_slot(1, 6, NULL) && disk_mon(crashed) >= 0, "in due posti fino al recupero");
    CHECK(fbank_send(&c, (unsigned)egg, 0, 2, -1) == FBANK_ERR_PENDING, "niente scambi con un journal aperto");
    char msg[128];
    CHECK(fbank_recover(FB_JRN, FB_FARM, FB_BANK, &FD, msg, sizeof(msg)) == FBANK_RECOVER_DONE, "recupero");
    printf("  %s\n", msg);
    CHECK(!disk_slot(1, 6, NULL) && disk_mon(crashed) >= 0 && !savefile_exists(FB_JRN), "arrivo completato");
    CHECK(fbank_recover(FB_JRN, FB_FARM, FB_BANK, &FD, msg, sizeof(msg)) == FBANK_RECOVER_NONE, "nulla da fare");

    // --- Spegnimento a meta' della spedizione: si completa (Ball e mestiere compresi). ---
    farm_free(&f);
    CHECK(farm_load(&f, &FD, FB_FARM) == FARM_OK, "riavvio");
    CHECK(f.trainer.known && f.trainer.otid == 0x0BADF00D, "allenatore salvato");
    fbank_init(&c, &f, &FD, &GD, NULL, FB_BANK, FB_FARM, FB_JRN, NULL);
    CHECK(fbank_open(&c) == FBANK_OK, "apertura dopo il riavvio");
    int sq = add_plain(&f, "Squirtle", 12, 0x0000ABCD);
    f.mons[sq].flags |= FARM_MON_SHINY;
    uint32_t sq_id = f.mons[sq].id;
    farm_job_add(&f, 0x0000ABCD, 0, P("orto"), 4242);
    farm_stock_add(&f.stock, R("ultraball"), 1, 2);
    CHECK(farm_save(&f, &FD, FB_FARM), "salvataggio");
    fbank_test_crash = 1;
    CHECK(fbank_send(&c, (unsigned)sq, 0, 2, R("ultraball")) == FBANK_ERR_PENDING, "spedizione interrotta");
    fbank_test_crash = 0;
    CHECK(disk_slot(0, 2, rec) && disk_mon(sq_id) >= 0, "in due posti fino al recupero");
    unbound_decode_box(rec, &pm);
    CHECK(fbank_recover(FB_JRN, FB_FARM, FB_BANK, &FD, msg, sizeof(msg)) == FBANK_RECOVER_DONE, "recupero 2");
    printf("  %s\n", msg);
    farm_free(&f);
    CHECK(farm_load(&f, &FD, FB_FARM) == FARM_OK, "riavvio 2");
    CHECK(farm_mon_find(&f, sq_id) < 0 && disk_slot(0, 2, NULL), "spedizione completata");
    CHECK(farm_stock_count(&f.stock, R("ultraball")) == 1, "Ball consumata nel recupero");
    CHECK(farm_job_points(&f, pm.pid, 0x0BADF00D, P("orto")) == 4242, "mestiere passato nel recupero");
    CHECK(pke_is_shiny(rec) && pm.ball == 1, "cromatico in Ultra Ball");
    CHECK(farm_mon_find(&f, pika2) >= 0, "gli altri restano");

    // --- Spegnimento prima del primo file: si annulla. ---
    // Spedizione: la banca su disco torna com'era (il primo file non e' stato scritto).
    fbank_init(&c, &f, &FD, &GD, NULL, FB_BANK, FB_FARM, FB_JRN, NULL);
    CHECK(fbank_open(&c) == FBANK_OK, "apertura 3");
    size_t bn;
    uint8_t *bank_copy = savefile_read(FB_BANK, &bn);
    int ch = add_plain(&f, "Charmander", 8, 0x00001111);
    uint32_t ch_id = f.mons[ch].id;
    CHECK(farm_save(&f, &FD, FB_FARM), "salvataggio 3");
    fbank_test_crash = 1;
    CHECK(fbank_send(&c, (unsigned)ch, 0, 7, -1) == FBANK_ERR_PENDING, "spedizione interrotta 2");
    fbank_test_crash = 0;
    savefile_write(FB_BANK, bank_copy, bn);
    CHECK(fbank_recover(FB_JRN, FB_FARM, FB_BANK, &FD, msg, sizeof(msg)) == FBANK_RECOVER_DONE, "annullamento");
    printf("  %s\n", msg);
    CHECK(disk_mon(ch_id) >= 0 && !disk_slot(0, 7, NULL) && !savefile_exists(FB_JRN), "rimasto in fattoria");
    free(bank_copy);

    // Arrivo: la fattoria su disco torna com'era.
    farm_free(&f);
    farm_load(&f, &FD, FB_FARM);
    fbank_init(&c, &f, &FD, &GD, NULL, FB_BANK, FB_FARM, FB_JRN, NULL);
    CHECK(fbank_open(&c) == FBANK_OK, "apertura 4");
    size_t fn;
    uint8_t *farm_copy = savefile_read(FB_FARM, &fn);
    fbank_test_crash = 1;
    CHECK(fbank_receive(&c, 0, 0, &mi) == FBANK_ERR_PENDING, "arrivo interrotto 2");
    fbank_test_crash = 0;
    uint32_t lost = f.mons[mi].id;
    savefile_write(FB_FARM, farm_copy, fn);
    CHECK(fbank_recover(FB_JRN, FB_FARM, FB_BANK, &FD, msg, sizeof(msg)) == FBANK_RECOVER_DONE, "annullamento 2");
    printf("  %s\n", msg);
    CHECK(disk_mon(lost) == -1 && disk_slot(0, 0, NULL), "rimasto nella banca");
    free(farm_copy);

    // Journal scritto a meta': nessun file era stato toccato.
    savefile_write(FB_JRN, "FKJRNL1", 8);
    CHECK(fbank_recover(FB_JRN, FB_FARM, FB_BANK, &FD, msg, sizeof(msg)) == FBANK_RECOVER_NONE, "journal troncato");
    CHECK(!savefile_exists(FB_JRN), "journal troncato tolto");

    // Allenatore da un salvataggio vero (solo in lettura).
    const char *sav = getenv("FARMTEST_SAV");
    if (sav) {
        size_t sn;
        uint8_t *before_sav = savefile_read(sav, &sn);
        farm g;
        farm_new(&g, &FD, &GD, T0);
        CHECK(fbank_trainer_from_save(&g, sav), "lettura dell'allenatore");
        CHECK(g.trainer.known && g.trainer.otid != 0 && g.trainer.ot_name[0] != 0xFF, "allenatore %08X", g.trainer.otid);
        size_t sn2;
        uint8_t *after_sav = savefile_read(sav, &sn2);
        CHECK(sn == sn2 && before_sav && after_sav && !memcmp(before_sav, after_sav, sn), "salvataggio intatto");
        free(before_sav), free(after_sav);
        farm_free(&g);
    } else {
        printf("  allenatore da un salvataggio: saltato (serve FARMTEST_SAV)\n");
    }
    farm g;
    farm_new(&g, &FD, &GD, T0);
    CHECK(!fbank_trainer_from_save(&g, "/non/esiste.sav") && !g.trainer.known, "salvataggio mancante");
    farm_free(&g);

    fbank_close(&c);
    farm_free(&f);
}

// --- Fase 5, blocco 1: stelle, mercato, cambio, reputazione ------------------------------

// Giorni di produzione di Bidoof nell'Orto, raccogliendo ogni giorno. Restituisce le unita' per stelle.
static void star_run(unsigned nature, unsigned job_level, int days, uint32_t out[4], uint32_t rep_out[2]) {
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int b = mon_by_name(&f, "Bidoof");
    f.mons[b].pid = calm_pid(nature, f.mons[b].pid);
    farm_job_add(&f, f.mons[b].pid, f.mons[b].otid, P("orto"), farm_job_points_for(job_level));
    memset(out, 0, 4 * sizeof(out[0]));
    rep_out[0] = rep_out[1] = 0;
    for (int day = 1; day <= days; day++) {
        sim_report rep;
        sim_advance(&f, &FD, &GD, T0 + (int64_t)day * SIM_MINUTES_PER_DAY, &rep);
        rep_out[0] += rep.stars[0], rep_out[1] += rep.stars[1];
        farm_collect_all(&f);
    }
    for (unsigned st = 1; st <= 3; st++) out[st] = farm_stock_count_stars(&f.stock, R("bacche"), st);
    farm_free(&f);
}

static void test_quality(void) {
    printf("qualita' a stelle\n");
    uint32_t n[4], r[2];
    // Mestiere 1, natura neutra, 3 giorni (il mestiere arriva al massimo al 4): niente 3 stelle.
    star_run(0, 1, 3, n, r);
    uint32_t tot = n[1] + n[2] + n[3];
    printf("  mestiere 1: %u unita', %u a 2 stelle, %u a 3\n", tot, n[2], n[3]);
    CHECK(tot > 40 && n[3] == 0, "%u unita', %u a 3 stelle", tot, n[3]);
    // Il mestiere sale lavorando: la media resta sotto il 2 stelle di un livello alto.
    CHECK(n[2] > 0 && n[2] < tot * 30 / 100, "%u a 2 stelle su %u", n[2], tot);
    CHECK(r[0] == n[2] && r[1] == n[3], "report delle stelle");
    // Mestiere 10 e natura che alza la Dif. Sp. dell'Orto: 65% a 2 stelle, 25% a 3.
    star_run(23, 10, 60, n, r);
    tot = n[1] + n[2] + n[3];
    printf("  mestiere 10: %u unita', %u a 1 stella, %u a 2, %u a 3\n", tot, n[1], n[2], n[3]);
    CHECK(n[3] > tot * 20 / 100 && n[3] < tot * 30 / 100, "%u a 3 stelle su %u", n[3], tot);
    CHECK(n[2] > tot * 58 / 100 && n[2] < tot * 72 / 100, "%u a 2 stelle su %u", n[2], tot);

    // Laboratorio: il prodotto parte dalla media degli ingredienti.
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int cucina = P("cucina");
    f.places[cucina].owned = true;
    int c = mon_by_name(&f, "Combee");
    farm_assign(&f, &FD, (unsigned)c, cucina, 0);
    farm_stock_add(&f.stock, R("bacche"), 3, 30);
    sim_advance(&f, &FD, &GD, T0 + 8 * 60, NULL);
    uint32_t s3 = farm_stock_count_stars(&f.places[cucina].deposit, R("succo"), 3);
    CHECK(s3 > 0 && s3 == farm_stock_count(&f.places[cucina].deposit, R("succo")), "Succhi a 3 stelle: %u", s3);
    // Ingredienti misti: 2 a 1 stella e 1 a 3 stelle -> media 1 (per difetto).
    farm_free(&f);
    farm_new(&f, &FD, &GD, T0);
    f.places[cucina].owned = true;
    farm_assign(&f, &FD, (unsigned)c, cucina, 0);
    farm_stock_add(&f.stock, R("bacche"), 1, 2);
    farm_stock_add(&f.stock, R("bacche"), 3, 1);
    sim_advance(&f, &FD, &GD, T0 + 1, NULL);
    CHECK(f.places[cucina].batch && f.places[cucina].batch_stars == 1, "media %u", f.places[cucina].batch_stars);
    // Ricetta cambiata a meta': gli ingredienti tornano con le stelle della partita.
    farm_free(&f);
    farm_new(&f, &FD, &GD, T0);
    f.places[cucina].owned = true;
    farm_assign(&f, &FD, (unsigned)c, cucina, 0);
    farm_stock_add(&f.stock, R("bacche"), 2, 3);
    sim_advance(&f, &FD, &GD, T0 + 1, NULL);
    CHECK(f.places[cucina].batch && f.places[cucina].batch_stars == 2, "partita a 2 stelle");
    // Le stelle della partita restano nel file.
    char path[300];
    snprintf(path, sizeof(path), "%s/stelle.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && g.places[cucina].batch_stars == 2,
          "stelle della partita nel file");
    farm_free(&g);
    int other = -1;
    for (unsigned k = 0; k < FD.recipe_count; k++)
        if (FD.recipes[k].place == cucina && (int)k != f.places[cucina].choice && FD.recipes[k].level <= 1) other = (int)k;
    if (other >= 0) {
        CHECK(farm_set_choice(&f, &FD, cucina, other), "nuova ricetta");
        CHECK(farm_stock_count_stars(&f.stock, R("bacche"), 2) == 3, "Bacche tornate a 2 stelle");
    }
    farm_free(&f);

    // Magazzino: si prende prima la qualita' piu' bassa.
    farm_stock st = {0};
    farm_stock_add(&st, 0, 3, 2);
    farm_stock_add(&st, 0, 1, 2);
    uint32_t sum;
    CHECK(farm_stock_take_ex(&st, 0, 3, &sum) && sum == 1 + 1 + 3, "stelle prese %u", sum);
    CHECK(farm_stock_count_stars(&st, 0, 3) == 1, "resta la migliore");
    CHECK(!farm_stock_take_stars(&st, 0, 3, 2) && farm_stock_take_stars(&st, 0, 3, 1) && !farm_stock_total(&st),
          "prelievo per stelle");
    farm_stock_free(&st);
}

static void test_market(void) {
    printf("mercato\n");
    int bacche = R("bacche");
    float lo = 10, hi = 0;
    unsigned fairs = 0;
    for (int k = 0; k < 365; k++) {
        sim_date d;
        sim_date_from_minutes(T0 + (int64_t)k * SIM_MINUTES_PER_DAY, &d);
        int off = market_offer(&FD, &d);
        CHECK(off >= 0 && market_sells(&FD, off), "offerta del giorno");
        float f = market_factor(&FD, bacche, &d);
        float plain = f / (off == bacche ? MARKET_OFFER : 1.0f) / (sim_is_fair_day(&d) ? MARKET_FAIR : 1.0f);
        CHECK(plain >= MARKET_DAY_MIN - 1e-4f && plain <= MARKET_DAY_MAX + 1e-4f, "andamento %.3f", plain);
        if (plain < lo) lo = plain;
        if (plain > hi) hi = plain;
        fairs += sim_is_fair_day(&d);
        // Comprare per rivendere non conviene mai (gli acquisti sono a 1 stella).
        for (unsigned r = 0; r < FD.res_count; r++)
            if (market_buys(&FD, (int)r))
                CHECK(market_price(&FD, (int)r, 1, &d) < market_buy_price(&FD, (int)r), "%s rivendibile con profitto",
                      FD.res[r].key);
        uint32_t p1 = market_price(&FD, bacche, 1, &d), p3 = market_price(&FD, bacche, 3, &d);
        CHECK(p3 >= p1 && (p1 < 5 || p3 > p1), "3 stelle %u, 1 stella %u", p3, p1);
    }
    printf("  andamento delle Bacche fra %.2f e %.2f, %u fiere\n", lo, hi, fairs);
    CHECK(lo < 0.8f && hi > 1.3f && fairs == 52, "andamento %.2f-%.2f, %u fiere", lo, hi, fairs);
    CHECK(!market_sells(&FD, R("rianimato")) && market_sells(&FD, R("caramella")) && !market_buys(&FD, R("caramella")),
          "categorie trattate");
    CHECK(market_buy_price(&FD, bacche) == (uint32_t)ceilf(FD.res[bacche].price * 3.5f), "prezzo d'acquisto");

    // Vendite: domanda piena, poi -2% a unita' fino al 30%.
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int64_t now = T0 + 60;
    unsigned demand = FD.res[bacche].demand;
    farm_stock_add(&f.stock, bacche, 1, 500);
    sim_date d;
    sim_date_from_minutes(now, &d);
    uint32_t full = market_price(&FD, bacche, 1, &d);
    CHECK(market_quote(&f, &FD, bacche, 1, demand, now) == (uint64_t)full * demand, "domanda a prezzo pieno");
    uint64_t q80 = market_quote(&f, &FD, bacche, 1, 80, now);
    uint64_t money0 = (uint64_t)f.money, got1, got2;
    CHECK(market_sell(&f, &FD, bacche, 1, 50, now, &got1) == MARKET_OK, "vendita");
    CHECK(market_sold_today(&f, bacche, now) == 50, "contate");
    CHECK(market_sell(&f, &FD, bacche, 1, 30, now + 5, &got2) == MARKET_OK && got1 + got2 == q80,
          "vendere a rate rende uguale: %llu + %llu contro %llu", (unsigned long long)got1, (unsigned long long)got2,
          (unsigned long long)q80);
    CHECK((uint64_t)f.money == money0 + q80, "incasso");
    uint64_t next = market_quote(&f, &FD, bacche, 1, 1, now);
    CHECK(next < full, "oltre la domanda costa meno");
    uint64_t far = market_quote(&f, &FD, bacche, 1, 1, now) ;
    (void)far;
    // Molto oltre la domanda: il 30% del prezzo del giorno.
    uint64_t q300 = market_quote(&f, &FD, bacche, 1, 300, now);
    uint64_t last = q300 - market_quote(&f, &FD, bacche, 1, 299, now);
    CHECK(last == (uint64_t)((float)full * MARKET_OVER_FLOOR + 0.5f) || last == 1, "minimo %llu", (unsigned long long)last);
    // Il giorno dopo la domanda si rinnova.
    int64_t tomorrow = (now / SIM_MINUTES_PER_DAY + 1) * SIM_MINUTES_PER_DAY + 60;
    CHECK(market_sold_today(&f, bacche, tomorrow) == 0, "domanda rinnovata");
    CHECK(market_sell(&f, &FD, bacche, 1, 1, tomorrow, NULL) == MARKET_OK && f.sold[bacche] == 1, "nuovo giorno");
    CHECK(market_sell(&f, &FD, bacche, 2, 1, tomorrow, NULL) == MARKET_NO_STOCK, "nessuna a 2 stelle");
    CHECK(market_sell(&f, &FD, bacche, 1, 0, tomorrow, NULL) == MARKET_ARGS, "quantita' zero");
    CHECK(market_sell(&f, &FD, R("rianimato"), 1, 1, tomorrow, NULL) == MARKET_NOT_TRADED, "fossile");
    // Le vendite del giorno restano nel file.
    char path[300];
    snprintf(path, sizeof(path), "%s/mercato.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK, "file");
    CHECK(market_sold_today(&g, bacche, tomorrow) == 1 && g.market_day == f.market_day, "vendite nel file");
    farm_free(&g);

    // Acquisti.
    f.money = 10;
    CHECK(market_buy(&f, &FD, bacche, 5, NULL) == MARKET_NO_MONEY, "senza soldi");
    f.money = 100000;
    uint64_t cost;
    uint32_t had = farm_stock_count_stars(&f.stock, bacche, 1);
    CHECK(market_buy(&f, &FD, bacche, 5, &cost) == MARKET_OK && cost == 5ull * market_buy_price(&FD, bacche), "acquisto");
    CHECK(farm_stock_count_stars(&f.stock, bacche, 1) == had + 5 && f.money == 100000 - (int64_t)cost, "in magazzino");
    CHECK(market_buy(&f, &FD, R("caramella"), 1, NULL) == MARKET_NOT_TRADED, "oggetti rari non in vendita");
    farm_free(&f);
}

static char FX_FARM[300], FX_COIN[300], FX_JRN[300];

static void coins_file(uint16_t coins) {
    uint8_t d[32] = {0};
    d[4] = (uint8_t)coins, d[5] = (uint8_t)(coins >> 8);
    savefile_write(FX_COIN, d, sizeof(d));
}

static uint16_t coins_now(wallet *w) {
    uint16_t c = 0xFFFF;
    wallet_read(w, &c);
    return c;
}

static int64_t disk_money(void) {
    farm f;
    if (farm_load(&f, &FD, FX_FARM) != FARM_OK) return -1;
    int64_t m = f.money;
    farm_free(&f);
    return m;
}

static void test_exchange(void) {
    printf("sportello di cambio\n");
    fd_cfg c;
    fd_cfg_parse(&c, "");
    CHECK(c.coin_price == 100 && c.coin_value == 50 && c.coin_max == 300 && !c.coin_loop, "predefiniti");
    CHECK(FD.cfg.coin_price == 100 && FD.cfg.coin_value == 50 && !FD.cfg.coin_loop && !FD.cfg.bad_keys, "fattoria.ini");
    fd_cfg_parse(&c, "[altro]\nprezzo_moneta = 1\n[cambio] \n prezzo_moneta = 80 ; commento\nvalore_moneta=90\nmonete_max=abc\n");
    CHECK(c.coin_price == 80 && c.coin_value == 90 && c.coin_max == 300 && c.bad_keys == 1, "lettura");
    CHECK(c.coin_loop, "giro di cambio vantaggioso: avviso");

    snprintf(FX_FARM, sizeof(FX_FARM), "%s/cambio.pkf", TMP);
    snprintf(FX_COIN, sizeof(FX_COIN), "%s/gamecoin.dat", TMP);
    snprintf(FX_JRN, sizeof(FX_JRN), "%s/cambio.jrn", TMP);
    remove(FX_JRN);
    coins_file(100);
    wallet w = {FX_COIN, wallet_file_load, wallet_file_store};
    farm f;
    farm_new(&f, &FD, &GD, T0);
    f.money = 1000;
    farm_save(&f, &FD, FX_FARM);
    fx_ctx x;
    fx_init(&x, &f, &FD, FX_FARM, &w, FX_JRN, NULL);
    CHECK(fx_buy_coins(&x, 5) == FX_OK && coins_now(&w) == 105 && f.money == 500, "₽ -> Monete");
    CHECK(disk_money() == 500 && f.exchange_seq == 1 && !savefile_exists(FX_JRN), "partita salvata");
    CHECK(fx_buy_coins(&x, 6) == FX_NO_MONEY && coins_now(&w) == 105, "Pokedollari insufficienti");
    CHECK(fx_sell_coins(&x, 200) == FX_NO_COINS, "Monete insufficienti");
    CHECK(fx_sell_coins(&x, 10) == FX_OK && coins_now(&w) == 95 && f.money == 1000, "Monete -> ₽");
    CHECK(fx_buy_coins(&x, 0) == FX_ARGS, "zero");
    // Giro completo: si perde sempre.
    int64_t m0 = f.money;
    fx_buy_coins(&x, 1);
    fx_sell_coins(&x, 1);
    CHECK(f.money == m0 - 50 && coins_now(&w) == 95, "comprare e rivendere costa 50 ₽");
    coins_file(298);
    f.money = 100000;
    CHECK(fx_buy_coins(&x, 3) == FX_COIN_LIMIT && fx_buy_coins(&x, 2) == FX_OK && coins_now(&w) == 300, "tetto di 300");

    // Spegnimento dopo le Monete: il recupero completa la partita.
    coins_file(10);
    f.money = 300;
    farm_save(&f, &FD, FX_FARM);
    fx_test_crash = 1;
    CHECK(fx_sell_coins(&x, 4) == FX_PENDING, "cambio interrotto");
    fx_test_crash = 0;
    CHECK(coins_now(&w) == 6 && disk_money() == 300 && savefile_exists(FX_JRN), "a meta'");
    CHECK(fx_buy_coins(&x, 1) == FX_PENDING, "niente cambi con un journal aperto");
    char msg[128];
    CHECK(fx_recover(FX_JRN, FX_FARM, &FD, &w, msg, sizeof(msg)) == FX_RECOVER_DONE, "recupero");
    printf("  %s\n", msg);
    CHECK(disk_money() == 500 && !savefile_exists(FX_JRN), "₽ arrivati: %lld", (long long)disk_money());
    CHECK(fx_recover(FX_JRN, FX_FARM, &FD, &w, msg, sizeof(msg)) == FX_RECOVER_NONE, "nulla da fare");

    // Partita gia' salvata dopo il cambio (dall'app): il recupero non paga due volte.
    fx_test_crash = 1;
    CHECK(fx_buy_coins(&x, 2) == FX_PENDING, "cambio interrotto 2");
    fx_test_crash = 0;
    farm_save(&f, &FD, FX_FARM);
    int64_t saved = disk_money();
    CHECK(fx_recover(FX_JRN, FX_FARM, &FD, &w, msg, sizeof(msg)) == FX_RECOVER_DONE && disk_money() == saved,
          "nessun doppio pagamento");

    // Monete mai scritte: si annulla.
    f.money = 700;
    farm_save(&f, &FD, FX_FARM);
    fx_test_crash = 1;
    CHECK(fx_sell_coins(&x, 1) == FX_PENDING, "cambio interrotto 3");
    fx_test_crash = 0;
    coins_file(8); // come prima del cambio
    CHECK(fx_recover(FX_JRN, FX_FARM, &FD, &w, msg, sizeof(msg)) == FX_RECOVER_DONE, "annullamento");
    printf("  %s\n", msg);
    CHECK(disk_money() == 700 && coins_now(&w) == 8, "nulla e' cambiato");
    farm_free(&f);
}

static void test_reputation(void) {
    printf("reputazione\n");
    for (unsigned k = 1; k <= FARM_REP_MAX; k++)
        CHECK(farm_rep_threshold(k) > farm_rep_threshold(k - 1), "soglie crescenti");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    CHECK(f.reputation == 0 && farm_rep_add(&f, 9) == 0 && f.reputation == 0, "sotto la prima soglia");
    CHECK(farm_rep_add(&f, 1) == 1 && f.reputation == 1, "livello 1");
    CHECK(farm_rep_add(&f, 200) == 4 && f.reputation == 5, "salti di piu' livelli: %u", f.reputation);
    farm_rep_add(&f, 100000);
    CHECK(f.reputation == FARM_REP_MAX, "massimo 10");
    farm_free(&f);
}

// --- Fase 5, blocco 2: clienti, ordini, contratti, posta ---------------------------------

static int C(const char *key) {
    int i = fd_client_find(&FD, key);
    if (i < 0) printf("cliente %s mancante\n", key), exit(2);
    return i;
}

// Ordine pronto da consegnare: mette in magazzino quello che chiede.
static void stock_for(farm *f, const farm_order *o) {
    for (unsigned k = 0; k < o->n; k++) farm_stock_add(&f->stock, o->res[k], o->stars[k], o->qty[k]);
}

static void test_orders(void) {
    printf("clienti e ordini\n");
    CHECK(FD.client_count == 8 && FD.clients[C("viaggiatrice")].special && !FD.clients[C("rosa")].special, "clienti.tsv");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 59, &rep);
    CHECK(!f.orders[0].kind, "nessun ordine nella prima ora");
    sim_advance(&f, &FD, &GD, T0 + SIM_MINUTES_PER_DAY, &rep);
    unsigned open = 0;
    for (unsigned k = 0; k < FARM_ORDERS; k++) {
        const farm_order *o = &f.orders[k];
        if (!o->kind) continue;
        open++;
        CHECK(o->kind == ORDER_NORMAL && orders_client_open(&f, &FD, o->client), "cliente sbloccato");
        CHECK(o->n >= 1 && o->n <= 3 && o->rep >= 1 && o->rep <= 4, "%u prodotti, %u punti", o->n, o->rep);
        float base = 0;
        for (unsigned j = 0; j < o->n; j++) {
            CHECK(orders_can_make(&f, &FD, o->res[j]) && o->qty[j] >= 1, "prodotto che la fattoria sa fare");
            base += (float)o->qty[j] * FD.res[o->res[j]].price * market_star_mult(o->stars[j]);
        }
        CHECK(o->money >= base * 2.0f - 1 && o->money <= base * 3.0f + 1, "paga %u per un valore di %.0f", o->money, base);
        CHECK(o->expires - o->posted >= 24 * 60 && o->expires - o->posted <= 72 * 60, "scadenza");
    }
    // Primo ordine dopo un'ora, poi ogni 4-8 ore: in un giorno si riempiono i 3 posti.
    CHECK(open == FARM_ORDERS_BASE && rep.orders_new + 1u >= open, "%u ordini aperti", open);
    // Con solo l'Orto chiede le Bacche alla Signora Rosa.
    CHECK(f.orders[0].client == C("rosa") && f.orders[0].res[0] == R("bacche"), "Bacche per Rosa");

    // Consegna.
    int64_t now = f.last_seen;
    farm_order o = f.orders[0];
    CHECK(orders_deliver(&f, &FD, 0, now, NULL) == ORD_MISSING, "magazzino vuoto");
    stock_for(&f, &o);
    int64_t money = f.money;
    uint32_t pts = f.rep_points;
    orders_result res;
    CHECK(orders_deliver(&f, &FD, 0, now, &res) == ORD_OK, "consegna");
    CHECK(f.money == money + o.money && f.rep_points == pts + o.rep && res.money == o.money, "pagamento");
    CHECK(!f.orders[0].kind && f.orders_done == 1 && f.clients[o.client].points == 1, "affinita' +1");
    CHECK(orders_deliver(&f, &FD, 0, now, NULL) == ORD_NONE, "posto vuoto");
    // Stelle minime: le unita' con meno stelle non valgono.
    farm_order *q = &f.orders[1];
    q->stars[0] = 2;
    farm_stock_add(&f.stock, q->res[0], 1, q->qty[0]);
    for (unsigned j = 1; j < q->n; j++) farm_stock_add(&f.stock, q->res[j], 3, q->qty[j]);
    CHECK(orders_deliver(&f, &FD, 1, now, NULL) == ORD_MISSING, "servono 2 stelle");
    farm_stock_add(&f.stock, q->res[0], 3, q->qty[0]);
    CHECK(orders_deliver(&f, &FD, 1, now, NULL) == ORD_OK, "consegna a 3 stelle");

    // Scadenza: l'ordine sparisce e il cliente perde 2 punti.
    int c = f.orders[2].client;
    f.clients[c].points = 5;
    int64_t exp = f.orders[2].expires;
    CHECK(orders_deliver(&f, &FD, 2, exp, NULL) == ORD_EXPIRED, "scaduto alla consegna");
    f.next_order = exp + 100000; // niente ordini nuovi intanto
    sim_advance(&f, &FD, &GD, exp, &rep);
    CHECK(!f.orders[2].kind && rep.orders_expired >= 1 && f.clients[c].points == 3, "scadenza: %u punti",
          f.clients[c].points);

    // I clienti con reputazione 2 arrivano dopo.
    CHECK(!orders_client_open(&f, &FD, C("mia")) && !orders_client_open(&f, &FD, C("viaggiatrice")), "clienti chiusi");
    f.reputation = 2;
    CHECK(orders_client_open(&f, &FD, C("mia")), "Mia dalla reputazione 2");
    farm_free(&f);
}

static void test_hearts(void) {
    printf("cuori dei clienti\n");
    for (unsigned h = 1; h <= FARM_HEARTS; h++) CHECK(orders_heart_points(h) > orders_heart_points(h - 1), "soglie");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int rosa = C("rosa");
    int64_t now = T0 + 120;
    unsigned mails = 0, prizes = 0;
    bool heart_order = false;
    // 40 ordini consegnati a Rosa: tutti e 5 i cuori.
    for (int k = 0; k < 40; k++) {
        farm_order *o = &f.orders[0];
        memset(o, 0, sizeof(*o));
        o->kind = ORDER_NORMAL;
        o->client = (int8_t)rosa;
        o->n = 1;
        o->res[0] = (int16_t)R("bacche");
        o->qty[0] = 1;
        o->stars[0] = 1;
        o->money = 10;
        o->expires = now + 1000;
        stock_for(&f, o);
        orders_result r;
        CHECK(orders_deliver(&f, &FD, 0, now, &r) == ORD_OK, "consegna %d", k);
        if (r.heart) mails++;
        if (f.orders[FARM_SLOT_HEART].kind) heart_order = true;
    }
    CHECK(orders_hearts(&f, rosa) == 5 && f.clients[rosa].reached == 0x1F, "5 cuori");
    for (unsigned k = 0; k < f.mail_count; k++) prizes += f.mail[k].kind == MAIL_PRIZE;

    CHECK(mails == 5 && prizes == 1, "%u lettere dei cuori, %u premi", mails, prizes);
    CHECK(heart_order && f.orders[FARM_SLOT_HEART].client == rosa && f.orders[FARM_SLOT_HEART].kind == ORDER_HEART,
          "ordine speciale del quinto cuore");
    // Perdere punti toglie il cuore, ma i premi non si ripetono.
    f.clients[rosa].points = 20;
    CHECK(orders_hearts(&f, rosa) == 3, "cuori scesi");
    unsigned before = f.mail_count;
    farm_order *o = &f.orders[0];
    memset(o, 0, sizeof(*o));
    o->kind = ORDER_NORMAL, o->client = (int8_t)rosa, o->n = 1, o->res[0] = (int16_t)R("bacche"), o->qty[0] = 1;
    o->stars[0] = 1, o->expires = now + 1000;
    stock_for(&f, o);
    f.clients[rosa].points = 24;
    orders_deliver(&f, &FD, 0, now, NULL);
    CHECK(orders_hearts(&f, rosa) == 4 && f.mail_count == before, "nessun premio ripetuto");

    // Sconto sui prestiti del cliente dal secondo cuore.
    roster_pool pool;
    roster_pool_build(&pool, &GD, &FD, BST, BST_N);
    f.places[P("miniera")].owned = true;
    bool tested = false;
    for (int day = 0; day < 60 && !tested; day++) {
        f.last_seen = T0 + (int64_t)day * SIM_MINUTES_PER_DAY;
        roster_loan_refresh(&f, &FD, &pool);
        if (!f.loan.species || f.loan.res >= 0 || f.loan.client < 0) continue;
        CHECK(orders_client_open(&f, &FD, f.loan.client), "cliente del prestito");
        f.clients[f.loan.client].points = orders_heart_points(2);
        f.money = 1000000;
        uint32_t price = f.loan.money;
        CHECK(roster_loan_accept(&f, &FD, &GD, NULL) == LOAN_OK, "prestito");
        CHECK(f.money == 1000000 - (int64_t)(price * 0.9f + 0.5f), "sconto del 10%%: pagati %lld su %u",
              (long long)(1000000 - f.money), price);
        tested = true;
    }
    CHECK(tested, "nessun prestito in ₽ con un cliente");
    farm_free(&f);
}

static void test_fair_and_legend(void) {
    printf("fiera e cliente speciale\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    // Domenica successiva alle 8: il cliente della fiera.
    int64_t t = T0;
    sim_date d;
    for (;; t += 60) {
        sim_date_from_minutes(t, &d);
        if (d.wday == 0 && d.hour == 8 && d.minute == 0) break;
    }
    sim_advance(&f, &FD, &GD, t, NULL);
    farm_order *fair = &f.orders[FARM_SLOT_FAIR];
    CHECK(fair->kind == ORDER_FAIR && fair->client == -1 && fair->rep == 5, "ordine della fiera");
    CHECK(fair->expires == (t / SIM_MINUTES_PER_DAY + 1) * SIM_MINUTES_PER_DAY, "scade a mezzanotte");
    farm_order copy = *fair;
    stock_for(&f, &copy);
    int64_t money = f.money;
    CHECK(orders_deliver(&f, &FD, FARM_SLOT_FAIR, t + 10, NULL) == ORD_OK && f.money == money + copy.money,
          "fiera consegnata");

    // Cliente speciale: dalla reputazione 7, uno al mese, con un leggendario in premio.
    f.reputation = 6;
    sim_advance(&f, &FD, &GD, t + 31 * SIM_MINUTES_PER_DAY, NULL);
    CHECK(!f.orders[FARM_SLOT_LEGEND].kind, "nessun leggendario prima della reputazione 7");
    f.reputation = 7;
    farm_order *leg = &f.orders[FARM_SLOT_LEGEND];
    for (int day = 0; day < 62 && !leg->kind; day++) sim_advance(&f, &FD, &GD, f.last_seen + SIM_MINUTES_PER_DAY, NULL);
    CHECK(leg->kind == ORDER_LEGEND && leg->species && fd_is_legend(&FD, leg->species), "ordine del leggendario");
    CHECK(leg->client == C("viaggiatrice") && leg->rep == 10 && leg->n == 3, "dalla Viaggiatrice");
    CHECK(leg->expires - leg->posted == 7 * SIM_MINUTES_PER_DAY, "7 giorni");
    int32_t month = f.legend_month;
    farm_order lc = *leg;
    stock_for(&f, &lc);
    CHECK(orders_deliver(&f, &FD, FARM_SLOT_LEGEND, f.last_seen, NULL) == ORD_OK, "leggendario guadagnato");
    CHECK(f.legends_got_n == 1 && f.legends_got[0] == lc.species, "collezione");
    int letter = (int)f.mail_count - 1;
    CHECK(f.mail[letter].kind == MAIL_LEGEND && f.mail[letter].species == lc.species, "lettera con il leggendario");
    // Senza letto aspetta nella lettera.
    while (farm_beds_used(&f) < farm_beds(&f, &FD)) add_plain(&f, "Bidoof", 5, 1234);
    CHECK(mail_claim(&f, &FD, &GD, (unsigned)letter, NULL) == MAIL_CLAIM_NO_BED && mail_has_prize(&f.mail[letter]),
          "nessun letto");
    farm_remove_mon(&f, f.mon_count - 1);
    int mon;
    CHECK(mail_claim(&f, &FD, &GD, (unsigned)letter, &mon) == MAIL_CLAIM_OK && mon >= 0, "leggendario accolto");
    farm_mon *m = &f.mons[mon];
    unsigned perfect = 0;
    for (int k = 0; k < 6; k++) perfect += m->ivs[k] == 31;
    CHECK(m->species == lc.species && m->level == MAIL_LEGEND_LEVEL && !(m->flags & FARM_MON_SHINY) && perfect >= 3,
          "livello 50, non cromatico, 3 IV perfetti");
    // Nello stesso mese non torna.
    sim_advance(&f, &FD, &GD, f.last_seen + 2 * SIM_MINUTES_PER_DAY, NULL);
    sim_date_from_minutes(f.last_seen, &d);
    if (d.year * 12 + d.month - 1 == month) CHECK(!f.orders[FARM_SLOT_LEGEND].kind, "uno al mese");
    farm_free(&f);
}

static void test_contract(void) {
    printf("contratti\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    sim_advance(&f, &FD, &GD, T0 + 120, NULL);
    CHECK(!f.contract.qty, "nessun contratto sotto la reputazione 4");
    f.reputation = 4;
    sim_advance(&f, &FD, &GD, f.last_seen + 60, NULL);
    farm_contract *k = &f.contract;
    CHECK(k->qty >= 5 && k->res >= 0 && !k->active && k->week == orders_week(f.last_seen), "proposta della settimana");
    CHECK(k->pay == (uint32_t)roundf(k->qty * FD.res[k->res].price * 1.5f * market_star_mult(k->stars)), "x1,5");
    CHECK(orders_contract_deliver(&f, &FD, f.last_seen, NULL) == CONTRACT_NONE, "non accettato");
    CHECK(orders_contract_accept(&f, f.last_seen) == CONTRACT_OK && orders_contract_accept(&f, f.last_seen) == CONTRACT_ACTIVE,
          "accettato");
    int res = k->res;
    unsigned qty = k->qty, stars = k->stars;
    uint32_t pay = k->pay, prize = k->prize;
    int client = k->client;
    // Quattro settimane di consegne.
    int64_t money = f.money;
    for (int w = 0; w < 4; w++) {
        CHECK(orders_contract_deliver(&f, &FD, f.last_seen, NULL) == CONTRACT_MISSING, "settimana %d senza merce", w);
        farm_stock_add(&f.stock, res, stars, qty);
        uint32_t paid;
        CHECK(orders_contract_deliver(&f, &FD, f.last_seen, &paid) == CONTRACT_OK && paid == pay, "consegna %d", w);
        if (w < 3) {
            farm_stock_add(&f.stock, res, stars, qty);
            CHECK(orders_contract_deliver(&f, &FD, f.last_seen, NULL) == CONTRACT_DONE_WEEK, "due volte nella stessa settimana");
            farm_stock_take(&f.stock, res, qty);
            sim_advance(&f, &FD, &GD, f.last_seen + 7 * SIM_MINUTES_PER_DAY, NULL);
            CHECK(f.contract.active, "contratto in corso alla settimana %d", w + 1);
        }
    }
    CHECK(!f.contract.active && f.money == money + 4 * (int64_t)pay, "4 consegne pagate");
    int letter = (int)f.mail_count - 1;
    CHECK(letter >= 0 && f.mail[letter].kind == MAIL_CONTRACT_DONE && f.mail[letter].money == prize, "premio per posta");
    CHECK(f.clients[client].points >= 3, "affinita' del contratto");

    // Una settimana saltata rompe il contratto: le consegne fatte restano pagate.
    sim_advance(&f, &FD, &GD, f.last_seen + 7 * SIM_MINUTES_PER_DAY, NULL);
    CHECK(f.contract.qty && !f.contract.active, "nuova proposta la settimana dopo");
    orders_contract_accept(&f, f.last_seen);
    farm_stock_add(&f.stock, f.contract.res, f.contract.stars, f.contract.qty);
    CHECK(orders_contract_deliver(&f, &FD, f.last_seen, NULL) == CONTRACT_OK, "prima consegna");
    sim_report rep;
    sim_advance(&f, &FD, &GD, f.last_seen + 14 * SIM_MINUTES_PER_DAY, &rep);
    CHECK(!f.contract.active && rep.contracts_broken == 1, "contratto rotto");
    CHECK(f.mail[f.mail_count - 1].kind == MAIL_CONTRACT_BROKEN && !mail_has_prize(&f.mail[f.mail_count - 1]),
          "lettera del contratto rotto");
    farm_free(&f);
}

static void test_mail_and_file(void) {
    printf("posta e file\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    farm_mail m = {.kind = MAIL_PRIZE, .client = (int8_t)C("gino"), .time = T0, .money = 100, .res = (int16_t)R("lingotto"),
                   .stars = 3, .qty = 2};
    mail_post(&f, &m);
    CHECK(f.mail_count == 1 && mail_unread(&f) == 1 && mail_has_prize(&f.mail[0]), "lettera");
    mail_delete(&f, 0);
    CHECK(f.mail_count == 1, "non si cancella con il premio dentro");
    CHECK(mail_claim(&f, &FD, &GD, 0, NULL) == MAIL_CLAIM_OK && f.money == 100 &&
          farm_stock_count_stars(&f.stock, R("lingotto"), 3) == 2 && !mail_unread(&f), "premio ritirato");
    // Cassetta piena: se ne vanno prima le lettere chiuse.
    farm_mail note = {.kind = MAIL_NOTE, .client = -1, .res = -1};
    for (int k = 0; k < FARM_MAIL_MAX + 10; k++) {
        note.time = T0 + k;
        note.money = k % 2 ? 50 : 0; // meta' con un premio
        mail_post(&f, &note);
    }
    unsigned with_prize = 0;
    for (unsigned k = 0; k < f.mail_count; k++) with_prize += mail_has_prize(&f.mail[k]);
    CHECK(f.mail_count == FARM_MAIL_MAX, "%u lettere", f.mail_count);
    CHECK(with_prize >= FARM_MAIL_MAX / 2 - 1, "le lettere con un premio restano: %u", with_prize);

    // Tutto nel file.
    f.reputation = 4;
    sim_advance(&f, &FD, &GD, T0 + 2 * SIM_MINUTES_PER_DAY, NULL);
    f.clients[C("lia")].points = 9;
    f.clients[C("lia")].reached = 3;
    f.legends_got[f.legends_got_n++] = 150;
    orders_contract_accept(&f, f.last_seen);
    char path[300];
    snprintf(path, sizeof(path), "%s/ordini.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK, "file");
    CHECK(same_state(&f, &g), "ordini, clienti, contratto e posta nel file");
    CHECK(g.orders[0].kind == f.orders[0].kind && g.orders[0].res[0] == f.orders[0].res[0] && g.next_order == f.next_order,
          "ordini");
    CHECK(g.clients[C("lia")].points == 9 && g.contract.active && g.contract.qty == f.contract.qty, "clienti e contratto");
    CHECK(g.mail_count == f.mail_count && g.legends_got_n == 1 && g.legends_got[0] == 150, "posta e collezione");
    farm_free(&g);
    farm_free(&f);
}

// --- Fase 5, blocco 3: Gazzetta, asta, venditore, baratto, concorsi -----------------------

// Primo minuto dopo `from` con quel giorno della settimana e quell'ora.
static int64_t next_at(int64_t from, int wday, int hour) {
    for (int64_t t = from - from % 60 + 60;; t += 60) {
        sim_date d;
        sim_date_from_minutes(t, &d);
        if (d.wday == wday && d.hour == hour && d.minute == 0) return t;
    }
}

static void test_gazette(void) {
    printf("Gazzetta\n");
    CHECK(FD.tip_count >= 5 && FD.news_count >= 5, "gazzetta.tsv");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    sim_advance(&f, &FD, &GD, T0 + 60, NULL);
    gazette g, h;
    int64_t morning = T0 / SIM_MINUTES_PER_DAY * SIM_MINUTES_PER_DAY + 7 * 60;
    gazette_build(&f, &FD, &GD, morning, &g);
    gazette_build(&f, &FD, &GD, morning + 21 * 60, &h); // 4 del mattino dopo: ancora lo stesso numero
    CHECK(!memcmp(&g, &h, sizeof(g)), "il numero cambia alle 6");
    gazette_build(&f, &FD, &GD, morning + 23 * 60, &h);
    CHECK(h.date.day != g.date.day, "numero nuovo alle 6");
    CHECK(g.weather == sim_weather_for(g.date.year, g.date.month, g.date.day) && !g.forecast_n, "meteo, senza Torre");
    CHECK(g.trend_n >= 1 && g.trend_res[0] == R("bacche"), "tendenza delle Bacche");
    sim_date d1;
    sim_date_from_minutes(morning + SIM_MINUTES_PER_DAY, &d1);
    float ratio = market_factor(&FD, R("bacche"), &d1) / market_factor(&FD, R("bacche"), &g.date);
    CHECK(g.trend[0] > ratio - 1e-4f && g.trend[0] < ratio + 1e-4f, "tendenza = prezzo di domani / oggi");
    CHECK(g.tip >= 0 && g.news >= 0 && g.news_mon, "consiglio e notizia");
    char txt[300];
    CHECK(gazette_news_text(&f, &FD, &g, LANG_IT, txt, sizeof(txt)) && !strstr(txt, "{nome}") &&
          strstr(txt, f.mons[farm_mon_find(&f, g.news_mon)].nickname), "notizia: %s", txt);
    f.places[P("torre")].owned = true;
    gazette_build(&f, &FD, &GD, morning, &g);
    CHECK(g.forecast_n == 1 && g.forecast[0] == sim_weather_for(d1.year, d1.month, d1.day), "previsioni della Torre");
    f.places[P("torre")].level = 2;
    gazette_build(&f, &FD, &GD, morning, &g);
    CHECK(g.forecast_n == 2, "Torre al livello 2");
    f.places[P("torre")].level = 5;
    gazette_build(&f, &FD, &GD, morning, &g);
    CHECK(g.forecast_n == 3, "Torre al livello 5");

    // Sabato: fiera e asta domani, con l'anteprima dei lotti (senza le offerte degli NPC).
    int64_t sat = next_at(T0, 6, 7);
    gazette_build(&f, &FD, &GD, sat, &g);
    CHECK(g.fair_tomorrow && g.auction_tomorrow && !g.fair_today, "fiera e asta domani");
    farm_lot lots[FARM_LOTS];
    trade_auction_lots(&FD, &GD, orders_week(sat), lots);
    for (unsigned k = 0; k < FARM_LOTS; k++)
        CHECK(g.lots[k].kind == lots[k].kind && g.lots[k].res == lots[k].res && !g.lots[k].rival, "anteprima del lotto %u", k);
    // Venditore: annunciato il giorno prima.
    unsigned announced = 0, visits = 0;
    for (int day = 0; day < 28; day++) {
        int64_t t = morning + (int64_t)day * SIM_MINUTES_PER_DAY;
        gazette_build(&f, &FD, &GD, t, &g);
        int64_t st[TRADE_VENDOR_VISITS];
        unsigned n = trade_vendor_visits(t + SIM_MINUTES_PER_DAY, false, st);
        bool tomorrow = false;
        for (unsigned k = 0; k < n; k++) tomorrow |= st[k] / SIM_MINUTES_PER_DAY == t / SIM_MINUTES_PER_DAY + 1;
        CHECK(g.vendor_tomorrow == tomorrow, "annuncio del venditore");
        announced += g.vendor_tomorrow;
        visits += g.vendor_today;
    }
    CHECK(announced >= 4 && visits >= 4, "%u annunci, %u visite in 4 settimane", announced, visits);
    // Voce sul cliente speciale.
    f.reputation = 7;
    sim_date dd;
    sim_date_from_minutes(morning, &dd);
    unsigned lday = orders_legend_day(dd.year, dd.month);
    int64_t before = morning + (int64_t)((int)lday - 2 - dd.day) * SIM_MINUTES_PER_DAY;
    gazette_build(&f, &FD, &GD, before, &g);
    if (lday > (unsigned)dd.day + 2) CHECK(g.legend_rumor, "voce sulla Viaggiatrice");
    f.legend_month = dd.year * 12 + dd.month - 1;
    gazette_build(&f, &FD, &GD, before, &g);
    CHECK(!g.legend_rumor, "nessuna voce se e' gia' passata");
    farm_free(&f);
}

static void test_auction(void) {
    printf("asta della domenica\n");
    farm_lot a[FARM_LOTS], b[FARM_LOTS];
    for (int32_t w = 100; w < 140; w++) {
        trade_auction_lots(&FD, &GD, w, a);
        trade_auction_lots(&FD, &GD, w, b);
        CHECK(!memcmp(a, b, sizeof(a)), "lotti fissi per la settimana");
        for (unsigned k = 0; k < FARM_LOTS; k++) {
            CHECK(a[k].kind && a[k].value && a[k].rival >= a[k].value * 9 / 10 && a[k].rival < a[k].value * 3 / 2,
                  "lotto %u: valore %u, rivale %u", k, a[k].value, a[k].rival);
            for (unsigned j = 0; j < k; j++)
                CHECK(a[j].kind != a[k].kind || a[j].res != a[k].res, "lotti diversi");
        }
    }
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int64_t sat = next_at(T0, 6, 10), sun = next_at(T0, 0, 10);
    sim_advance(&f, &FD, &GD, sat, NULL);
    f.money = 1000000;
    CHECK(trade_bid(&f, &FD, &GD, 0, 100, sat) == TRADE_CLOSED, "il sabato no");
    sim_advance(&f, &FD, &GD, sun, NULL);
    farm_lot l0 = f.auction.lots[0], l1 = f.auction.lots[1];
    CHECK(trade_bid(&f, &FD, &GD, 0, l0.rival + 1, sun) == TRADE_OK && f.money == 1000000 - (int64_t)l0.rival - 1,
          "offerta: ₽ tolti subito");
    CHECK(trade_bid(&f, &FD, &GD, 0, l0.rival, sun) == TRADE_LOW_BID, "offerta piu' bassa");
    CHECK(trade_bid(&f, &FD, &GD, 1, l1.rival, sun) == TRADE_OK, "offerta pari al rivale: perde");
    CHECK(trade_bid(&f, &FD, &GD, 3, 10, sun) == TRADE_ARGS, "lotto inesistente");
    int64_t keep = f.money;
    f.money = 5;
    CHECK(trade_bid(&f, &FD, &GD, 2, 100, sun) == TRADE_NO_MONEY, "senza soldi");
    f.money = keep;
    sim_report rep;
    unsigned mails = f.mail_count;
    sim_advance(&f, &FD, &GD, sun + 10 * 60, &rep); // fino alle 20
    CHECK(rep.auctions_won == 1 && f.auction.resolved && f.mail_count == mails + 2, "asta chiusa");
    CHECK(trade_bid(&f, &FD, &GD, 2, 100, f.last_seen) == TRADE_CLOSED, "dopo le 20");
    farm_mail *won = &f.mail[mails], *lost = &f.mail[mails + 1];
    CHECK(won->kind == MAIL_AUCTION_WON && lost->kind == MAIL_AUCTION_LOST && lost->money == l1.rival, "lettere");
    CHECK(mail_claim(&f, &FD, &GD, mails + 1, NULL) == MAIL_CLAIM_OK && f.money == keep + (int64_t)l1.rival,
          "offerta restituita");
    int mon;
    CHECK(mail_claim(&f, &FD, &GD, mails, &mon) == MAIL_CLAIM_OK, "lotto ritirato");
    if (l0.kind == LOT_EGG)
        CHECK(mon >= 0 && farm_mon_is_egg(&f.mons[mon]) && (f.mons[mon].flags & FARM_MON_SHINY), "uovo cromatico");
    else
        CHECK(farm_stock_count_stars(&f.stock, l0.res, l0.stars) >= l0.qty, "risorse del lotto");
    farm_free(&f);

    // Uovo cromatico garantito (con la ROM): si accoglie dalla lettera.
    farm_mail m = {.kind = MAIL_AUCTION_WON, .client = -1, .res = -1, .species = (uint16_t)species_id("Eevee"),
                   .stars = MAIL_FLAG_EGG | MAIL_FLAG_SHINY, .pid = 77};
    farm_new(&f, &FD, &GD, T0);
    mail_post(&f, &m);
    CHECK(mail_claim(&f, &FD, &GD, 0, &mon) == MAIL_CLAIM_OK && farm_mon_is_egg(&f.mons[mon]) &&
          (f.mons[mon].flags & FARM_MON_SHINY) && f.mons[mon].egg_left > 0, "uovo dalla lettera");
    farm_free(&f);
}

static void test_vendor(void) {
    printf("venditore ambulante\n");
    unsigned eggs = 0, seen = 0;
    for (int w = 0; w < 30; w++) {
        int64_t t = T0 + (int64_t)w * 7 * SIM_MINUTES_PER_DAY;
        int64_t st[TRADE_VENDOR_VISITS];
        unsigned n = trade_vendor_visits(t, false, st);
        CHECK(n >= 1 && n <= 2, "%u visite", n);
        for (unsigned k = 0; k < n; k++) {
            sim_date d;
            sim_date_from_minutes(st[k], &d);
            CHECK(orders_week(st[k]) == orders_week(t) && d.hour >= 9 && d.hour <= 16 && !d.minute, "visita");
            if (k) CHECK(st[k] / SIM_MINUTES_PER_DAY != st[0] / SIM_MINUTES_PER_DAY, "giorni diversi");
        }
        farm f;
        farm_new(&f, &FD, &GD, T0);
        vendor_view v;
        trade_vendor(&f, &FD, &GD, st[0] - 1, &v);
        CHECK(!v.present, "non ancora arrivato");
        trade_vendor(&f, &FD, &GD, st[0] + 10, &v);
        CHECK(v.present && v.n >= 4 && v.n <= FARM_VENDOR_ITEMS && v.end == st[0] + 240, "presente %u cose", v.n);
        for (unsigned k = 0; k < v.n; k++) {
            const vendor_item *it = &v.items[k];
            if (it->kind == VENDOR_EGG) {
                eggs++;
                continue;
            }
            seen++;
            CHECK(it->price * 100 >= FD.res[it->res].price * 360u && it->limit >= 1, "prezzo da x3,6");
            sim_date d;
            sim_date_from_minutes(st[0], &d);
            CHECK(market_price(&FD, it->res, 1, &d) * 1.0f < it->price, "rivendibile con profitto");
        }
        // Acquisto.
        f.money = 1000000;
        unsigned item = v.items[0].kind == VENDOR_EGG && v.n > 1 ? 1 : 0;
        unsigned limit = v.items[item].limit;
        CHECK(trade_vendor_buy(&f, &FD, &GD, item, limit + 1, st[0] + 10) == TRADE_SOLD_OUT, "oltre il limite");
        CHECK(trade_vendor_buy(&f, &FD, &GD, item, limit, st[0] + 10) == TRADE_OK &&
              f.money == 1000000 - (int64_t)limit * v.items[item].price, "acquisto");
        CHECK(trade_vendor_left(&f, &v, item) == 0 && trade_vendor_buy(&f, &FD, &GD, item, 1, st[0] + 20) == TRADE_SOLD_OUT,
              "esaurito");
        CHECK(trade_vendor_buy(&f, &FD, &GD, item, 1, st[0] + 240) == TRADE_CLOSED, "se ne e' andato");
        if (v.items[0].kind == VENDOR_EGG) {
            unsigned mails = f.mail_count;
            CHECK(trade_vendor_buy(&f, &FD, &GD, 0, 1, st[0] + 10) == TRADE_OK && f.mail_count == mails + 1 &&
                  f.mail[mails].kind == MAIL_VENDOR_EGG && (f.mail[mails].stars & MAIL_FLAG_EGG), "uovo per posta");
        }
        farm_free(&f);
    }
    printf("  %u oggetti e %u uova in 30 settimane\n", seen, eggs);
    CHECK(!FD.rom || eggs > 0, "nessun uovo con la ROM");
    if (FD.rom) {
        unsigned egg_lots = 0;
        farm_lot l[FARM_LOTS];
        for (int32_t w = 100; w < 160; w++) {
            trade_auction_lots(&FD, &GD, w, l);
            for (unsigned k = 0; k < FARM_LOTS; k++)
                if (l[k].kind == LOT_EGG) {
                    egg_lots++;
                    CHECK(l[k].species && !fd_is_legend(&FD, l[k].species) && l[k].value == 6000, "uovo all'asta");
                }
        }
        printf("  %u uova all'asta in 60 settimane\n", egg_lots);
        CHECK(egg_lots > 5, "uova all'asta");
    }
}

static void test_barter(void) {
    printf("baratto\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    for (int day = 0; day < 30; day++) {
        int64_t t = T0 + (int64_t)day * SIM_MINUTES_PER_DAY;
        trade_barter_refresh(&f, &FD, t);
        CHECK(f.barter.n >= 2 && f.barter.n <= 3, "%u scambi", f.barter.n);
        for (unsigned k = 0; k < f.barter.n; k++) {
            const farm_barter *o = &f.barter.offers[k];
            float give = (float)o->give_qty * FD.res[o->give].price, get = (float)o->get_qty * FD.res[o->get].price;
            CHECK(orders_can_make(&f, &FD, o->give) && o->give != o->get, "si da' cio' che la fattoria fa");
            CHECK(get <= give * 0.9f + 0.01f && get >= give * 0.75f, "si riceve il 90%%: %.0f per %.0f", get, give);
        }
    }
    int64_t t = T0 + 31 * SIM_MINUTES_PER_DAY;
    trade_barter_refresh(&f, &FD, t);
    farm_barter o = f.barter.offers[0];
    CHECK(trade_barter_accept(&f, &FD, 0, t) == TRADE_NO_STOCK, "senza merce");
    farm_stock_add(&f.stock, o.give, 2, o.give_qty);
    CHECK(trade_barter_accept(&f, &FD, 0, t) == TRADE_OK && farm_stock_count(&f.stock, o.get) == o.get_qty &&
          !farm_stock_count(&f.stock, o.give), "scambio");
    CHECK(trade_barter_accept(&f, &FD, 0, t) == TRADE_DONE, "una volta al giorno");
    trade_barter_refresh(&f, &FD, t + SIM_MINUTES_PER_DAY);
    CHECK(!f.barter.offers[0].taken, "offerte nuove a mezzanotte");
    farm_free(&f);
}

static void test_contest(void) {
    printf("concorsi settimanali\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int64_t mon = next_at(T0, 1, 9);
    sim_advance(&f, &FD, &GD, mon, NULL);
    farm_contest *c = &f.contest;
    CHECK(c->week == orders_week(mon) && c->res >= 0 && fd_recipe_find(&FD, -1, -1) == -1, "prodotto della settimana");
    for (unsigned k = 0; k < 3; k++) CHECK(c->rivals[k] >= 140 && c->rivals[k] < 260, "rivale %u", c->rivals[k]);
    CHECK(trade_contest_deliver(&f, &FD, mon) == TRADE_NO_STOCK, "senza prodotti");
    farm_stock_add(&f.stock, c->res, 3, 4);
    farm_stock_add(&f.stock, c->res, 1, 3);
    unsigned score = trade_contest_preview(&f, &FD);
    CHECK(score == (4 * 3 + 1) * 20 + 10, "punteggio %u: le 5 migliori", score);
    CHECK(trade_contest_deliver(&f, &FD, mon) == TRADE_OK && c->score == score && farm_stock_count(&f.stock, c->res) == 2,
          "consegna");
    CHECK(trade_contest_deliver(&f, &FD, mon) == TRADE_DONE, "una consegna a settimana");
    unsigned rank = 1;
    for (unsigned k = 0; k < 3; k++) rank += c->rivals[k] >= score;
    sim_report rep;
    int64_t sun = next_at(mon, 0, 21);
    unsigned mails = f.mail_count;
    sim_advance(&f, &FD, &GD, sun, &rep);
    CHECK(rep.contest_rank == rank && f.contest.resolved, "posto %u", rep.contest_rank);
    int letter = -1;
    for (unsigned k = mails; k < f.mail_count; k++)
        if (f.mail[k].kind == MAIL_CONTEST) letter = (int)k;
    CHECK(letter >= 0 && f.mail[letter].param == rank, "lettera del concorso");
    if (rank <= 3) CHECK(f.medals[rank - 1] == 1 && mail_has_prize(&f.mail[letter]), "medaglia e premio");
    // Settimana dopo, 5 unita' a 3 stelle con il laboratorio al livello 3: oro sicuro.
    int64_t mon2 = next_at(sun, 1, 9);
    sim_advance(&f, &FD, &GD, mon2, NULL);
    unsigned gold = f.medals[0];
    for (unsigned k = 0; k < FD.recipe_count; k++)
        if (FD.recipes[k].product == c->res) f.places[FD.recipes[k].place].owned = true, f.places[FD.recipes[k].place].level = 3;
    farm_stock_add(&f.stock, c->res, 3, 5);
    CHECK(trade_contest_deliver(&f, &FD, mon2) == TRADE_OK && c->score >= 300 + 30, "punteggio alto %u", c->score);
    sim_advance(&f, &FD, &GD, next_at(mon2, 0, 22), &rep);
    CHECK(rep.contest_rank == 1 && f.medals[0] == gold + 1, "oro");
    CHECK(trade_contest_deliver(&f, &FD, f.last_seen) == TRADE_CLOSED, "chiuso la domenica sera");
    farm_free(&f);
}

static void test_week_file(void) {
    printf("asta, baratto e concorso nel file\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int64_t sun = next_at(T0, 0, 10);
    sim_advance(&f, &FD, &GD, sun, NULL);
    f.money = 100000;
    trade_bid(&f, &FD, &GD, 1, 1234, sun);
    f.barter.offers[0].taken = true;
    f.contest.delivered = true;
    f.contest.score = 222;
    f.medals[2] = 4;
    f.vendor.visit = sun - 100;
    f.vendor.bought[3] = 2;
    char path[300];
    snprintf(path, sizeof(path), "%s/settimana.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK, "file");
    CHECK(same_state(&f, &g), "stato identico");
    CHECK(g.auction.lots[1].bid == 1234 && g.barter.offers[0].taken && g.contest.score == 222 && g.medals[2] == 4 &&
          g.vendor.bought[3] == 2, "valori");
    farm_free(&g);
    farm_free(&f);
}

static int W(const char *key) {
    int w = fd_work_find(&FD, key);
    if (w < 0) printf("opera %s mancante\n", key), exit(2);
    return w;
}

static void test_town_levels_and_works(void) {
    printf("paese e opere\n");
    CHECK(FD.work_count == 6, "%u opere", FD.work_count);
    const fd_work *bridge = &FD.works[W("ponte")];
    CHECK(W("ponte") == 0 && bridge->fx == WORK_FX_EXPLORE && bridge->n == 2 && bridge->res[0] == R("legna") &&
          bridge->qty[0] == 300 && bridge->qty[1] == 80, "Ponte sul fiume");
    CHECK(FD.works[W("mulino")].places == (1ull << P("cucina") | 1ull << P("caseificio")), "luoghi del Mulino");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    CHECK(town_level(&f, &FD) == 1 && f.town.level == 1 && f.town.work == -1, "Borgo");
    f.reputation = 2;
    CHECK(town_level(&f, &FD) == 2, "Villaggio");
    f.reputation = 6;
    CHECK(town_level(&f, &FD) == 2, "il Paese vuole un'opera");
    f.town.done = 1;
    CHECK(town_level(&f, &FD) == 3, "Paese");
    f.reputation = 9;
    f.town.done = 0x7;
    CHECK(town_level(&f, &FD) == 4, "Cittadina");
    f.reputation = 10;
    CHECK(town_level(&f, &FD) == 4, "la Citta' vuole 5 opere");
    f.town.done = 0x1F;
    CHECK(town_level(&f, &FD) == 5 && town_works_done(&f, &FD) == 5, "Citta'");
    town_check_level(&f, &FD, T0);
    unsigned letters = 0;
    for (unsigned k = 0; k < f.mail_count; k++)
        if (f.mail[k].kind == MAIL_TOWN_LEVEL) {
            CHECK(f.mail[k].param == 2 + letters, "lettera del livello");
            letters++;
        }
    CHECK(letters == 4 && f.town.level == 5, "%u lettere dei livelli", letters);
    town_check_level(&f, &FD, T0 + 60);
    CHECK(f.mail_count == letters, "le lettere arrivano una volta");
    farm_free(&f);

    // Donazioni a rate.
    farm_new(&f, &FD, &GD, T0);
    uint32_t got;
    CHECK(town_current_work(&f, &FD) == W("ponte"), "prima opera");
    CHECK(town_donate(&f, &FD, 0, 10, T0, &got) == TOWN_NO_STOCK && !got, "magazzino vuoto");
    CHECK(town_donate(&f, &FD, 5, 10, T0, &got) == TOWN_ARGS, "richiesta sbagliata");
    farm_stock_add(&f.stock, R("legna"), 1, 200);
    farm_stock_add(&f.stock, R("legna"), 3, 150);
    farm_stock_add(&f.stock, R("lingotto"), 2, 100);
    CHECK(town_donate(&f, &FD, 0, 1000, T0, &got) == TOWN_OK && got == 300, "si dona solo quello che manca");
    CHECK(farm_stock_count_stars(&f.stock, R("legna"), 3) == 50 && farm_stock_count(&f.stock, R("legna")) == 50,
          "prima le stelle basse");
    unsigned price_l = FD.res[R("legna")].price, price_i = FD.res[R("lingotto")].price;
    CHECK(f.rep_points == 300 * price_l / TOWN_REP_VALUE && f.town.rep_value == 300 * price_l % TOWN_REP_VALUE,
          "reputazione dal valore donato");
    unsigned pct = town_work_percent(&f, &FD);
    CHECK(pct == 300 * price_l * 100 / (300 * price_l + 80 * price_i), "percentuale %u", pct);
    CHECK(town_donate(&f, &FD, 0, 5, T0, &got) == TOWN_FULL, "legna gia' abbastanza");
    CHECK(town_donate(&f, &FD, 1, 30, T0, &got) == TOWN_OK && got == 30 && !town_work_done(&f, 0), "a rate");
    CHECK(town_donate(&f, &FD, 1, 60, T0 + 5, &got) == TOWN_OK && got == 50, "ultima rata");
    CHECK(town_work_done(&f, 0) && f.town.work == -1 && !f.town.given[0], "Ponte finito");
    CHECK(f.rep_points == (300 * price_l + 80 * price_i) / TOWN_REP_VALUE, "punti in tutto");
    const farm_mail *last = &f.mail[f.mail_count - 1];
    CHECK(last->kind == MAIL_WORK_DONE && last->param == 0 && !mail_has_prize(last), "lettera del sindaco");
    CHECK(town_current_work(&f, &FD) == W("faro") && town_work_percent(&f, &FD) == 0, "si passa al Faro");
    // Un ordine da almeno un punto per prodotto: al massimo 120 x 11 x 1,3 ₽ di valore per punto.
    CHECK(TOWN_REP_VALUE > 120 * 11 * 13 / 10, "donare rende meno degli ordini");

    // Bonus.
    town_fx fx;
    f.town.done = 0x3F;
    town_effects(&f, &FD, &fx);
    CHECK(fx.explore == 0.8f && fx.dock == 1 && fx.attract == 20 && fx.health == 0.5f, "bonus delle opere");
    CHECK(fx.prod[P("cucina")] == 1.15f && fx.prod[P("caseificio")] == 1.15f && fx.prod[P("orto")] == 1.0f,
          "Mulino comune");
    CHECK(fx.sun[P("orto")] == 1.1f && fx.sun[P("frutteto")] == 1.1f && fx.sun[P("cucina")] == 1.0f, "Acquedotto");
    CHECK(town_current_work(&f, &FD) == -1 && town_donate(&f, &FD, 0, 1, T0, &got) == TOWN_NO_WORK, "tutte finite");
    farm_free(&f);

    // Acquedotto: +10% all'Orto solo col sole.
    farm_new(&f, &FD, &GD, T0);
    int bid = mon_by_name(&f, "Bidoof");
    int64_t sun = day_with(WEATHER_SUN), rain = day_with(WEATHER_RAIN);
    float r_sun = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, sun), r_rain = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, rain);
    f.town.done = 1u << W("acquedotto");
    float r_sun2 = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, sun), r_rain2 = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, rain);
    CHECK(r_sun2 > r_sun * 1.099f && r_sun2 < r_sun * 1.101f && r_rain2 == r_rain, "Acquedotto col sole");
    farm_free(&f);

    // Ponte: esplorazione piu' corta, stesso bottino.
    explore_farm(&f);
    f.town.done = 1u << W("ponte");
    unsigned team[2] = {(unsigned)mon_by_name(&f, "Combee"), (unsigned)mon_by_name(&f, "Bidoof")};
    CHECK(away_explore(&f, &FD, &GD, region_of("foresta"), 8, team, 2) == AWAY_OK, "partenza col Ponte");
    const farm_trip *tr = &f.trips[f.mons[team[0]].trip];
    CHECK(tr->end - tr->start == 384 && tr->qty == 8, "8 ore diventano 6,4");
    farm_free(&f);
}

static void test_town_market_and_visits(void) {
    printf("mercato coperto, stazione e citta'\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int16_t b[TOWN_MARKET_BOOSTED];
    unsigned n = town_market_boosted(&FD, T0, b);
    CHECK(n == 3 && b[0] != b[1] && b[1] != b[2] && b[0] != b[2], "3 risorse diverse");
    int r = b[0];
    unsigned demand = FD.res[r].demand, boosted = (unsigned)((float)demand * 1.2f + 0.5f);
    CHECK(town_market_demand(&f, &FD, r, T0) == demand, "sotto il livello 3 niente");
    uint64_t q1 = market_quote(&f, &FD, r, 1, boosted, T0);
    f.reputation = 4;
    f.town.done = 1;
    CHECK(town_market_demand(&f, &FD, r, T0) == boosted, "domanda +20%%");
    uint64_t q3 = market_quote(&f, &FD, r, 1, boosted, T0);
    CHECK(boosted == demand || q3 > q1, "si vende di piu' a prezzo pieno");
    int16_t b2[TOWN_MARKET_BOOSTED];
    town_market_boosted(&FD, T0 + SIM_MINUTES_PER_DAY, b2);
    unsigned other = 0;
    for (int d = 1; d < 10; d++) {
        town_market_boosted(&FD, T0 + d * SIM_MINUTES_PER_DAY, b2);
        other += memcmp(b, b2, sizeof(b)) != 0;
    }
    CHECK(other >= 8, "cambiano ogni giorno");

    // Stazione: una visita in piu' del venditore, in un giorno libero.
    for (int w = 0; w < 30; w++) {
        int64_t t = T0 + (int64_t)w * 7 * SIM_MINUTES_PER_DAY;
        int64_t a[TRADE_VENDOR_VISITS], e[TRADE_VENDOR_VISITS];
        unsigned na = trade_vendor_visits(t, false, a), ne = trade_vendor_visits(t, true, e);
        CHECK(ne == na + 1 && !memcmp(a, e, na * sizeof(a[0])), "visita in piu'");
        for (unsigned k = 0; k < na; k++) CHECK(e[na] / SIM_MINUTES_PER_DAY != a[k] / SIM_MINUTES_PER_DAY, "giorno libero");
        CHECK(orders_week(e[na]) == orders_week(t), "stessa settimana");
    }
    f.reputation = 7;
    f.town.done = 0x7;
    int64_t a[TRADE_VENDOR_VISITS];
    unsigned na = trade_vendor_visits(T0, true, a);
    vendor_view v;
    trade_vendor(&f, &FD, &GD, a[na - 1] + 30, &v);
    CHECK(v.present && v.start == a[na - 1], "il venditore della stazione");
    farm_free(&f);

    // Citta': grande fiera la prima domenica del mese.
    farm_new(&f, &FD, &GD, T0);
    f.reputation = 10;
    f.town.done = 0x1F;
    unsigned grand = 0, normal = 0;
    int64_t t = T0;
    for (int k = 0; k < 6; k++) {
        t = next_at(t, 0, 8);
        sim_advance(&f, &FD, &GD, t, NULL);
        sim_date d;
        sim_date_from_minutes(t, &d);
        farm_order *o = &f.orders[FARM_SLOT_FAIR];
        CHECK(o->kind == ORDER_FAIR, "fiera");
        if (d.day <= 7) {
            CHECK(o->rep == ORDERS_GRAND_FAIR_REP, "grande fiera");
            grand++;
        } else {
            CHECK(o->rep == 5, "fiera normale");
            normal++;
        }
        memset(o, 0, sizeof(*o));
    }
    CHECK(grand >= 1 && normal >= 1, "%u grandi fiere", grand);
    farm_free(&f);

    // Citta': il cliente speciale due volte al mese.
    farm_new(&f, &FD, &GD, sim_minutes_from_date(2026, 8, 1, 0, 0));
    f.reputation = 10;
    f.town.done = 0x1F;
    f.places[P("dormitorio")].level = 5;
    story_set_profile(&f, "", 1, 1); // compleanno fuori dal mese: niente cliente speciale in piu'
    unsigned legends = 0;
    for (int d = 1; d <= 31; d++) {
        sim_advance(&f, &FD, &GD, sim_minutes_from_date(2026, 8, d, 23, 0), NULL);
        farm_order *o = &f.orders[FARM_SLOT_LEGEND];
        if (o->kind == ORDER_LEGEND) legends++, memset(o, 0, sizeof(*o));
    }
    CHECK(legends == 2, "%u visite del cliente speciale", legends);
    unsigned d1 = orders_legend_day(2026, 8), d2 = town_legend_day2(2026, 8);
    CHECK(d2 >= 1 && d2 <= 28 && (d1 > d2 ? d1 - d2 : d2 - d1) == 14, "nell'altra meta' del mese");
    farm_free(&f);
}

static void test_town_tickets(void) {
    printf("fattoria didattica\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int bid = mon_by_name(&f, "Bidoof");
    CHECK(town_ticket_level(&f, &FD) == 0, "niente Biglietteria");
    CHECK(town_mon_points(&f, &FD, (unsigned)bid) == 1 && town_attraction(&f, &FD) == 1, "un Pokemon comune");
    int64_t day = sim_minutes_from_date(2026, 6, 12, 0, 0);
    sim_report rep;
    sim_advance(&f, &FD, &GD, day + 21 * 60, &rep);
    CHECK(!rep.tickets && !f.town.ticket_day, "senza Biglietteria nessun incasso");
    f.places[P("biglietteria")].owned = true;
    CHECK(town_ticket_level(&f, &FD) == 1 && town_attraction_cap(1) == 30 && town_attraction_cap(5) == 150, "tetto");
    int64_t money = f.money;
    sim_advance(&f, &FD, &GD, day + SIM_MINUTES_PER_DAY + 21 * 60, &rep);
    unsigned expect = 10 * 1 * town_ticket_price(1) / 10;
    CHECK(rep.tickets == expect && f.town.ticket_last == expect && f.town.ticket_total == expect, "%u ₽", rep.tickets);
    CHECK(f.money - money >= (int64_t)expect, "incasso nei ₽");
    // Cromatico x3, leggendario 15, Piazza +20, tetto e stazione.
    f.mons[bid].flags |= FARM_MON_SHINY;
    CHECK(town_mon_points(&f, &FD, (unsigned)bid) == 3, "cromatico x3");
    int leg = add_plain(&f, "Mewtwo", 70, 4321);
    f.mons[leg].place = (int16_t)P("miniera");
    CHECK(town_mon_points(&f, &FD, (unsigned)leg) == 15, "leggendario");
    f.mons[leg].place = -1;
    CHECK(town_mon_points(&f, &FD, (unsigned)leg) == 0, "a riposo non conta");
    f.mons[leg].place = (int16_t)P("pensione");
    CHECK(town_mon_points(&f, &FD, (unsigned)leg) == 0, "in un servizio non conta");
    f.mons[leg].place = -1;
    f.town.done = 1u << W("piazza");
    CHECK(town_attraction(&f, &FD) == 23, "Piazza");
    f.reputation = 7;
    f.town.done |= 0x7;
    unsigned a = town_attraction(&f, &FD);
    unsigned cap = town_attraction_cap(1);
    sim_advance(&f, &FD, &GD, day + 2 * SIM_MINUTES_PER_DAY + 21 * 60, &rep);
    expect = (a < cap ? a : cap) * 10 * town_ticket_price(1) * TOWN_STATION_PERCENT / 1000;
    CHECK(rep.tickets == expect, "stazione e tetto: %u invece di %u", rep.tickets, expect);
    // Partita nata alle 15: contano le ore piene simulate dopo (16..19).
    farm g;
    farm_new(&g, &FD, &GD, day + 3 * SIM_MINUTES_PER_DAY + 15 * 60);
    g.places[P("biglietteria")].owned = true;
    g.places[P("biglietteria")].level = 3;
    sim_advance(&g, &FD, &GD, day + 3 * SIM_MINUTES_PER_DAY + 21 * 60, &rep);
    CHECK(rep.tickets == 4 * 1 * town_ticket_price(3) / 10, "4 ore contate (dalle 16): %u", rep.tickets);
    farm_free(&g);

    // File.
    f.town.work = (int8_t)W("ambulatorio");
    f.town.given[0] = 7;
    f.town.given[1] = 9;
    f.town.rep_value = 123;
    f.town.legend2_month = 777;
    char path[300];
    snprintf(path, sizeof(path), "%s/paese.pkf", TMP);
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK, "file");
    CHECK(same_state(&f, &g), "stato identico");
    CHECK(g.town.work == W("ambulatorio") && g.town.given[0] == 7 && g.town.given[1] == 9 && g.town.done == f.town.done &&
          g.town.ticket_total == f.town.ticket_total && g.town.legend2_month == 777, "valori del paese");
    farm_free(&g);
    farm_free(&f);
}

// Con la ROM: i punti seguono le fasce dell'Agenzia (BST).
static void test_town_tiers(void) {
    printf("fattoria didattica con le fasce\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    static const char *const NAMES[] = {"Bidoof", "Pikachu", "Lapras", "Dragonite"};
    static const uint8_t PTS[TIER_COUNT] = {1, 2, 4, 8};
    for (unsigned k = 0; k < 4; k++) {
        int m = add_plain(&f, NAMES[k], 30, 777 + k);
        f.mons[m].place = (int16_t)P("orto");
        int tier = roster_tier_of(FD.rom->bst[f.mons[m].species]);
        CHECK(tier >= 0 && town_mon_points(&f, &FD, (unsigned)m) == PTS[tier], "%s: fascia %d", NAMES[k], tier);
    }
    farm_free(&f);
}

static void test_build(void) {
    printf("acquisti e potenziamenti\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int lago = P("lago"), orto = P("orto");
    f.money = 4000;
    CHECK(build_buy(&f, &FD, orto) == BUILD_OWNED, "l'Orto e' gia' tuo");
    CHECK(build_buy(&f, &FD, lago) == BUILD_NO_MONEY && !f.places[lago].owned, "Lago troppo caro");
    f.money = 6000;
    uint32_t pts = f.rep_points;
    CHECK(build_buy(&f, &FD, lago) == BUILD_OK && f.places[lago].owned && f.places[lago].level == 1 && f.money == 1000,
          "Lago comprato");
    CHECK(f.rep_points == pts + BUILD_BUY_REP, "reputazione dell'acquisto");
    CHECK(build_upgrade(&f, &FD, P("cratere")) == BUILD_NOT_OWNED, "non comprato");
    // Prezzi: x0,6 / x1,2 / x2,5 / x5 del prezzo (l'Orto vale 400).
    CHECK(build_upgrade_price(&FD, lago, 2) == 3000 && build_upgrade_price(&FD, lago, 5) == 25000, "prezzi del Lago");
    CHECK(build_upgrade_price(&FD, orto, 2) == 240 && build_upgrade_price(&FD, orto, 3) == 480, "prezzi dell'Orto");
    CHECK(build_upgrade_needs(&FD, orto, 2)->n == 0 && build_upgrade_needs(&FD, orto, 3)->n == 2, "materiali dal 3");
    f.money = 239;
    CHECK(build_upgrade(&f, &FD, orto) == BUILD_NO_MONEY, "₽ insufficienti");
    f.money = 100000;
    pts = f.rep_points;
    CHECK(build_upgrade(&f, &FD, orto) == BUILD_OK && f.places[orto].level == 2 && f.money == 100000 - 240, "Orto 2");
    CHECK(f.rep_points == pts + 1, "un punto per il livello 2");
    CHECK(build_upgrade(&f, &FD, orto) == BUILD_NO_MATERIALS && f.places[orto].level == 2, "mancano i materiali");
    farm_stock_add(&f.stock, R("legna"), 2, 30);
    farm_stock_add(&f.stock, R("lingotto"), 1, 6);
    int64_t money = f.money;
    CHECK(build_upgrade(&f, &FD, orto) == BUILD_OK && f.places[orto].level == 3 && f.money == money - 480, "Orto 3");
    CHECK(!farm_stock_count(&f.stock, R("legna")) && farm_stock_count(&f.stock, R("lingotto")) == 1, "materiali presi");
    f.places[orto].level = 5;
    CHECK(build_upgrade(&f, &FD, orto) == BUILD_MAX_LEVEL, "livello massimo");
    // Ogni materiale dei potenziamenti si puo' produrre.
    for (unsigned k = 0; k < 3; k++)
        for (unsigned l = 2; l <= FD_MAX_LEVEL; l++)
            for (unsigned j = 0; j < FD.upgrades[k][l].n; j++) {
                int r = FD.upgrades[k][l].res[j];
                bool made = FD.res[r].place >= 0;
                for (unsigned q = 0; q < FD.recipe_count; q++) made |= FD.recipes[q].product == r;
                CHECK(made, "materiale %s", FD.res[r].key);
            }
    farm_free(&f);
}

static void test_consumables(void) {
    printf("consumabili sui luoghi\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int orto = P("orto"), cucina = P("cucina"), lago = P("lago");
    CHECK(build_use(&f, &FD, orto, R("concime")) == BUILD_NO_STOCK, "niente Concime");
    farm_stock_add(&f.stock, R("concime"), 1, 3);
    farm_stock_add(&f.stock, R("batteria"), 1, 1);
    farm_stock_add(&f.stock, R("esca"), 1, 1);
    farm_stock_add(&f.stock, R("semi"), 1, 1);
    CHECK(build_use(&f, &FD, orto, R("bacche")) == BUILD_NOT_CONSUMABLE, "le Bacche non si usano");
    CHECK(build_use(&f, &FD, cucina, R("batteria")) == BUILD_NOT_OWNED, "Cucina non comprata");
    CHECK(build_use(&f, &FD, P("cratere"), R("concime")) == BUILD_NOT_OWNED, "Cratere non comprato");
    f.places[P("cratere")].owned = true;
    CHECK(build_use(&f, &FD, P("cratere"), R("concime")) == BUILD_WRONG_PLACE, "il Cratere e' al chiuso");
    CHECK(build_use(&f, &FD, orto, R("esca")) == BUILD_WRONG_PLACE, "l'Esca e' per il Lago");
    int bid = mon_by_name(&f, "Bidoof");
    int64_t t = T0 + 60;
    float before = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, t);
    CHECK(build_use(&f, &FD, orto, R("concime")) == BUILD_OK && f.places[orto].boost_until == T0 + 24 * 60, "Concime");
    float after = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, t);
    CHECK(after > before * 1.499f && after < before * 1.501f, "Orto x1,5");
    CHECK(sim_mon_rate(&f, &FD, &GD, (unsigned)bid, T0 + 24 * 60) < after, "dopo 24 ore finisce");
    CHECK(build_use(&f, &FD, orto, R("concime")) == BUILD_OK && f.places[orto].boost_until == T0 + 48 * 60, "si allunga");
    CHECK(build_use(&f, &FD, orto, R("semi")) == BUILD_OK && build_rare_boost(&f, &FD, orto, t) == BUILD_RARE_SEEDS,
          "Semi rari");
    f.places[lago].owned = true;
    CHECK(build_use(&f, &FD, lago, R("esca")) == BUILD_OK && build_rare_boost(&f, &FD, lago, t) == BUILD_RARE_BAIT &&
          build_rare_boost(&f, &FD, lago, T0 + 12 * 60) == 1.0f, "Esca per 12 ore");
    f.places[cucina].owned = true;
    CHECK(build_use(&f, &FD, cucina, R("batteria")) == BUILD_OK && build_boost(&f, &FD, cucina, t) == BUILD_BOOST_LAB,
          "Batteria");
    // Nel file.
    char path[300];
    snprintf(path, sizeof(path), "%s/consumabili.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && same_state(&f, &g), "file");
    CHECK(g.places[orto].boost_until == T0 + 48 * 60 && g.places[lago].rare_until == T0 + 12 * 60, "timer nel file");
    farm_free(&g);
    farm_free(&f);
}

static void test_rare(void) {
    printf("risorse rare\n");
    CHECK(FD.places[P("lago")].rare_n == 2 && FD.places[P("serra")].rare_n == 0, "rare.tsv");
    // Lago al livello 3, 4 e 5: rare solo dal 4, piu' spesso al 5; l'Esca le triplica.
    unsigned found[4] = {0};
    uint32_t made[4] = {0};
    for (int run = 0; run < 4; run++) {
        farm f;
        farm_new(&f, &FD, &GD, T0);
        int lago = P("lago"), bid = mon_by_name(&f, "Bidoof");
        f.places[lago].owned = true;
        f.places[lago].level = run == 3 ? 5 : (uint8_t)(3 + run);
        farm_set_choice(&f, &FD, lago, R("alghe"));
        farm_assign(&f, &FD, (unsigned)bid, lago, 0);
        if (run == 3) {
            farm_stock_add(&f.stock, R("esca"), 1, 20);
            for (int k = 0; k < 20; k++) build_use(&f, &FD, lago, R("esca"));
        }
        sim_report rep;
        for (int d = 0; d < 10; d++) {
            sim_advance(&f, &FD, &GD, f.last_seen + SIM_MINUTES_PER_DAY, &rep);
            found[run] += rep.rares;
            made[run] += rep.produced[R("alghe")];
            farm_collect(&f, lago);
            f.mons[bid].energy = FARM_ENERGY_MAX;
        }
        CHECK(farm_stock_count(&f.stock, R("perle")) + farm_stock_count(&f.stock, R("pietraidrica")) == found[run],
              "le rare arrivano in magazzino");
        farm_free(&f);
    }
    printf("  rare su %u/%u/%u/%u unita': %u, %u, %u, %u\n", made[0], made[1], made[2], made[3], found[0], found[1],
           found[2], found[3]);
    CHECK(!found[0], "niente rare al livello 3");
    CHECK(found[1] > 0 && found[2] > found[1], "piu' rare al livello 5");
    CHECK(found[3] > found[2] * 2, "l'Esca le triplica");
}

static void test_greenhouse(void) {
    printf("Serra\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int serra = P("serra"), orto = P("orto"), lago = P("lago");
    f.places[serra].owned = true;
    CHECK(!farm_set_choice(&f, &FD, serra, R("alghe")), "il Lago non e' comprato");
    CHECK(!farm_set_choice(&f, &FD, serra, R("erbe")), "erbe: l'Orto e' al livello 1");
    CHECK(farm_set_choice(&f, &FD, serra, R("bacche")), "Bacche dell'Orto");
    CHECK(!farm_set_choice(&f, &FD, serra, R("succo")), "solo risorse grezze");
    f.places[lago].owned = true;
    CHECK(farm_set_choice(&f, &FD, serra, R("alghe")), "Alghe del Lago");
    farm_set_choice(&f, &FD, serra, R("bacche"));
    int bid = mon_by_name(&f, "Bidoof");
    // Bidoof nell'Orto e poi nella Serra che copia l'Orto: meta' resa, senza stagione ne' meteo.
    int64_t sun = day_with(WEATHER_SUN), rain = day_with(WEATHER_RAIN);
    float o_sun = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, sun);
    farm_unassign(&f, (unsigned)bid);
    CHECK(farm_assign(&f, &FD, (unsigned)bid, serra, 0) == ASSIGN_OK, "nella Serra");
    float g_sun = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, sun), g_rain = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, rain);
    CHECK(g_sun == g_rain, "senza meteo");
    sim_date d;
    sim_date_from_minutes(sun, &d);
    float season = fd_season_mult(&FD, sim_season(&d), orto, R("bacche"));
    CHECK(g_sun > 0.0f && g_sun < o_sun / season * 0.5f * 1.001f && g_sun > o_sun / season * 0.5f / 1.3f, "meta' velocita'");
    CHECK(build_rare_base(&f, &FD, serra) == 0.0f, "niente rare");
    sim_advance(&f, &FD, &GD, T0 + 24 * 60, NULL);
    CHECK(farm_stock_count(&f.places[serra].deposit, R("bacche")) > 0, "la Serra produce Bacche");
    farm_free(&f);
}

static void test_services_rest(void) {
    printf("Silo, Terme, Palestra e Scuola\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int orto = P("orto"), silo = P("silo"), terme = P("terme"), gym = P("palestra"), school = P("scuola");
    // Silo: +25% per livello ai campi, non ai laboratori.
    CHECK(farm_capacity(&f, &FD, orto) == 24, "Orto senza Silo");
    f.places[silo].owned = true;
    CHECK(farm_capacity(&f, &FD, orto) == 30, "Silo 1");
    f.places[silo].level = 5;
    f.places[orto].level = 5;
    CHECK(farm_capacity(&f, &FD, orto) == 540, "Silo 5: +125%%");
    CHECK(farm_capacity(&f, &FD, P("cucina")) == 24, "il Silo non vale per i laboratori");
    farm_free(&f);

    // Terme: riposo x3 con 2 Carbone al giorno.
    farm_new(&f, &FD, &GD, T0);
    int bid = mon_by_name(&f, "Bidoof"), rog = mon_by_name(&f, "Roggenrola"), comb = mon_by_name(&f, "Combee");
    CHECK(farm_assign(&f, &FD, (unsigned)rog, terme, 0) == ASSIGN_NOT_OWNED, "Terme non comprate");
    f.places[terme].owned = true;
    f.places[gym].owned = true;
    f.places[school].owned = true;
    CHECK(farm_place_slots(&f, &FD, terme) == 2 && farm_place_slots(&f, &FD, school) == 2, "posti dei servizi");
    CHECK(farm_assign(&f, &FD, (unsigned)rog, terme, 0) == ASSIGN_OK, "Roggenrola alle Terme");
    CHECK(farm_assign(&f, &FD, (unsigned)rog, P("silo"), 0) == ASSIGN_NOT_WORK, "nel Silo non si sta");
    f.mons[rog].energy = 10.0f;
    f.mons[comb].energy = 10.0f;
    sim_advance(&f, &FD, &GD, T0 + 60, NULL);
    float normal = f.mons[comb].energy - 10.0f;
    CHECK(f.mons[rog].energy - 10.0f > normal * 0.99f && f.mons[rog].energy - 10.0f < normal * 1.01f,
          "senza Carbone riposo normale");
    farm_stock_add(&f.stock, R("carbone"), 1, 3);
    f.mons[rog].energy = 10.0f;
    f.mons[comb].energy = 10.0f;
    sim_advance(&f, &FD, &GD, T0 + 120, NULL);
    CHECK(f.mons[rog].energy - 10.0f > normal * 2.99f && f.mons[rog].energy - 10.0f < normal * 3.01f, "riposo x3");
    CHECK(farm_stock_count(&f.stock, R("carbone")) == 1, "2 Carbone al giorno");
    int64_t next_day = (T0 / SIM_MINUTES_PER_DAY + 1) * SIM_MINUTES_PER_DAY + 60;
    sim_advance(&f, &FD, &GD, next_day, NULL);
    CHECK(farm_stock_count(&f.stock, R("carbone")) == 1 && f.sv.spa_day != next_day / SIM_MINUTES_PER_DAY,
          "il giorno dopo non basta");

    // Palestra: EXP x3 con il cibo, senza fatica.
    farm_unassign(&f, (unsigned)rog);
    CHECK(farm_assign(&f, &FD, (unsigned)rog, gym, 0) == ASSIGN_OK, "Roggenrola in Palestra");
    uint32_t exp = f.mons[rog].exp;
    float en = f.mons[rog].energy;
    int64_t t = f.last_seen;
    sim_advance(&f, &FD, &GD, t + 120, NULL);
    CHECK(f.mons[rog].exp == exp && f.mons[rog].energy == en, "senza cibo niente allenamento");
    farm_stock_add(&f.stock, R("torta"), 1, 5);
    farm_stock_add(&f.stock, R("succo"), 1, 5);
    sim_advance(&f, &FD, &GD, t + 120 + 8 * 60, NULL);
    CHECK(f.mons[rog].exp >= exp + 8u * 8u * 3u && f.mons[rog].energy == en, "EXP x3 per 8 ore");
    CHECK(farm_stock_count(&f.stock, R("succo")) == 3 && farm_stock_count(&f.stock, R("torta")) == 5,
          "un cibo ogni 4 ore, il piu' economico");

    // Scuola: l'allievo impara dal maestro.
    farm_unassign(&f, (unsigned)rog);
    farm_unassign(&f, (unsigned)bid);
    CHECK(farm_assign(&f, &FD, (unsigned)bid, school, 0) == ASSIGN_OK &&
          farm_assign(&f, &FD, (unsigned)rog, school, 1) == ASSIGN_OK, "maestro e allievo");
    CHECK(services_school_set(&f, &FD, 1, orto) == SERV_ARGS && services_school_set(&f, &FD, 0, terme) == SERV_ARGS,
          "coppia o luogo sbagliati");
    CHECK(services_school_set(&f, &FD, 0, orto) == SERV_OK, "insegna l'Orto");
    uint32_t master = farm_job_points(&f, f.mons[bid].pid, f.mons[bid].otid, orto);
    t = f.last_seen;
    sim_advance(&f, &FD, &GD, t + 60, NULL);
    CHECK(farm_job_points(&f, f.mons[rog].pid, f.mons[rog].otid, orto) == 0, "maestro sotto il livello 6");
    farm_job_add(&f, f.mons[bid].pid, f.mons[bid].otid, orto, farm_job_points_for(6) - master);
    master = farm_job_points(&f, f.mons[bid].pid, f.mons[bid].otid, orto);
    sim_advance(&f, &FD, &GD, t + 120, NULL);
    unsigned per_min = (farm_traits(f.mons[rog].pid) & TRAIT_STUDIOUS) ? 13 : FARM_JOB_POINTS_PER_MIN;
    CHECK(farm_job_points(&f, f.mons[rog].pid, f.mons[rog].otid, orto) == 60 * per_min * SERVICES_SCHOOL_MULT,
          "mestiere x3");
    CHECK(farm_job_points(&f, f.mons[bid].pid, f.mons[bid].otid, orto) == master, "il maestro non lavora");
    sim_advance(&f, &FD, &GD, t + 7 * SIM_MINUTES_PER_DAY, NULL);
    CHECK(farm_job_points(&f, f.mons[rog].pid, f.mons[rog].otid, orto) == master, "fino al maestro");
    farm_free(&f);
}

static void test_services_trade(void) {
    printf("Bancarella, Museo e Molo\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int stall = P("bancarella"), museum = P("museo"), dock = P("molo"), bac = R("bacche");
    CHECK(services_stall_set(&f, &FD, 0, bac, 10) == SERV_NOT_OWNED, "Bancarella non comprata");
    f.places[stall].owned = true;
    CHECK(services_stall_set(&f, &FD, 1, bac, 10) == SERV_ARGS, "un posto al livello 1");
    CHECK(services_stall_set(&f, &FD, 0, bac, 10) == SERV_OK, "Bacche in vendita");
    farm_stock_add(&f.stock, bac, 1, 200);
    farm_unassign(&f, (unsigned)mon_by_name(&f, "Bidoof")); // niente Bacche nuove
    int64_t day = (T0 / SIM_MINUTES_PER_DAY + 1) * SIM_MINUTES_PER_DAY;
    sim_report rep;
    sim_advance(&f, &FD, &GD, day + 21 * 60, &rep);
    unsigned demand = town_market_demand(&f, &FD, bac, day + 12 * 60);
    CHECK(market_sold_today(&f, bac, day + 21 * 60) == demand, "venduta tutta la domanda (%u)",
          market_sold_today(&f, bac, day + 21 * 60));
    CHECK(rep.stall_money > 0, "%u ₽", rep.stall_money);
    sim_advance(&f, &FD, &GD, day + 3 * SIM_MINUTES_PER_DAY, NULL);
    CHECK(farm_stock_count(&f.stock, bac) == 10, "resta la scorta");

    // Museo.
    farm_stock_add(&f.stock, R("pietrafocaia"), 1, 3);
    farm_stock_add(&f.stock, R("fossile"), 1, 30);
    unsigned pts;
    CHECK(services_museum_donate(&f, &FD, R("fossile"), 1, &pts) == SERV_NOT_OWNED, "Museo non comprato");
    f.places[museum].owned = true;
    CHECK(services_museum_donate(&f, &FD, bac, 1, &pts) == SERV_NOT_ALLOWED, "le Bacche no");
    CHECK(services_museum_donate(&f, &FD, R("pietrafocaia"), 5, &pts) == SERV_NO_STOCK, "non bastano");
    CHECK(services_museum_donate(&f, &FD, R("pietrafocaia"), 1, &pts) == SERV_OK && pts == 3 &&
          services_museum_has(&f, R("pietrafocaia")) && f.sv.museum_n == 1, "vetrina della Pietrafocaia");
    CHECK(services_museum_donate(&f, &FD, R("fossile"), 30, &pts) == SERV_OK && pts == 3 + 29 * 150 / 2000, "Fossili");
    CHECK(f.sv.museum_n == 2 && f.sv.museum_value == 29 * 150 % 2000, "resto del valore");

    // Molo.
    farm_stock_add(&f.stock, R("lingotto"), 2, 300);
    CHECK(services_ship(&f, &FD, R("lingotto"), 2, 10, 1, day) == SERV_NOT_OWNED, "Molo non comprato");
    f.places[dock].owned = true;
    CHECK(services_ship(&f, &FD, R("lingotto"), 2, 41, 1, day) == SERV_LIMIT, "41 unita' in un giorno");
    CHECK(services_ship(&f, &FD, R("lingotto"), 1, 10, 1, day) == SERV_NO_STOCK, "a 1 stella non ce ne sono");
    int64_t now = f.last_seen;
    int64_t money = f.money;
    uint32_t pay = services_ship_pay(&FD, R("lingotto"), 2, 100);
    CHECK(services_ship(&f, &FD, R("lingotto"), 2, 100, 2, now) == SERV_OK && farm_stock_count(&f.stock, R("lingotto")) == 200,
          "partita");
    CHECK(services_ships_left(&f, &FD, now) == 0 && services_ship(&f, &FD, R("lingotto"), 2, 5, 1, now) == SERV_LIMIT,
          "una a settimana al livello 1");
    f.town.done = 1u << W("faro");
    CHECK(services_ships_left(&f, &FD, now) == 1, "il Faro ne aggiunge una");
    CHECK(pay == (uint32_t)(FD.res[R("lingotto")].price * 2.5f * market_star_mult(2) * 100 + 0.5f), "x2,5");
    char path[300];
    snprintf(path, sizeof(path), "%s/servizi.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && same_state(&f, &g), "file");
    CHECK(g.sv.ships[0].res == R("lingotto") && g.sv.museum_n == 2 && g.sv.stalls[0].res == bac &&
          g.sv.stalls[0].keep == 10, "servizi nel file");
    farm_free(&g);
    sim_advance(&f, &FD, &GD, now + 2 * SIM_MINUTES_PER_DAY - 1, &rep);
    CHECK(f.sv.ships[0].res == R("lingotto") && !rep.ships, "ancora in viaggio");
    int64_t before = f.money;
    sim_advance(&f, &FD, &GD, now + 2 * SIM_MINUTES_PER_DAY, &rep);
    CHECK(rep.ships == 1 && rep.ship_money == pay && f.money - before >= pay && f.sv.ships[0].res < 0, "ritorno");
    (void)money;
    farm_free(&f);
}

static int SECRET(const char *product) {
    for (unsigned k = 0; k < FD.secret_count; k++)
        if (FD.recipes[FD.secrets[k]].product == R(product)) return (int)k;
    printf("ricetta segreta %s mancante\n", product), exit(2);
}

static void test_secrets(void) {
    printf("ricette segrete\n");
    CHECK(FD.secret_count == 10, "%u ricette segrete", FD.secret_count);
    for (unsigned k = 0; k < FD.secret_count; k++) {
        const fd_recipe *r = &FD.recipes[FD.secrets[k]];
        CHECK(r->secret == (int)k && FD.places[r->place].kind == PLACE_LAB, "ricetta segreta %u", k);
    }
    CHECK(fbank_ball_of(&FD, R("pesoball")) >= 0 && fbank_ball_of(&FD, R("amicoball")) >= 0, "Ball vere di Unbound");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int cucina = P("cucina"), arc = SECRET("tortarc");
    int rarc = FD.secrets[arc];
    f.places[cucina].owned = true;
    f.places[cucina].level = 3;
    CHECK(!farm_set_choice(&f, &FD, cucina, rarc), "segreta non ancora scoperta");
    CHECK(lab_queue_add(&f, &FD, cucina, rarc) == LAB_ERR_RECIPE, "non va in coda");
    CHECK(!orders_can_make(&f, &FD, R("tortarc")), "non si sa fare");
    // Prova sbagliata con un ingrediente giusto: indizio.
    farm_stock_add(&f.stock, R("torta"), 1, 5);
    farm_stock_add(&f.stock, R("frutta"), 1, 10);
    farm_stock_add(&f.stock, R("nettare"), 1, 10);
    farm_stock_add(&f.stock, R("bacche"), 1, 10);
    fd_amount wrong[2] = {{(int16_t)R("torta"), 1}, {(int16_t)R("bacche"), 3}};
    int sec, ing;
    CHECK(lab_try(&f, &FD, cucina, wrong, 2, &sec, &ing) == LAB_HINT && sec == arc && ing == 0, "indizio");
    CHECK(farm_stock_count(&f.stock, R("torta")) == 4 && farm_stock_count(&f.stock, R("bacche")) == 7, "ingredienti consumati");
    CHECK(lab_try(&f, &FD, cucina, wrong, 2, &sec, &ing) == LAB_HINT && ing == 1, "secondo indizio");
    fd_amount none[1] = {{(int16_t)R("bacche"), 1}};
    CHECK(lab_try(&f, &FD, cucina, none, 1, &sec, &ing) == LAB_NOTHING, "niente in comune");
    fd_amount dup[2] = {{(int16_t)R("bacche"), 1}, {(int16_t)R("bacche"), 1}};
    CHECK(lab_try(&f, &FD, cucina, dup, 2, &sec, &ing) == LAB_ERR_ARGS, "ingrediente ripetuto");
    fd_amount few[3] = {{(int16_t)R("torta"), 1}, {(int16_t)R("frutta"), 1}, {(int16_t)R("nettare"), 2}};
    CHECK(lab_try(&f, &FD, cucina, few, 3, &sec, &ing) != LAB_FOUND, "quantita' troppo piccole");
    fd_amount right[3] = {{(int16_t)R("nettare"), 2}, {(int16_t)R("torta"), 1}, {(int16_t)R("frutta"), 2}};
    CHECK(lab_try(&f, &FD, cucina, right, 3, &sec, &ing) == LAB_FOUND && sec == arc && lab_secret_known(&f, (unsigned)arc),
          "Torta arcobaleno scoperta");
    const farm_mail *ml = &f.mail[f.mail_count - 1];
    CHECK(ml->kind == MAIL_SECRET && ml->param == arc && ml->stars == SECRET_BY_TRY && !mail_has_prize(ml), "lettera");
    CHECK(farm_set_choice(&f, &FD, cucina, rarc) && orders_can_make(&f, &FD, R("tortarc")), "ora si puo' fare");
    // Appunti: una a caso fra le mancanti, finche' ce ne sono.
    unsigned found = 1;
    for (uint32_t k = 0; k < 20; k++)
        if (lab_secret_discover(&f, &FD, k * 77u, SECRET_BY_NOTE, -1, T0) >= 0) found++;
    CHECK(found == FD.secret_count && !lab_secrets_left(&f, &FD), "tutte scoperte");
    CHECK(lab_secret_discover(&f, &FD, 1, SECRET_BY_NOTE, -1, T0) == -1, "nessuna da scoprire");
    // Nel file, con gli indizi.
    f.secret_hints[3] = 5;
    char path[300];
    snprintf(path, sizeof(path), "%s/segrete.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && same_state(&f, &g), "file");
    CHECK(g.secrets_known == f.secrets_known && g.secret_hints[3] == 5 && g.places[cucina].choice == rarc, "valori");
    farm_free(&g);
    farm_free(&f);

    // Terzo cuore: il cliente svela una ricetta.
    farm_new(&f, &FD, &GD, T0);
    int c = C("rosa");
    f.clients[c].points = 14; // il terzo cuore arriva a 15 punti
    f.clients[c].reached = 0x3;
    farm_order o = {0};
    o.kind = ORDER_NORMAL;
    o.client = (int8_t)c;
    o.n = 1;
    o.res[0] = (int16_t)R("bacche");
    o.qty[0] = 1;
    o.stars[0] = 1;
    o.expires = T0 + 1000;
    f.orders[0] = o;
    farm_stock_add(&f.stock, R("bacche"), 1, 1);
    CHECK(orders_deliver(&f, &FD, 0, T0, NULL) == ORD_OK && orders_hearts(&f, c) == 3, "terzo cuore");
    unsigned known = 0;
    for (unsigned k = 0; k < FD.secret_count; k++) known += lab_secret_known(&f, k);
    CHECK(known == 1 && f.mail[f.mail_count - 1].kind == MAIL_SECRET && f.mail[f.mail_count - 1].client == c &&
          f.mail[f.mail_count - 1].stars == SECRET_BY_HEART, "ricetta dal cliente");
    farm_free(&f);

    // Venditore: appunti in vendita in circa il 30% delle visite.
    unsigned notes = 0, visits = 0;
    farm_new(&f, &FD, &GD, T0);
    f.money = 1000000;
    for (int w = 0; w < 40; w++) {
        int64_t st[TRADE_VENDOR_VISITS];
        unsigned n = trade_vendor_visits(T0 + (int64_t)w * 7 * SIM_MINUTES_PER_DAY, false, st);
        for (unsigned k = 0; k < n; k++) {
            vendor_view v;
            trade_vendor(&f, &FD, &GD, st[k] + 10, &v);
            visits++;
            CHECK(v.n <= FARM_VENDOR_ITEMS, "oggetti");
            for (unsigned j = 0; j < v.n; j++) {
                if (v.items[j].kind != VENDOR_NOTE) continue;
                notes++;
                unsigned before = lab_secrets_left(&f, &FD);
                f.last_seen = st[k] + 10;
                trade_status ts = trade_vendor_buy(&f, &FD, &GD, j, 1, st[k] + 10);
                CHECK(before ? ts == TRADE_OK && lab_secrets_left(&f, &FD) == before - 1 : ts == TRADE_DONE,
                      "appunti comprati");
            }
        }
    }
    printf("  %u appunti in %u visite\n", notes, visits);
    CHECK(notes >= visits / 6 && notes <= visits / 2, "circa il 30%%");
    farm_free(&f);
}

static void test_lab_queue(void) {
    printf("coda dei laboratori\n");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int fuc = P("fucina");
    f.places[fuc].owned = true;
    f.places[fuc].level = 2;
    int lin = fd_recipe_find(&FD, fuc, R("lingotto")), att = fd_recipe_find(&FD, fuc, R("attrezzi"));
    int ces = fd_recipe_find(&FD, fuc, R("cesoie")), kit = fd_recipe_find(&FD, fuc, R("kit"));
    CHECK(farm_set_choice(&f, &FD, fuc, lin), "Lingotti");
    CHECK(lab_queue_add(&f, &FD, fuc, kit) == LAB_ERR_RECIPE, "Kit: livello 3");
    CHECK(lab_queue_add(&f, &FD, P("orto"), lin) == LAB_ERR_ARGS, "l'Orto non e' un laboratorio");
    CHECK(lab_queue_add(&f, &FD, fuc, att) == LAB_OK && lab_queue_add(&f, &FD, fuc, ces) == LAB_OK &&
          lab_queue_add(&f, &FD, fuc, att) == LAB_OK, "tre in coda");
    CHECK(lab_queue_add(&f, &FD, fuc, att) == LAB_ERR_FULL && lab_queue_len(&f, fuc) == 3, "coda piena");
    CHECK(lab_queue_remove(&f, fuc, 1) && f.places[fuc].queue[0] == att && f.places[fuc].queue[1] == att &&
          f.places[fuc].queue[2] == -1, "tolta la seconda");
    // Catena Minerale -> Lingotto -> Attrezzi -> Attrezzi, poi gli Attrezzi si ripetono.
    int rog = mon_by_name(&f, "Roggenrola");
    CHECK(farm_assign(&f, &FD, (unsigned)rog, fuc, 0) == ASSIGN_OK, "Roggenrola in Fucina");
    farm_stock_add(&f.stock, R("minerale"), 1, 30);
    farm_stock_add(&f.stock, R("legna"), 1, 40);
    farm_stock_add(&f.stock, R("lingotto"), 1, 4);
    char path[300];
    snprintf(path, sizeof(path), "%s/coda.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && same_state(&f, &g) &&
          g.places[fuc].queue[0] == att && g.places[fuc].queue[1] == att, "coda nel file");
    farm_free(&g);
    sim_report rep;
    for (int h = 0; h < 48 && f.places[fuc].choice != att; h++) {
        sim_advance(&f, &FD, &GD, f.last_seen + 60, &rep);
        f.mons[rog].energy = FARM_ENERGY_MAX;
    }
    CHECK(f.places[fuc].choice == att && lab_queue_len(&f, fuc) == 1, "dopo i Lingotti, gli Attrezzi");
    CHECK(farm_stock_count(&f.places[fuc].deposit, R("lingotto")) >= 1, "Lingotti fatti");
    for (int h = 0; h < 96 && lab_queue_len(&f, fuc); h++) {
        sim_advance(&f, &FD, &GD, f.last_seen + 60, &rep);
        f.mons[rog].energy = FARM_ENERGY_MAX;
    }
    CHECK(!lab_queue_len(&f, fuc) && f.places[fuc].choice == att, "coda finita, si ripete l'ultima");
    farm_free(&f);
}

static void test_decor(void) {
    printf("Falegname e decorazioni\n");
    CHECK(FD.decor_count == 11 && fd_decor_of(&FD, R("lampione"))->fx == DECOR_FX_LAMP, "decorazioni.tsv");
    CHECK(!market_sells(&FD, R("panchina")), "il mercato non le compra");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    f.money = 100000;
    int orto = P("orto"), bench = R("panchina");
    CHECK(decor_buy(&f, &FD, bench, 1) == DECOR_CLOSED, "il Falegname apre con il Villaggio");
    f.reputation = 2;
    CHECK(decor_buy(&f, &FD, R("lampione"), 1) == DECOR_NOT_SOLD, "il Lampione si costruisce");
    CHECK(decor_buy(&f, &FD, bench, 2) == DECOR_OK && f.money == 100000 - 1400 &&
          farm_stock_count(&f.stock, bench) == 2, "due panchine");
    CHECK(decor_slots(&f, &FD, orto) == 1 && decor_slots(&f, &FD, P("lago")) == 0, "posti dal livello");
    CHECK(decor_place(&f, &FD, bench, orto, 1) == DECOR_TAKEN, "posto oltre il livello");
    CHECK(decor_place(&f, &FD, bench, P("lago"), 0) == DECOR_NOT_OWNED, "Lago non comprato");
    CHECK(decor_place(&f, &FD, R("bacche"), orto, 0) == DECOR_ARGS, "le Bacche non sono decorazioni");
    CHECK(decor_place(&f, &FD, bench, orto, 0) == DECOR_OK && farm_stock_count(&f.stock, bench) == 1, "panchina all'Orto");
    CHECK(decor_place(&f, &FD, bench, orto, 0) == DECOR_TAKEN, "posto occupato");
    CHECK(decor_attraction(&f, &FD) == 3 && town_attraction(&f, &FD) == 4, "attrattiva");
    f.places[orto].level = 2;
    CHECK(decor_move(&f, &FD, 0, orto, 1) == DECOR_OK && decor_at(&f, orto, 1) == 0 && decor_at(&f, orto, 0) < 0,
          "spostata gratis");
    // Noia un giorno dopo.
    int bid = mon_by_name(&f, "Bidoof");
    farm_mon *m = &f.mons[bid];
    m->mood_place = (int16_t)orto;
    m->mood_since = T0;
    int64_t day4 = T0 + 4 * SIM_MINUTES_PER_DAY + 60;
    unsigned bored = farm_mon_boredom(m, day4), late = farm_mon_boredom_ex(m, day4, 1);
    CHECK(bored > late, "si annoia piu' tardi (%u contro %u)", bored, late);
    float with = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, day4);
    decor_remove(&f, 0);
    CHECK(!f.decor_count && farm_stock_count(&f.stock, bench) == 2, "tolta: torna in magazzino");
    float without = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, day4);
    CHECK(with > without, "la panchina tiene alto l'umore");
    // Lampione: niente -10% di notte.
    farm_stock_add(&f.stock, R("lampione"), 1, 1);
    sim_date d;
    int64_t night = T0;
    do {
        night += 60;
        sim_date_from_minutes(night, &d);
    } while (d.hour != 23);
    m->mood_place = -1;
    float dark = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, night);
    CHECK(decor_place(&f, &FD, R("lampione"), orto, 0) == DECOR_OK, "Lampione all'Orto");
    float lit = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, night);
    CHECK(lit > dark * 1.11f && lit < dark * 1.112f, "di notte come di giorno (%f / %f)", lit, dark);
    CHECK(decor_has_fx(&f, &FD, orto, DECOR_FX_LAMP) && !decor_has_fx(&f, &FD, orto, DECOR_FX_SCARECROW), "effetti");
    // File.
    decor_place(&f, &FD, bench, orto, 1);
    char path[300];
    snprintf(path, sizeof(path), "%s/decorazioni.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && same_state(&f, &g), "file");
    CHECK(g.decor_count == 2 && g.decor[1].res == bench && g.decor[1].place == orto && g.decor[1].slot == 1, "valori");
    farm_free(&g);
    farm_free(&f);
}


// Imprevisti con un solo tipo possibile (probabilita' 100%).
static void inc_only(incident_type type) {
    FD.cfg.inc_chance = 100;
    for (unsigned k = 0; k < INCIDENT_TYPES; k++) FD.cfg.inc_weight[k] = k == type ? 1 : 0;
}

static void inc_off(void) {
    fd_cfg_parse(&FD.cfg, "");
    FD.cfg.inc_chance = 0;
}

// Minuto dell'imprevisto della prossima mezza giornata da `from` in poi.
static int64_t inc_next(int64_t from) {
    for (int64_t w = from - from % INCIDENT_WINDOW;; w += INCIDENT_WINDOW) {
        int64_t at;
        if (incident_planned(NULL, &FD, w, NULL, &at) && at >= from) return at;
    }
}

static void test_incidents(void) {
    printf("imprevisti\n");
    CHECK(FD.wild_count == 36, "%u selvatici", FD.wild_count);
    CHECK(INC_CHANCE == 40, "probabilita' in fattoria.ini");
    fd_cfg c;
    fd_cfg_parse(&c, "[imprevisti]\nprobabilita = 70\npeso_guasti = 5\npeso_sorprese = 300\n");
    CHECK(c.inc_chance == 70 && c.inc_weight[0] == 50 && c.inc_weight[1] == 5 && c.inc_weight[2] == 25 &&
          c.bad_keys == 1, "[imprevisti]");
    for (unsigned k = 0; k < FD.wild_count; k++)
        CHECK(FD.places[FD.wilds[k].place].kind == PLACE_FIELD && FD.wilds[k].species, "selvatico %u", k);

    // Pianificazione: uno al massimo ogni 12 ore, circa il 40% delle mezze giornate.
    fd_cfg_parse(&FD.cfg, "");
    unsigned planned = 0, types[INCIDENT_TYPES] = {0};
    for (int64_t w = T0 - T0 % INCIDENT_WINDOW, k = 0; k < 2000; k++, w += INCIDENT_WINDOW) {
        incident_type ty;
        int64_t at;
        if (!incident_planned(NULL, &FD, w, &ty, &at)) continue;
        CHECK(at >= w && at < w + INCIDENT_WINDOW, "minuto nella mezza giornata");
        planned++;
        types[ty]++;
    }
    CHECK(planned > 700 && planned < 900, "%u imprevisti in 1000 giorni", planned);
    CHECK(types[0] > types[1] * 3 / 2 && types[0] > types[2] * 3 / 2, "i selvatici sono i piu' frequenti (%u %u %u)",
          types[0], types[1], types[2]);
    printf("  %u imprevisti in 1000 giorni (%u selvatici, %u guasti, %u sorprese)\n", planned, types[0], types[1],
           types[2]);

    // Guardie.
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int orto = P("orto"), bid = mon_by_name(&f, "Bidoof");
    CHECK(farm_assign(&f, &FD, (unsigned)bid, orto, FARM_GUARD_SLOT) == ASSIGN_NO_GUARD, "guardia dal livello 2");
    f.places[orto].level = 2;
    CHECK(farm_assign(&f, &FD, (unsigned)bid, orto, FARM_GUARD_SLOT) == ASSIGN_OK && farm_guard_of(&f, orto) == bid &&
          farm_mon_is_guard(&f.mons[bid]), "di guardia all'Orto");
    int other = bid == 0 ? 1 : 0;
    CHECK(farm_assign(&f, &FD, (unsigned)other, orto, FARM_GUARD_SLOT) == ASSIGN_TAKEN, "una guardia per campo");
    CHECK(sim_mon_rate(&f, &FD, &GD, (unsigned)bid, T0) == 0.0f || farm_place_slots(&f, &FD, orto) == 2,
          "la guardia non occupa un posto di lavoro");
    f.money = 1000000;
    build_buy(&f, &FD, P("serra"));
    f.places[P("serra")].level = 3;
    CHECK(farm_assign(&f, &FD, (unsigned)other, P("serra"), FARM_GUARD_SLOT) == ASSIGN_NO_GUARD, "niente guardie in Serra");
    CHECK(!build_use_ok(&FD, P("cucina"), R("repellente")) && build_use_ok(&FD, orto, R("repellente")),
          "Repellente solo nei campi");
    farm_plan_store(&f, 0, "guardia", -1);
    farm_unassign(&f, (unsigned)bid);
    CHECK(farm_plan_apply(&f, &FD, 0) == 0 && farm_guard_of(&f, orto) == bid, "piano con la guardia");
    // La guardia riposa: non lavora e non produce.
    f.mons[bid].energy = 50.0f;
    sim_advance(&f, &FD, &GD, T0 + 60, NULL);
    CHECK(f.mons[bid].energy > 50.0f && f.mons[bid].work_min == 0, "la guardia riposa");

    // Selvatici senza guardia: mangiano dal 10 al 25% del deposito.
    inc_only(INCIDENT_WILD);
    farm_unassign(&f, (unsigned)bid);
    int64_t at = inc_next(f.last_seen + 1);
    f.last_seen = at - 1;
    farm_stock_add(&f.places[orto].deposit, R("bacche"), 1, 60);
    farm_stock_add(&f.places[orto].deposit, R("bacche"), 3, 40);
    int64_t money = f.money;
    sim_report rep;
    memset(&rep, 0, sizeof(rep));
    incident_minute(&f, &FD, &GD, NULL, at, &rep);
    uint32_t left = farm_stock_total(&f.places[orto].deposit);
    CHECK(rep.incident_count == 1 && rep.incidents[0].kind == INC_WILD_ATE && rep.incidents[0].place == orto,
          "un selvatico all'Orto");
    CHECK(left >= 75 && left <= 90 && rep.eaten == 100 - left && rep.incidents[0].qty == 100 - left,
          "ha mangiato %u unita'", 100 - left);
    CHECK(farm_stock_count_stars(&f.places[orto].deposit, R("bacche"), 3) == 40, "prima le stelle basse");
    CHECK(f.beast_count == 1 && f.beasts[0].seen == 1 && f.money == money + BESTIARY_NEW_MONEY && rep.beasts_new == 1,
          "Bestiario: specie nuova");
    unsigned sp = rep.incidents[0].species;
    bool from_orto = false;
    for (unsigned k = 0; k < FD.wild_count; k++) from_orto |= FD.wilds[k].place == orto && FD.wilds[k].species == sp;
    CHECK(from_orto && rep.incidents[0].level >= 3 && rep.incidents[0].level <= 12, "specie e livello dell'Orto");
    char line[SUMMARY_LINE];
    summary_incident(&FD, &GD, &rep.incidents[0], line, sizeof(line));
    CHECK(strstr(line, "Orto") && strstr(line, GD.species[sp].name), "riga: %s", line);

    // Repellente: nessun selvatico.
    farm_stock_add(&f.stock, R("repellente"), 1, 1);
    f.last_seen = at;
    CHECK(build_use(&f, &FD, orto, R("repellente")) == BUILD_OK, "Repellente all'Orto");
    int64_t at2 = inc_next(at + 1);
    memset(&rep, 0, sizeof(rep));
    left = farm_stock_total(&f.places[orto].deposit);
    incident_minute(&f, &FD, &GD, NULL, at2, &rep);
    CHECK(at2 >= f.places[orto].repel_until || (rep.incident_total == 0 && farm_stock_total(&f.places[orto].deposit) == left),
          "il Repellente li tiene lontani");
    f.places[orto].repel_until = 0;

    // Guardia: forte vince quasi sempre, debole quasi mai.
    farm_assign(&f, &FD, (unsigned)bid, orto, FARM_GUARD_SLOT);
    unsigned won[2] = {0, 0}, fights[2] = {0, 0};
    int64_t t = at2;
    for (unsigned round = 0; round < 2; round++) {
        f.mons[bid].level = round == 0 ? 100 : 1;
        for (unsigned k = 0; k < 60; k++) {
            t = inc_next(t + 1);
            farm_stock_add(&f.places[orto].deposit, R("bacche"), 1, 50);
            memset(&f.gifts, 0, sizeof(f.gifts));
            memset(&rep, 0, sizeof(rep));
            incident_minute(&f, &FD, &GD, NULL, t, &rep);
            if (!rep.incident_count) continue;
            fights[round]++;
            if (rep.incidents[0].kind == INC_WILD_CHASED) {
                won[round]++;
                CHECK(f.gifts[0].kind == GIFT_WILD && f.gifts[0].species == rep.incidents[0].species &&
                      rep.incidents[0].mon == f.mons[bid].id, "il selvatico cacciato aspetta fra i regali");
            } else {
                CHECK(rep.incidents[0].kind == INC_WILD_LOST, "la guardia ha perso");
            }
        }
    }
    CHECK(fights[0] == 60 && won[0] >= 50 && won[1] <= 15, "vittorie: %u/%u forte, %u/%u debole", won[0], fights[0],
          won[1], fights[1]);
    printf("  guardia: %u/%u (liv. 100), %u/%u (liv. 1)\n", won[0], fights[0], won[1], fights[1]);
    // Tenere il selvatico: entra nel Bestiario come tenuto.
    f.mons[bid].level = 100;
    do {
        t = inc_next(t + 1);
        farm_stock_add(&f.places[orto].deposit, R("bacche"), 1, 50);
        memset(&f.gifts, 0, sizeof(f.gifts));
        memset(&rep, 0, sizeof(rep));
        incident_minute(&f, &FD, &GD, NULL, t, &rep);
    } while (rep.incidents[0].kind != INC_WILD_CHASED);
    unsigned kept_sp = f.gifts[0].species, before = f.mon_count;
    int bk = bestiary_find(&f, kept_sp);
    unsigned chased = f.beasts[bk].chased;
    f.last_seen = t;
    int nm = -1;
    CHECK(away_gift_accept(&f, &FD, &GD, 0, &nm) == ACT_OK && f.mon_count == before + 1 &&
          f.mons[nm].species == kept_sp && f.beasts[bk].kept == 1 && chased >= 1, "selvatico tenuto");
    farm_remove_mon(&f, (unsigned)nm);
    // Spaventapasseri: meta' dei selvatici scappano.
    farm_unassign(&f, (unsigned)bid);
    farm_stock_add(&f.stock, R("spaventapasseri"), 1, 1);
    CHECK(decor_place(&f, &FD, R("spaventapasseri"), orto, 0) == DECOR_OK, "Spaventapasseri all'Orto");
    unsigned scared = 0;
    for (unsigned k = 0; k < 60; k++) {
        t = inc_next(t + 1);
        farm_stock_add(&f.places[orto].deposit, R("bacche"), 1, 50);
        memset(&rep, 0, sizeof(rep));
        incident_minute(&f, &FD, &GD, NULL, t, &rep);
        scared += rep.incident_count && rep.incidents[0].kind == INC_WILD_SCARED;
    }
    CHECK(scared >= 18 && scared <= 42, "%u selvatici in fuga su 60", scared);
    farm_free(&f);

    // Guasti.
    inc_only(INCIDENT_BREAKDOWN);
    farm_new(&f, &FD, &GD, T0);
    f.money = 1000000;
    int cucina = P("cucina");
    build_buy(&f, &FD, cucina);
    int rec = -1;
    for (unsigned k = 0; k < FD.recipe_count && rec < 0; k++)
        if (FD.recipes[k].place == cucina && FD.recipes[k].level == 1 && FD.recipes[k].secret < 0) rec = (int)k;
    farm_set_choice(&f, &FD, cucina, rec);
    t = inc_next(T0 + 1);
    memset(&rep, 0, sizeof(rep));
    incident_minute(&f, &FD, &GD, NULL, t, &rep);
    CHECK(f.places[cucina].broken && rep.incidents[0].kind == INC_BREAKDOWN && rep.incidents[0].place == cucina,
          "al livello 1 il guasto e' certo");
    // Un laboratorio guasto non lavora.
    const fd_recipe *r = &FD.recipes[rec];
    for (unsigned k = 0; k < r->n_in; k++) farm_stock_add(&f.stock, r->in[k].res, 1, 100);
    farm_assign(&f, &FD, (unsigned)bid, cucina, 0);
    f.last_seen = t;
    inc_off();
    sim_advance(&f, &FD, &GD, t + 120, NULL);
    CHECK(!f.places[cucina].batch && f.places[cucina].progress == 0.0f && f.mons[bid].work_min == 0, "fermo");
    CHECK(incident_repair(&f, &FD, cucina) == REPAIR_NO_STOCK, "servono gli Attrezzi");
    farm_stock_add(&f.stock, R("attrezzi"), 1, 3);
    CHECK(incident_repair_cost(&f, cucina) == 1 && incident_repair(&f, &FD, cucina) == REPAIR_OK &&
          !f.places[cucina].broken && farm_stock_count(&f.stock, R("attrezzi")) == 2, "riparato con un Attrezzi");
    CHECK(incident_repair(&f, &FD, cucina) == REPAIR_NOT_BROKEN, "non e' guasto");
    sim_advance(&f, &FD, &GD, t + 240, NULL);
    CHECK(f.mons[bid].work_min > 0, "riparato, lavora");
    f.places[cucina].level = 3;
    CHECK(incident_repair_cost(&f, cucina) == 2, "dal livello 3 due Attrezzi");
    // Kit: ripara e impedisce i guasti per 72 ore.
    inc_only(INCIDENT_BREAKDOWN);
    f.places[cucina].broken = true;
    farm_stock_add(&f.stock, R("kit"), 1, 1);
    CHECK(build_use(&f, &FD, cucina, R("kit")) == BUILD_OK && !f.places[cucina].broken, "il Kit ripara");
    unsigned broken = 0, windows = 0;
    for (int64_t x = f.last_seen + 1; x < f.places[cucina].kit_until; x = inc_next(x) + 1) {
        int64_t y = inc_next(x);
        if (y >= f.places[cucina].kit_until) break;
        incident_minute(&f, &FD, &GD, NULL, y, NULL);
        broken += f.places[cucina].broken;
        windows++;
    }
    CHECK(windows >= 5 && !broken, "niente guasti con il Kit (%u mezze giornate)", windows);
    // Livello 4: un guasto su 4; livello 5: mai.
    for (unsigned lvl = 4; lvl <= 5; lvl++) {
        f.places[cucina].level = (uint8_t)lvl;
        f.places[cucina].kit_until = 0;
        unsigned n = 0;
        t = T0;
        for (unsigned k = 0; k < 200; k++) {
            t = inc_next(t + 1);
            incident_minute(&f, &FD, &GD, NULL, t, NULL);
            n += f.places[cucina].broken;
            f.places[cucina].broken = false;
        }
        if (lvl == 4) CHECK(n >= 30 && n <= 75, "livello 4: %u guasti su 200", n);
        else CHECK(n == 0, "livello 5: nessun guasto");
    }
    // File: guasto e Bestiario.
    f.places[cucina].broken = true;
    bestiary_note(&f, &FD, species_id("Rattata"), BEAST_SEEN, t, NULL);
    bestiary_note(&f, &FD, species_id("Rattata"), BEAST_CHASED, t, NULL);
    char path[300];
    snprintf(path, sizeof(path), "%s/imprevisti.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && same_state(&f, &g), "file");
    CHECK(g.places[cucina].broken && g.beast_count == 1 && g.beasts[0].species == species_id("Rattata") &&
          g.beasts[0].seen == 1 && g.beasts[0].chased == 1, "valori nel file");
    farm_free(&g);
    // Una guardia in un posto non piu' valido torna libera.
    f.places[orto].level = 2;
    farm_assign(&f, &FD, (unsigned)bid, orto, FARM_GUARD_SLOT);
    f.places[orto].level = 1;
    copy_farm(&g, &f);
    CHECK(g.mons[bid].place < 0, "guardia non valida al caricamento");
    farm_free(&g);
    farm_free(&f);

    // Sorprese.
    inc_only(INCIDENT_SURPRISE);
    farm_new(&f, &FD, &GD, T0);
    unsigned kinds[INC_KIND_COUNT] = {0};
    uint64_t visitor = 0;
    t = T0;
    money = f.money;
    for (unsigned k = 0; k < 200; k++) {
        t = inc_next(t + 1);
        memset(&rep, 0, sizeof(rep));
        incident_minute(&f, &FD, &GD, NULL, t, &rep);
        CHECK(rep.incident_count == 1, "una sorpresa");
        const sim_incident *x = &rep.incidents[0];
        kinds[x->kind]++;
        if (x->kind == INC_VISITOR) {
            CHECK(x->money >= INCIDENT_VISITOR_MIN && x->money <= INCIDENT_VISITOR_MAX, "%u ₽", x->money);
            visitor += x->money;
        } else if (x->kind == INC_RARE) {
            CHECK(x->place == orto && (x->res == R("erbe") || x->res == R("pietrafoglia")), "rara dell'Orto");
        }
    }
    CHECK(f.money == money + (int64_t)visitor, "i visitatori pagano");
    CHECK(kinds[INC_RARE] > 60 && kinds[INC_VISITOR] > 60, "%u rare, %u visitatori, %u uova", kinds[INC_RARE],
          kinds[INC_VISITOR], kinds[INC_EGG]);
    if (FD.rom) {
        CHECK(kinds[INC_EGG] > 5, "uova misteriose");
        int letter = -1;
        for (unsigned k = 0; k < f.mail_count && letter < 0; k++)
            if (f.mail[k].kind == MAIL_MYSTERY_EGG) letter = (int)k;
        f.last_seen = t;
        int em = -1;
        CHECK(letter >= 0 && mail_claim(&f, &FD, &GD, (unsigned)letter, &em) == MAIL_CLAIM_OK && em >= 0 &&
              farm_mon_is_egg(&f.mons[em]), "uovo misterioso dalla posta");
        const farmrom *rr = (const farmrom *)FD.rom;
        CHECK(roster_tier_of(rr->bst[f.mons[em].species]) == TIER_COMMON, "della fascia sbloccata");
    } else {
        CHECK(kinds[INC_EGG] == 0, "senza ROM niente uova");
    }
    // Aura di Jirachi: una sorpresa in piu' al giorno, fra le 8 e le 20.
    inc_off();
    farm_aura_state au;
    memset(&au, 0, sizeof(au));
    au.kinds = 1u << AURA_SURPRISE;
    int64_t day = sim_minutes_from_date(2026, 7, 1, 0, 0);
    memset(&rep, 0, sizeof(rep));
    for (int64_t x = day; x < day + SIM_MINUTES_PER_DAY; x++) incident_minute(&f, &FD, &GD, &au, x, &rep);
    sim_date d;
    sim_date_from_minutes(rep.incidents[0].t, &d);
    CHECK(rep.incident_total == 1 && d.hour >= 8 && d.hour < 20, "sorpresa di Jirachi alle %d", d.hour);
    farm_free(&f);

    // Bestiario: traguardi.
    farm_new(&f, &FD, &GD, T0);
    unsigned mails = f.mail_count;
    for (unsigned k = 0; k < 10; k++) bestiary_note(&f, &FD, FD.wilds[k].species, BEAST_SEEN, T0, NULL);
    bestiary_note(&f, &FD, FD.wilds[0].species, BEAST_SEEN, T0, NULL);
    CHECK(f.beast_count == 10 && f.beasts[0].seen == 2 && f.mail_count == mails + 1 &&
          f.mail[mails].kind == MAIL_BESTIARY && f.mail[mails].param == 10 && f.mail[mails].res == R("caramella") &&
          f.mail[mails].qty == 2, "10 specie: 2 Caramelle Rare");
    farm_free(&f);

    // Determinismo con gli imprevisti accesi, salvando a meta'.
    fd_cfg_parse(&FD.cfg, "[imprevisti]\nprobabilita = 100\n");
    farm a, b;
    for (farm *x = &a; x; x = x == &a ? &b : NULL) {
        farm_new(x, &FD, &GD, T0);
        x->money = 1000000;
        build_buy(x, &FD, cucina);
        farm_set_choice(x, &FD, cucina, rec);
        x->places[orto].level = 2;
        farm_assign(x, &FD, 0, orto, FARM_GUARD_SLOT);
        farm_assign(x, &FD, 1, orto, 0); // il deposito si riempie: i selvatici hanno cosa mangiare
        farm_assign(x, &FD, 2, orto, 1);
    }
    sim_report ra;
    sim_advance(&a, &FD, &GD, T0 + 5 * SIM_MINUTES_PER_DAY, &ra);
    for (int64_t x = T0 + 997; x < T0 + 5 * SIM_MINUTES_PER_DAY; x += 997) {
        sim_advance(&b, &FD, &GD, x, NULL);
        farm c2;
        copy_farm(&c2, &b);
        farm_free(&b);
        b = c2;
    }
    sim_advance(&b, &FD, &GD, T0 + 5 * SIM_MINUTES_PER_DAY, NULL);
    CHECK(same_state(&a, &b), "stesso stato a pezzi e in una volta");
    CHECK(ra.incident_total >= 5 && ra.incident_total <= 10, "%u imprevisti in 5 giorni", ra.incident_total);
    // Riepilogo.
    summary_line lines[SUMMARY_MAX];
    unsigned nl = summary_build(&FD, &GD, &ra, lines, SUMMARY_MAX);
    CHECK(summary_worth(&ra) && nl >= 3 && strstr(lines[0].text, "Mentre eri via") && strstr(lines[0].text, "5 giorni"),
          "riepilogo: %s", nl ? lines[0].text : "");
    bool listed = false;
    for (unsigned k = 0; k < nl; k++) {
        char want[SUMMARY_LINE];
        summary_incident(&FD, &GD, &ra.incidents[0], want, sizeof(want));
        listed |= !strcmp(lines[k].text, want);
    }
    CHECK(listed, "gli imprevisti nel riepilogo");
    printf("  riepilogo di 5 giorni: %u righe\n", nl);
    for (unsigned k = 0; k < nl && k < 6; k++) printf("    %s\n", lines[k].text);
    sim_report empty;
    memset(&empty, 0, sizeof(empty));
    empty.simulated = 10;
    CHECK(!summary_worth(&empty), "10 minuti: niente riepilogo");
    farm_free(&a);
    farm_free(&b);
    inc_off();
}

// Avanza fino a `end` a passi di 6 giorni (oltre i 7 il tempo si perde).
static void advance_long(farm *f, int64_t end, sim_report *total) {
    if (total) memset(total, 0, sizeof(*total));
    while (f->last_seen < end) {
        int64_t to = f->last_seen + 6 * SIM_MINUTES_PER_DAY;
        sim_report r;
        sim_advance(f, &FD, &GD, to < end ? to : end, &r);
        if (total) total->batches += r.batches, total->simulated += r.simulated;
    }
}

static void test_diary(void) {
    printf("Diario, statistiche e Pokemon del mese\n");
    CHECK(GOAL_COUNT == 40, "%u obiettivi", GOAL_COUNT);
    FD.goal_count = GOAL_COUNT;
    int g_bacche = fd_goal_find(&FD, "bacche100"), g_orto = fd_goal_find(&FD, "orto5");
    CHECK(g_bacche >= 0 && FD.goals[g_bacche].type == GOAL_PRODUCE && FD.goals[g_bacche].param == R("bacche") &&
          FD.goals[g_bacche].target == 100 && FD.goals[g_bacche].money == 300, "obiettivo delle Bacche");
    CHECK(g_orto >= 0 && FD.goals[g_orto].type == GOAL_LEVEL && FD.goals[g_orto].param == P("orto") &&
          FD.goals[g_orto].res == R("semi") && FD.goals[g_orto].qty == 3, "obiettivo dell'Orto");

    // Statistiche della produzione e del lavoro.
    farm f;
    farm_new(&f, &FD, &GD, T0);
    int orto = P("orto");
    unsigned working = 0;
    for (unsigned i = 0; i < f.mon_count; i++) working += f.mons[i].place == orto;
    sim_report rep;
    sim_advance(&f, &FD, &GD, T0 + 2 * SIM_MINUTES_PER_DAY, &rep);
    uint64_t days_sum = 0, work_sum = 0;
    unsigned used = 0;
    for (unsigned k = 0; k < FARM_STATS_DAYS; k++) {
        if (!f.stats.days[k].day) continue;
        used++;
        days_sum += f.stats.days[k].produced[R("bacche")];
        work_sum += f.stats.days[k].work_min[orto];
    }
    CHECK(working > 0 && f.stats.produced[R("bacche")] == rep.produced[R("bacche")] && days_sum == rep.produced[R("bacche")],
          "Bacche: %llu", (unsigned long long)f.stats.produced[R("bacche")]);
    // Solo i giorni con qualcosa da contare hanno una voce (il deposito pieno ferma il lavoro).
    CHECK(used >= 1 && work_sum == f.stats.work_min && work_sum > 0, "%u giorni nell'anello, %llu minuti di lavoro",
          used, (unsigned long long)work_sum);
    // Registro dei mestieri: le specie al lavoro.
    for (unsigned i = 0; i < f.mon_count; i++) {
        const farm_mon *m = &f.mons[i];
        int k = registry_find(&f, m->species);
        if (m->place != orto) continue;
        CHECK(k >= 0 && f.registry[k].minutes >= m->work_min && f.registry[k].best_level >= 1 &&
              f.registry[k].best_place == orto, "registro di %s", GD.species[m->species].name);
    }
    // ₽ per fonte.
    farm_collect_all(&f);
    uint64_t got = 0;
    CHECK(market_sell(&f, &FD, R("bacche"), 1, 5, f.last_seen, &got) == MARKET_OK && got > 0 &&
          f.stats.income[INCOME_MARKET] == got && stats_day_get(&f, f.last_seen, 0)->income[INCOME_MARKET] == got,
          "vendita contata");
    stats_move_income(&f, INCOME_MARKET, INCOME_STALL, got, f.last_seen);
    CHECK(f.stats.income[INCOME_MARKET] == 0 && f.stats.income[INCOME_STALL] == got && stats_income_total(&f) == got,
          "spostata sulla Bancarella");
    stats_coins(&f, 3, f.last_seen);
    stats_coins(&f, -2, f.last_seen);
    CHECK(f.stats.coins_bought == 3 && f.stats.coins_sold == 2 && stats_day_get(&f, f.last_seen, 0)->coins_sold == 2,
          "Monete cambiate");
    stats_day(&f, f.last_seen + SIM_MINUTES_PER_DAY);
    stats_day(&f, f.last_seen + 3 * SIM_MINUTES_PER_DAY);
    const farm_day *d3 = stats_day_get(&f, f.last_seen + 3 * SIM_MINUTES_PER_DAY, 0),
                   *d2 = stats_day_get(&f, f.last_seen + 3 * SIM_MINUTES_PER_DAY, 1),
                   *d1 = stats_day_get(&f, f.last_seen + 3 * SIM_MINUTES_PER_DAY, 2);
    CHECK(d3 && d2 && d1 && d2->day == d1->day + 1 && d3->day == d2->day + 1 && !d2->work_min[orto],
          "giorni saltati vuoti");
    // Dopo 40 giorni l'anello riparte.
    stats_day(&f, f.last_seen + 40 * SIM_MINUTES_PER_DAY);
    used = 0;
    for (unsigned k = 0; k < FARM_STATS_DAYS; k++) used += f.stats.days[k].day != 0;
    CHECK(used == 1 && f.stats.produced[R("bacche")] > 0, "anello vuoto, totali tenuti");
    farm_free(&f);

    // Obiettivi.
    farm_new(&f, &FD, &GD, T0);
    unsigned mails = f.mail_count;
    CHECK(diary_check(&f, &FD, T0) == 0, "nessun obiettivo all'inizio");
    stats_produced(&f, &FD, R("bacche"), 99, T0);
    CHECK(diary_check(&f, &FD, T0) == 0 && diary_progress(&f, &FD, (unsigned)g_bacche) == 99, "99 Bacche");
    stats_produced(&f, &FD, R("bacche"), 1, T0);
    int64_t money = f.money;
    CHECK(diary_check(&f, &FD, T0) == 1 && diary_done(&f, (unsigned)g_bacche) && f.mail_count == mails + 1 &&
          f.mail[mails].kind == MAIL_GOAL && f.mail[mails].param == g_bacche && f.mail[mails].money == 300,
          "Primo raccolto");
    CHECK(diary_check(&f, &FD, T0) == 0, "una volta sola");
    f.last_seen = T0;
    CHECK(mail_claim(&f, &FD, &GD, mails, NULL) == MAIL_CLAIM_OK && f.money == money + 300 &&
          f.stats.income[INCOME_OTHER] == 300, "premio ritirato");
    uint32_t pts = f.rep_points;
    f.places[orto].level = 5;
    CHECK(diary_check(&f, &FD, T0) == 2 && f.rep_points == pts + FD.goals[fd_goal_find(&FD, "livello5")].rep,
          "Orto al 5: due obiettivi, reputazione subito");
    f.mons[0].flags |= FARM_MON_SHINY;
    diary_check(&f, &FD, T0);
    f.mons[0].flags &= (uint8_t)~FARM_MON_SHINY;
    CHECK(f.stats.shiny && diary_done(&f, (unsigned)fd_goal_find(&FD, "cromatico")), "cromatico, anche se poi non c'e' piu'");
    diary_collections dc;
    diary_collect(&f, &FD, &GD, &dc);
    CHECK(dc.goals.total == GOAL_COUNT && dc.goals.got == 4 && dc.legends.total >= 10 && dc.legends.got == 0 &&
          dc.museum.total >= 6, "collezioni: %u/%u obiettivi, %u leggendari, %u vetrine", dc.goals.got, dc.goals.total,
          dc.legends.total, dc.museum.total);
    // Nella simulazione gli obiettivi si controllano a ogni ora.
    farm_free(&f);
    farm_new(&f, &FD, &GD, T0);
    sim_advance(&f, &FD, &GD, T0 + 3 * SIM_MINUTES_PER_DAY, &rep);
    bool found = false;
    for (unsigned k = 0; k < f.mail_count; k++)
        if (f.mail[k].kind == MAIL_GOAL && f.mail[k].param == g_bacche) found = f.mail[k].time % 60 == 0;
    CHECK(f.stats.produced[R("bacche")] < 100 || (diary_done(&f, (unsigned)g_bacche) && found),
          "Primo raccolto nella simulazione, a un'ora piena");
    farm_free(&f);

    // Pokemon del mese: il primo di luglio vince chi ha prodotto di piu' in giugno.
    farm_new(&f, &FD, &GD, T0);
    int64_t july = sim_minutes_from_date(2026, 7, 1, 0, 0);
    advance_long(&f, july - 1, NULL);
    int win = -1;
    for (unsigned i = 0; i < f.mon_count; i++)
        if (f.mons[i].month_value > 0 && (win < 0 || f.mons[i].month_value > f.mons[win].month_value)) win = (int)i;
    CHECK(win >= 0, "valore prodotto nel mese");
    int main_place = stats_main_place(&f, &f.mons[win]);
    unsigned lvl = farm_job_level(farm_job_points(&f, f.mons[win].pid, f.mons[win].otid, main_place));
    mails = f.mail_count;
    sim_advance(&f, &FD, &GD, july + 1, NULL);
    CHECK(f.plaque_count == 1 && f.plaques[0].pid == f.mons[win].pid && f.plaques[0].month == 2026 * 12 + 5 &&
          f.plaques[0].place == main_place && f.plaques[0].value > 0, "targa di giugno");
    CHECK(farm_job_level(farm_job_points(&f, f.mons[win].pid, f.mons[win].otid, main_place)) == lvl + 1,
          "mestiere +1 (%u)", lvl + 1);
    int reg = registry_find(&f, f.mons[win].species);
    CHECK(reg >= 0 && f.registry[reg].plaques == 1, "targa nel registro");
    bool letter = false;
    for (unsigned k = mails; k < f.mail_count; k++)
        if (f.mail[k].kind == MAIL_MONTH_MON && f.mail[k].param == 6 && f.mail[k].species == f.mons[win].species)
            letter = !mail_has_prize(&f.mail[k]);
    CHECK(letter, "lettera del Pokemon del mese, senza premio");
    for (unsigned i = 0; i < f.mon_count; i++) CHECK(f.mons[i].month_value < 1.0f, "valori ripartiti da zero");

    // File: statistiche, registro, targhe e obiettivi.
    diary_check(&f, &FD, f.last_seen);
    char path[300];
    snprintf(path, sizeof(path), "%s/diario.pkf", TMP);
    farm g;
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && same_state(&f, &g), "file");
    CHECK(g.plaque_count == 1 && g.registry_count == f.registry_count && g.goals_done == f.goals_done &&
          g.stats.produced[R("bacche")] == f.stats.produced[R("bacche")] && g.stats.batches == f.stats.batches &&
          g.stats.head == (unsigned)(g.stats.days[g.stats.head].day ? g.stats.head : 0), "valori nel file");
    farm_free(&g);
    farm_free(&f);

    // Determinismo con obiettivi e Pokemon del mese, salvando a meta'.
    farm a, b;
    farm_new(&a, &FD, &GD, july - 2 * SIM_MINUTES_PER_DAY);
    farm_new(&b, &FD, &GD, july - 2 * SIM_MINUTES_PER_DAY);
    int64_t end = july + 2 * SIM_MINUTES_PER_DAY;
    sim_advance(&a, &FD, &GD, end, NULL);
    for (int64_t x = b.last_seen + 613; x < end; x += 613) {
        sim_advance(&b, &FD, &GD, x, NULL);
        farm c2;
        copy_farm(&c2, &b);
        farm_free(&b);
        b = c2;
    }
    sim_advance(&b, &FD, &GD, end, NULL);
    CHECK(same_state(&a, &b) && a.plaque_count == 1, "stesso stato a pezzi e in una volta");
    farm_free(&a);
    farm_free(&b);
    FD.goal_count = 0;
}

static void test_guide(void) {
    printf("guida a missioni e incarichi del giorno\n");
    CHECK(GUIDE_COUNT == 10, "%u compiti", GUIDE_COUNT);
    FD.guide_count = GUIDE_COUNT;
    CHECK(FD.guide[0].cond == GUIDE_ASSIGN && FD.guide[0].param == P("orto") && FD.guide[9].cond == GUIDE_LEVEL &&
          FD.guide[9].qty == 2 && FD.guide[5].param == R("succo"), "guida.tsv");
    farm f;
    farm_new(&f, &FD, &GD, T0);
    CHECK(!guide_done(&f, &FD), "guida da fare");
    int64_t money = f.money;
    uint32_t paid = 0;
    // Uno alla volta: un ordine gia' fatto non salta i compiti prima.
    f.orders_done = 1;
    unsigned n = guide_check(&f, &FD, T0);
    paid += FD.guide[0].money;
    CHECK(n == 1 && f.guide.step == 1 && f.money == money + paid, "primo compito: i Pokemon iniziali sono nell'Orto");
    sim_advance(&f, &FD, &GD, T0 + 120, NULL);
    farm_collect_all(&f);
    uint64_t got;
    market_sell(&f, &FD, R("bacche"), 1, 1, f.last_seen, &got);
    farm_stock_add(&f.stock, R("succo"), 1, 1);
    CHECK(farm_feed(&f, &FD, 0, R("succo")) == ACT_OK, "nutrito");
    money = f.money;
    paid = FD.guide[1].money + FD.guide[2].money + FD.guide[3].money;
    CHECK(guide_check(&f, &FD, f.last_seen) == 3 && f.guide.step == 4 && f.money == money + paid,
          "raccogli, vendi, nutri (anche fatti prima)");
    f.money = 100000;
    build_buy(&f, &FD, P("pascolo"));
    build_buy(&f, &FD, P("cucina"));
    stats_produced(&f, &FD, R("succo"), 1, f.last_seen);
    CHECK(guide_check(&f, &FD, f.last_seen) == 3 && f.guide.step == 7, "Pascolo, Succo, ordine");
    guide_event(&f, GUIDE_EV_HIRE | GUIDE_EV_BANK);
    CHECK(guide_check(&f, &FD, f.last_seen) == 2 && f.guide.step == 9 && !guide_done(&f, &FD), "Agenzia e banca");
    f.places[P("orto")].level = 2;
    CHECK(guide_check(&f, &FD, f.last_seen) == 1 && guide_done(&f, &FD) && guide_check(&f, &FD, f.last_seen) == 0,
          "guida finita");
    farm_free(&f);

    // Ordini facili finche' la guida non e' finita.
    farm g;
    farm_new(&f, &FD, &GD, T0);
    farm_new(&g, &FD, &GD, T0);
    for (farm *x = &f; x; x = x == &f ? &g : NULL) {
        x->reputation = 4;
        x->money = 1000000;
        build_buy(x, &FD, P("cucina"));
        build_buy(x, &FD, P("pascolo"));
    }
    guide_skip(&g);
    unsigned easy_multi = 0, easy_n = 0, hard_multi = 0;
    for (unsigned day = 0; day < 12; day++) {
        for (farm *x = &f; x; x = x == &f ? &g : NULL) {
            sim_advance(x, &FD, &GD, T0 + (int64_t)(day + 1) * SIM_MINUTES_PER_DAY, NULL);
            for (unsigned k = 0; k < FARM_ORDERS; k++) {
                const farm_order *o = &x->orders[k];
                if (o->kind != ORDER_NORMAL) continue;
                if (x == &f) {
                    easy_n++;
                    easy_multi += o->n > 1 || o->stars[0] > 1;
                } else {
                    hard_multi += o->n > 1;
                }
                memset(&x->orders[k], 0, sizeof(x->orders[k])); // posto libero per il prossimo
            }
        }
    }
    CHECK(easy_n > 5 && easy_multi == 0 && hard_multi > 0, "ordini facili: %u su %u; con la guida saltata %u piu' grandi",
          easy_n - easy_multi, easy_n, hard_multi);
    farm_free(&g);
    farm_free(&f);

    // Incarichi del giorno.
    farm_new(&f, &FD, &GD, T0);
    CHECK(tasks_refresh(&f, &FD, T0) && !tasks_refresh(&f, &FD, T0 + 600), "incarichi del giorno, una volta");
    const farm_tasks *k = &f.tasks;
    CHECK(k->t[0].kind != k->t[1].kind && k->t[1].kind != k->t[2].kind && k->t[0].kind != k->t[2].kind &&
          k->t[0].target && k->t[1].target && k->t[2].target && k->bonus_res >= 0, "3 incarichi diversi");
    unsigned kinds[TASK_KIND_COUNT] = {0};
    for (unsigned d = 0; d < 200; d++) {
        farm h;
        farm_new(&h, &FD, &GD, T0);
        tasks_refresh(&h, &FD, T0 + (int64_t)d * SIM_MINUTES_PER_DAY);
        for (unsigned j = 0; j < FARM_TASKS; j++) kinds[h.tasks.t[j].kind]++;
        farm_free(&h);
    }
    for (unsigned t = 0; t < TASK_KIND_COUNT; t++) CHECK(kinds[t] > 40, "tipo %u: %u volte", t, kinds[t]);
    // Un giorno diverso non conta.
    farm_task t0 = k->t[0];
    tasks_note(&f, (farm_task_kind)t0.kind, t0.param, t0.target, T0 - SIM_MINUTES_PER_DAY);
    CHECK(k->t[0].progress == 0, "ieri non conta");
    int64_t before = f.money;
    uint32_t sum = 0;
    for (unsigned j = 0; j < FARM_TASKS; j++) {
        const farm_task *x = &k->t[j];
        sum += x->money;
        if (x->target > 1) {
            tasks_note(&f, (farm_task_kind)x->kind, x->param, x->target - 1u, T0);
            CHECK(!x->done && x->progress == x->target - 1u, "a meta'");
        }
        tasks_note(&f, (farm_task_kind)x->kind, x->param, 5, T0);
        CHECK(x->done && x->progress == x->target, "incarico %u fatto", j);
    }
    CHECK(k->bonus && f.money == before + sum + k->bonus_money && farm_stock_count(&f.stock, k->bonus_res) == 1 &&
          k->done_total == 3, "tutti e 3: premio in piu'");
    // Domani si riparte; i giorni persi non si recuperano.
    CHECK(tasks_refresh(&f, &FD, T0 + 3 * SIM_MINUTES_PER_DAY) && !k->bonus && tasks_done_today(&f) == 0 &&
          k->done_total == 3, "nuovi incarichi");
    // Le azioni contano: raccolta, cibo, vendita, ordini e produzione simulata del giorno.
    farm_free(&f);
    farm_new(&f, &FD, &GD, T0);
    tasks_refresh(&f, &FD, T0);
    f.tasks.t[0] = (farm_task){TASK_PRODUCE, (int16_t)R("bacche"), 1000, 0, false, 100};
    f.tasks.t[1] = (farm_task){TASK_COLLECT, (int16_t)P("orto"), 1, 0, false, 100};
    f.tasks.t[2] = (farm_task){TASK_FEED, -1, 2, 0, false, 100};
    sim_advance(&f, &FD, &GD, T0 + 120, NULL);
    unsigned made = f.tasks.t[0].progress;
    CHECK(made > 0 && made == f.stats.produced[R("bacche")], "produzione del giorno: %u", made);
    farm_collect_all(&f);
    farm_stock_add(&f.stock, R("succo"), 1, 2);
    farm_feed(&f, &FD, 0, R("succo"));
    CHECK(f.tasks.t[1].done && f.tasks.t[2].progress == 1, "raccolta e cibo");
    int64_t next_day = sim_minutes_from_date(2026, 6, 11, 2, 0);
    sim_advance(&f, &FD, &GD, next_day, NULL);
    unsigned after = f.tasks.t[0].progress;
    CHECK(after >= made && f.stats.produced[R("bacche")] > after, "il giorno dopo non conta (%u)", after);
    char path[300];
    snprintf(path, sizeof(path), "%s/guida.pkf", TMP);
    CHECK(farm_save(&f, &FD, path) && farm_load(&g, &FD, path) == FARM_OK && same_state(&f, &g) &&
          g.tasks.t[0].param == R("bacche") && g.tasks.t[1].param == P("orto") && g.tasks.t[1].done &&
          g.tasks.bonus_res == f.tasks.bonus_res && g.guide.step == f.guide.step, "file");
    farm_free(&g);
    farm_free(&f);
    FD.guide_count = 0;
}

static void test_festivals(void) {
    printf("feste stagionali\n");
    struct {
        int m, d;
        fest_kind k;
    } days[] = {{3, 19, FEST_NONE},  {3, 20, FEST_FLOWERS}, {4, 3, FEST_FLOWERS},   {4, 4, FEST_NONE},
                {9, 22, FEST_HARVEST}, {10, 6, FEST_HARVEST}, {10, 24, FEST_LANTERNS}, {10, 31, FEST_LANTERNS},
                {12, 10, FEST_SNOW},  {12, 26, FEST_SNOW},   {12, 27, FEST_NONE},     {1, 1, FEST_NONE}};
    for (unsigned k = 0; k < sizeof(days) / sizeof(days[0]); k++) {
        sim_date d = {2026, days[k].m, days[k].d, 12, 0, 0};
        CHECK(festival_on(&d) == days[k].k, "%d/%d", days[k].d, days[k].m);
    }
    CHECK(festival_prod_mult(&FD, FEST_FLOWERS, P("prato"), R("fiori")) == 1.5f &&
          festival_prod_mult(&FD, FEST_HARVEST, P("frutteto"), R("frutta")) == 1.5f &&
          festival_prod_mult(&FD, FEST_HARVEST, P("lago"), R("alghe")) == 1.0f &&
          festival_prod_mult(&FD, FEST_NONE, P("prato"), R("fiori")) == 1.0f, "resa delle feste");
    CHECK(festival_price_mult(&FD, FEST_HARVEST, R("formaggio")) == 1.3f &&
          festival_price_mult(&FD, FEST_SNOW, R("sciarpa")) == 1.5f &&
          festival_price_mult(&FD, FEST_LANTERNS, R("lanterna")) == 1.3f &&
          festival_price_mult(&FD, FEST_SNOW, R("formaggio")) == 1.0f, "prezzi delle feste");
    CHECK(festival_night(&FD, FEST_LANTERNS, P("grotta")) && !festival_night(&FD, FEST_SNOW, P("grotta")),
          "Grotta al buio");
    int16_t fr[4];
    CHECK(festival_order_res(&FD, FEST_FLOWERS, fr, 4) == 2 && festival_order_res(&FD, FEST_SNOW, fr, 4) == 0,
          "ordini della Festa dei fiori");

    farm f;
    int64_t lantern = festival_start(FEST_LANTERNS, 2026);
    farm_new(&f, &FD, &GD, lantern - 600);
    // Notte delle lanterne: domanda delle Lanterne x3, Grotta sempre di notte.
    CHECK(town_market_demand(&f, &FD, R("lanterna"), lantern + 600) ==
              (unsigned)((float)FD.res[R("lanterna")].demand * 3.0f + 0.5f) &&
          town_market_demand(&f, &FD, R("lanterna"), lantern - 600) == FD.res[R("lanterna")].demand,
          "domanda delle Lanterne");
    f.money = 10000000;
    int grotta = P("grotta");
    build_buy(&f, &FD, grotta);
    int bid = mon_by_name(&f, "Bidoof");
    farm_assign(&f, &FD, (unsigned)bid, grotta, 0);
    farm_set_choice(&f, &FD, grotta, R("minifunghi"));
    int64_t noon_fest = lantern + 3 * SIM_MINUTES_PER_DAY + 12 * 60;
    int64_t noon_after = sim_minutes_from_date(2026, 11, 3, 12, 0);
    float a = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, noon_fest), b = sim_mon_rate(&f, &FD, &GD, (unsigned)bid, noon_after);
    CHECK(a != b, "a mezzogiorno la Grotta e' di notte durante la festa (%f / %f)", a, b);
    // Un cliente speciale in piu' il primo giorno, alle 9.
    int sc = -1;
    for (unsigned c = 0; c < FD.client_count; c++)
        if (FD.clients[c].special) sc = (int)c;
    f.reputation = FD.clients[sc].reputation;
    sim_date dd;
    sim_date_from_minutes(lantern, &dd);
    f.legend_month = dd.year * 12 + dd.month - 1; // il cliente del mese e' gia' passato
    f.last_seen = lantern + 8 * 60;
    sim_advance(&f, &FD, &GD, lantern + 9 * 60 + 1, NULL);
    CHECK(f.orders[FARM_SLOT_LEGEND].kind == ORDER_LEGEND && f.orders[FARM_SLOT_LEGEND].posted == lantern + 9 * 60,
          "la Viaggiatrice alla Notte delle lanterne");
    farm_free(&f);

    // Mercatino della neve: ordini con reputazione doppia.
    int64_t snow = festival_start(FEST_SNOW, 2026);
    farm_new(&f, &FD, &GD, snow);
    f.reputation = 3;
    unsigned seen = 0, even = 0;
    for (unsigned day = 0; day < 10; day++) {
        sim_advance(&f, &FD, &GD, snow + (int64_t)(day + 1) * SIM_MINUTES_PER_DAY, NULL);
        for (unsigned k = 0; k < FARM_ORDERS; k++) {
            const farm_order *o = &f.orders[k];
            if (o->kind != ORDER_NORMAL) continue;
            seen++;
            unsigned base = o->n;
            for (unsigned j = 0; j < o->n; j++)
                if (o->stars[j] > 1) {
                    base++;
                    break;
                }
            even += o->rep == base * 2;
            memset(&f.orders[k], 0, sizeof(f.orders[k]));
        }
    }
    CHECK(seen > 3 && even == seen, "reputazione doppia: %u ordini su %u", even, seen);
    farm_free(&f);

    // Fattoria didattica: +2 per Pokemon al lavoro durante una festa.
    int64_t hv = festival_start(FEST_HARVEST, 2026);
    unsigned pts[2];
    for (unsigned k = 0; k < 2; k++) {
        int64_t at = (k == 0 ? hv : hv - 2 * SIM_MINUTES_PER_DAY) + 10 * 60 + 59;
        farm_new(&f, &FD, &GD, at);
        f.places[P("biglietteria")].owned = true;
        f.places[P("biglietteria")].level = 1;
        sim_advance(&f, &FD, &GD, at + 1, NULL);
        pts[k] = f.town.visit_points;
        farm_free(&f);
    }
    unsigned workers = 0;
    farm_new(&f, &FD, &GD, T0);
    for (unsigned i = 0; i < f.mon_count; i++) workers += town_mon_points(&f, &FD, i) > 0;
    farm_free(&f);
    CHECK(pts[0] == pts[1] + FEST_ATTRACTION * workers, "attrattiva: %u alla Sagra, %u prima", pts[0], pts[1]);

    // Obiettivi delle feste: contano solo i prodotti fatti durante la festa.
    FD.goal_count = GOAL_COUNT;
    farm_new(&f, &FD, &GD, T0);
    int64_t fl = festival_start(FEST_FLOWERS, 2027);
    stats_produced(&f, &FD, R("fiori"), 150, fl - 60);
    stats_produced(&f, &FD, R("fiori"), 199, fl + 60);
    stats_produced(&f, &FD, R("bacche"), 50, fl + 60);
    int gk = fd_goal_find(&FD, "festa_fiori");
    CHECK(gk >= 0 && f.stats.festival[FEST_FLOWERS] == 199 && !diary_check(&f, &FD, fl + 60), "199 fiori della festa");
    stats_produced(&f, &FD, R("nettare"), 1, fl + 120);
    unsigned mails = f.mail_count;
    CHECK(diary_check(&f, &FD, fl + 120) >= 1 && diary_done(&f, (unsigned)gk), "obiettivo della Festa dei fiori");
    bool keepsake = false;
    for (unsigned m = mails; m < f.mail_count; m++)
        keepsake |= f.mail[m].param == gk && f.mail[m].res == R("ric_fiori") && f.mail[m].qty == 1;
    CHECK(keepsake && fd_decor_of(&FD, R("ric_fiori")), "decorazione ricordo per posta");
    farm g;
    copy_farm(&g, &f);
    CHECK(same_state(&f, &g) && g.stats.festival[FEST_FLOWERS] == 200, "file");
    farm_free(&g);
    farm_free(&f);
    FD.goal_count = 0;
}

static int recipe_of(const char *product) {
    int r = R(product);
    for (unsigned k = 0; k < FD.recipe_count; k++)
        if (FD.recipes[k].product == r) return (int)k;
    return -1;
}

// Fattoria pronta a rifondare: reputazione 10 e tutti i campi al livello 5.
static void ready_to_refound(farm *f) {
    f->reputation = FARM_REP_MAX;
    for (unsigned p = 0; p < FD.place_count; p++)
        if (FD.places[p].kind == PLACE_FIELD) f->places[p].owned = true, f->places[p].level = FD_MAX_LEVEL;
}

static void test_legacy(void) {
    printf("migliorie, Rifondazione, Semi d'oro e sfide\n");
    // Dati: 15 migliorie, 5 per ramo, in ordine.
    unsigned per[BRANCH_COUNT] = {0};
    for (unsigned k = 0; k < FD.perk_count; k++) {
        CHECK(FD.perks[k].tier == per[FD.perks[k].branch], "%s: posto nel ramo", FD.perks[k].key);
        per[FD.perks[k].branch]++;
        CHECK(FD.perks[k].money > 0 && FD.perks[k].n > 0, "%s: costo", FD.perks[k].key);
    }
    CHECK(FD.perk_count == PERK_COUNT && per[0] == 5 && per[1] == 5 && per[2] == 5, "%u migliorie", FD.perk_count);

    farm f;
    CHECK(farm_new(&f, &FD, &GD, T0), "partita nuova");
    int dep = fd_perk_of(&FD, PERK_DEPOSIT), slot = fd_perk_of(&FD, PERK_FIELD_SLOT);
    CHECK(dep >= 0 && slot >= 0, "migliorie dei campi");
    // Acquisto: in ordine, con ₽ e materiali.
    CHECK(perk_buy(&f, &FD, (unsigned)fd_perk_of(&FD, PERK_RARE)) == PERK_LOCKED, "serve quella prima");
    f.money = 0;
    CHECK(perk_buy(&f, &FD, (unsigned)dep) == PERK_NO_MONEY, "senza ₽");
    f.money = 1000000;
    CHECK(perk_buy(&f, &FD, (unsigned)dep) == PERK_NO_STOCK, "senza materiali");
    for (unsigned k = 0; k < FD.perk_count; k++)
        for (unsigned i = 0; i < FD.perks[k].n; i++) farm_stock_add(&f.stock, FD.perks[k].res[i], 1, FD.perks[k].qty[i]);
    int orto = P("orto");
    unsigned cap0 = farm_capacity(&f, &FD, orto), slots0 = farm_place_slots(&f, &FD, orto);
    int64_t money0 = f.money;
    uint32_t mat0 = farm_stock_count(&f.stock, FD.perks[dep].res[0]);
    CHECK(perk_buy(&f, &FD, (unsigned)dep) == PERK_OK && f.money == money0 - (int64_t)FD.perks[dep].money &&
              farm_stock_count(&f.stock, FD.perks[dep].res[0]) == mat0 - FD.perks[dep].qty[0],
          "comprata");
    CHECK(perk_buy(&f, &FD, (unsigned)dep) == PERK_OWNED, "una volta sola");
    CHECK(farm_capacity(&f, &FD, orto) == cap0 + cap0 / 10, "depositi +10%%: %u", farm_capacity(&f, &FD, orto));
    CHECK(farm_capacity(&f, &FD, P("cucina")) == fd_level_capacity(1), "i laboratori no");
    // Tutte le altre, ramo per ramo.
    for (unsigned tier = 0; tier < 5; tier++)
        for (unsigned k = 0; k < FD.perk_count; k++)
            if (FD.perks[k].tier == tier && (int)k != dep) CHECK(perk_buy(&f, &FD, k) == PERK_OK, "%s", FD.perks[k].key);
    CHECK(perk_owned(&f) == PERK_COUNT, "tutte");
    CHECK(farm_place_slots(&f, &FD, orto) == slots0 + 1, "un posto in piu' nei campi");
    CHECK(legacy_lab_queue(&f) == 4 && legacy_orders(&f) == 4, "coda e ordini");
    f.places[P("bancarella")].owned = true;
    f.places[P("molo")].owned = true;
    CHECK(services_stall_slots(&f, &FD) == 2 && services_ships_week(&f, &FD) == 2, "Bancarella e Molo");
    CHECK(services_stall_set(&f, &FD, 1, R("bacche"), 0) == SERV_OK, "secondo posto della Bancarella");
    unsigned d0 = town_market_demand(&f, &FD, R("legna"), T0);
    CHECK(d0 == (unsigned)(FD.res[R("legna")].demand * 1.2f + 0.5f), "domanda +20%%: %u", d0);
    // Quarto posto della coda e quarto ordine si salvano.
    int cucina = P("cucina");
    f.places[cucina].owned = true;
    int succo = recipe_of("succo");
    for (unsigned k = 0; k < 4; k++) CHECK(lab_queue_add(&f, &FD, cucina, succo) == LAB_OK, "coda %u", k);
    CHECK(lab_queue_add(&f, &FD, cucina, succo) == LAB_ERR_FULL, "coda piena a 4");
    f.orders[3] = (farm_order){.kind = ORDER_NORMAL, .client = 0, .n = 1, .res = {R("bacche")}, .qty = {5},
                               .stars = {1}, .money = 50, .posted = T0, .expires = T0 + 600};
    f.orders[FARM_SLOT_FAIR] = (farm_order){.kind = ORDER_FAIR, .client = -1, .n = 1, .res = {R("latte")}, .qty = {3},
                                            .stars = {1}, .money = 70, .posted = T0, .expires = T0 + 600};
    f.legacy.refounds = 2;
    f.legacy.seeds_bonus = 3;
    f.legacy.challenges = CHAL_HARD_YEAR;
    f.legacy.quit = CHAL_NO_AGENCY;
    f.legacy.charm = true;
    f.legacy.founded = T0 - 100;
    farm g;
    copy_farm(&g, &f);
    CHECK(same_state(&f, &g) && g.legacy.perks == f.legacy.perks && g.places[cucina].queue[3] == succo &&
              g.orders[3].kind == ORDER_NORMAL && g.orders[FARM_SLOT_FAIR].kind == ORDER_FAIR,
          "salvataggio");
    farm_free(&g);
    farm_free(&f);

    // --- Rifondazione ---
    CHECK(farm_new(&f, &FD, &GD, T0), "partita nuova");
    CHECK(refound_check(&f, &FD) == REFOUND_REP, "serve la reputazione 10");
    f.reputation = FARM_REP_MAX;
    CHECK(refound_check(&f, &FD) == REFOUND_FIELDS, "servono i campi al livello 5");
    ready_to_refound(&f);
    f.places[P("serra")].level = 4;
    CHECK(refound_check(&f, &FD) == REFOUND_FIELDS, "anche la Serra");
    ready_to_refound(&f);
    CHECK(refound_check(&f, &FD) == REFOUND_OK, "si puo' rifondare");
    // Cio' che si perde e cio' che resta.
    uint8_t iv[6] = {31, 31, 31, 31, 31, 31};
    int a = farm_add_internal(&f, &GD, 25, 30, 0x12345678u, iv), b = farm_add_internal(&f, &GD, 133, 20, 0x2468ACE0u, iv);
    CHECK(a >= 0 && b >= 0, "due Pokemon interni");
    farm_assign(&f, &FD, (unsigned)a, orto, 1);
    uint32_t keep[2] = {f.mons[a].id, f.mons[b].id};
    farm_job_add(&f, f.mons[a].pid, f.mons[a].otid, orto, 5000);
    f.money = 99999;
    farm_stock_add(&f.stock, R("legna"), 1, 500);
    f.legacy.perks = 1u << PERK_DEPOSIT;
    f.goals_done = 5;
    f.stats.produced[0] = 777;
    f.legends_got[0] = 150, f.legends_got_n = 1;
    f.secrets_known = 3;
    f.exchange_seq = 42;
    f.legacy.challenges = CHAL_NO_AGENCY | CHAL_HALF_MARKET;
    f.legacy.quit = CHAL_HARD_YEAR;
    uint32_t next_id = f.next_mon_id, starter_pid = f.mons[0].pid;
    uint32_t bad[1] = {9999};
    CHECK(refound(&f, &FD, &GD, bad, 1, 0, NULL) == REFOUND_KEEP && f.money == 99999, "Pokemon da tenere inesistente");
    uint32_t seven[7] = {0};
    CHECK(refound(&f, &FD, &GD, seven, 7, 0, NULL) == REFOUND_KEEP, "al massimo 6");
    uint32_t twice[2] = {keep[0], keep[0]};
    CHECK(refound(&f, &FD, &GD, twice, 2, 0, NULL) == REFOUND_KEEP, "niente doppioni");
    refound_info info;
    CHECK(refound(&f, &FD, &GD, keep, 2, CHAL_HARD_YEAR, &info) == REFOUND_OK, "rifondata");
    CHECK(info.kept == 2 && info.completed == (CHAL_NO_AGENCY | CHAL_HALF_MARKET) && info.seeds_won == 2,
          "sfide completate: %u semi", info.seeds_won);
    CHECK(f.money == 0 && f.reputation == 0 && farm_stock_count(&f.stock, R("legna")) == 0, "₽, reputazione e magazzino");
    CHECK(!f.places[P("pascolo")].owned && f.places[orto].owned && f.places[orto].level == 1, "luoghi e livelli");
    CHECK(f.mon_count == 5 && f.mons[3].id == keep[0] && f.mons[4].id == keep[1] && f.mons[3].place < 0 &&
              f.mons[3].species == 25,
          "3 lavoratori nuovi e i 2 tenuti, a riposo");
    CHECK(f.mons[0].id == next_id && f.mons[0].pid != starter_pid && f.mons[0].pid % 25 == starter_pid % 25 &&
              f.next_mon_id == next_id + 3,
          "lavoratori nuovi con id e PID nuovi, stessa natura");
    CHECK(f.mons[0].place >= 0, "lavoratori nuovi al lavoro");
    CHECK(farm_job_points(&f, f.mons[3].pid, f.mons[3].otid, orto) >= 5000, "mestieri tenuti");
    CHECK(f.legacy.perks == 1u << PERK_DEPOSIT && f.goals_done == 5 && f.stats.produced[0] == 777 &&
              f.legends_got_n == 1 && f.secrets_known == 3 && f.exchange_seq == 42,
          "migliorie, obiettivi, statistiche, collezioni, cambio");
    CHECK(f.legacy.refounds == 1 && f.legacy.seeds_bonus == 2 && legacy_seeds(&f) == 3 &&
              f.legacy.challenges == CHAL_HARD_YEAR && !f.legacy.quit && f.legacy.founded == T0,
          "Semi d'oro: %u", legacy_seeds(&f));
    CHECK(fabsf(legacy_seed_mult(&f) - 1.3f) < 1e-5f, "produzione +30%%");
    {
        farm g2;
        copy_farm(&g2, &f);
        CHECK(same_state(&f, &g2) && g2.legacy.challenges == CHAL_HARD_YEAR && g2.legacy.refounds == 1, "salvata");
        farm_free(&g2);
    }
    // I Semi aumentano la resa (stesso Pokemon e minuto, senza Semi).
    {
        float with = sim_mon_rate(&f, &FD, &GD, 0, T0 + 60);
        uint16_t r0 = f.legacy.refounds;
        uint8_t b0 = f.legacy.seeds_bonus;
        f.legacy.refounds = 0, f.legacy.seeds_bonus = 0;
        float without = sim_mon_rate(&f, &FD, &GD, 0, T0 + 60);
        f.legacy.refounds = r0, f.legacy.seeds_bonus = b0;
        CHECK(without > 0.0f && fabsf(with / without - 1.3f) < 1e-3f, "resa con i Semi: %.3f / %.3f", with, without);
    }
    // Limite: 5 dalle rifondazioni, 10 in tutto.
    f.legacy.refounds = 9, f.legacy.seeds_bonus = 0;
    CHECK(legacy_seeds(&f) == 5, "5 dalle rifondazioni");
    f.legacy.seeds_bonus = 9;
    CHECK(legacy_seeds(&f) == FARM_SEEDS_MAX, "10 in tutto");
    f.legacy.refounds = 1, f.legacy.seeds_bonus = 2;

    // Sfide: Anno difficile.
    FD.cfg.inc_chance = (uint8_t)INC_CHANCE;
    CHECK(legacy_inc_chance(&f, &FD) == (INC_CHANCE * 2 > 100 ? 100u : INC_CHANCE * 2u) &&
              legacy_inc_chance(NULL, &FD) == INC_CHANCE,
          "imprevisti x2: %u", legacy_inc_chance(&f, &FD));
    FD.cfg.inc_chance = 0;
    f.places[P("torre")].owned = true;
    CHECK(services_forecast_days(&f, &FD) == 0, "niente Torre meteo");
    CHECK(legacy_challenge_quit(&f, CHAL_HARD_YEAR) && !f.legacy.challenges && f.legacy.quit == CHAL_HARD_YEAR &&
              services_forecast_days(&f, &FD) == 1 && !legacy_challenge_quit(&f, CHAL_HARD_YEAR),
          "sfida abbandonata");
    // Senza Agenzia.
    f.legacy.challenges = CHAL_NO_AGENCY;
    CHECK(roster_hire(&f, &FD, &GD, 0, NULL) == HIRE_CLOSED, "Agenzia chiusa");
    // Mercato a meta'.
    f.legacy.challenges = 0;
    uint64_t full = market_quote(&f, &FD, R("lingotto"), 1, 10, T0);
    f.legacy.challenges = CHAL_HALF_MARKET;
    uint64_t half = market_quote(&f, &FD, R("lingotto"), 1, 10, T0);
    CHECK(half * 2 + 10 >= full && half * 2 <= full + 10 && half < full, "mercato a meta': %llu / %llu",
          (unsigned long long)half, (unsigned long long)full);
    // Senza recupero: al massimo un giorno offline.
    f.legacy.challenges = CHAL_NO_RECOVERY;
    sim_report rep;
    sim_advance(&f, &FD, &GD, f.last_seen + 3 * SIM_MINUTES_PER_DAY, &rep);
    CHECK(rep.lost == 2 * SIM_MINUTES_PER_DAY && rep.simulated == SIM_MINUTES_PER_DAY, "un giorno offline: %lld persi",
          (long long)rep.lost);
    // Solo banca: niente interni nuovi; i tenuti prendono il posto dei lavoratori iniziali.
    f.legacy.challenges = CHAL_BANK_ONLY;
    CHECK(farm_add_internal(&f, &GD, 25, 5, 1, iv) < 0, "niente Pokemon interni nuovi");
    f.legacy.challenges = 0;
    ready_to_refound(&f);
    uint32_t four[4] = {f.mons[0].id, f.mons[1].id, f.mons[3].id, f.mons[4].id};
    CHECK(refound(&f, &FD, &GD, four, 4, CHAL_BANK_ONLY, NULL) == REFOUND_KEEP, "Solo banca: al massimo 3 tenuti");
    CHECK(refound(&f, &FD, &GD, four + 2, 2, CHAL_BANK_ONLY, &info) == REFOUND_OK && f.mon_count == 3 &&
              f.mons[1].id == four[2] && f.mons[2].id == four[3] && !info.seeds_won && legacy_seeds(&f) == 4,
          "Solo banca: un lavoratore nuovo e i 2 tenuti");
    // Arrivando alla prossima con la sfida: +2 Semi.
    ready_to_refound(&f);
    CHECK(refound(&f, &FD, &GD, NULL, 0, 0, &info) == REFOUND_OK && info.seeds_won == 2 && legacy_seeds(&f) == 7,
          "Solo banca completata: %u semi", legacy_seeds(&f));
    // Un Pokemon della banca in fattoria ferma la Rifondazione.
    ready_to_refound(&f);
    f.mons[0].origin = MON_BANK;
    CHECK(refound_check(&f, &FD) == REFOUND_BANK, "Pokemon della banca da rimandare");
    f.mons[0].origin = MON_INTERNAL;
    farm_free(&f);

    // --- Amuleto cromatico ---
    CHECK(farm_new(&f, &FD, &GD, T0), "partita nuova");
    int ric = P("ricerca"), am = recipe_of("amuleto");
    CHECK(am >= 0 && FD.recipes[am].level == 5 && !market_sells(&FD, R("amuleto")), "ricetta dell'Amuleto");
    f.places[ric].owned = true, f.places[ric].level = 5;
    CHECK(!farm_set_choice(&f, &FD, ric, am) && lab_queue_add(&f, &FD, ric, am) == LAB_ERR_RECIPE,
          "prima della Rifondazione no");
    f.legacy.refounds = 1;
    CHECK(farm_set_choice(&f, &FD, ric, am), "dopo si'");
    for (unsigned i = 0; i < FD.recipes[am].n_in; i++) farm_stock_add(&f.stock, FD.recipes[am].in[i].res, 1, 1000);
    // Tre Pokemon nel Laboratorio di ricerca finche' non e' pronto.
    for (unsigned i = 0; i < 3; i++) {
        f.mons[i].level = 100;
        farm_unassign(&f, i);
        farm_assign(&f, &FD, i, ric, i);
    }
    for (unsigned d = 0; d < 30 && !f.legacy.charm; d++) {
        for (unsigned i = 0; i < 3; i++) f.mons[i].energy = FARM_ENERGY_MAX;
        sim_advance(&f, &FD, &GD, f.last_seen + SIM_MINUTES_PER_DAY, NULL);
    }
    CHECK(f.legacy.charm && legacy_shiny_mult(&f) == 3 && farm_stock_count(&f.places[ric].deposit, R("amuleto")) == 0,
          "Amuleto pronto: non va in deposito");
    CHECK(lab_queue_add(&f, &FD, ric, am) == LAB_ERR_RECIPE, "uno solo");
    farm_free(&f);

    // --- Mani attente: ingredienti risparmiati ---
    for (unsigned with = 0; with < 2; with++) {
        CHECK(farm_new(&f, &FD, &GD, T0), "partita nuova");
        if (with) f.legacy.perks = 1u << PERK_INGREDIENTS;
        f.places[cucina].owned = true;
        CHECK(farm_set_choice(&f, &FD, cucina, succo), "succo");
        farm_stock_add(&f.stock, R("bacche"), 1, 100000);
        for (unsigned i = 0; i < 3; i++) {
            f.mons[i].level = 100;
            farm_unassign(&f, i);
            farm_assign(&f, &FD, i, cucina, i);
        }
        for (unsigned d = 0; d < 10; d++) {
            for (unsigned i = 0; i < 3; i++) f.mons[i].energy = FARM_ENERGY_MAX;
            sim_advance(&f, &FD, &GD, f.last_seen + SIM_MINUTES_PER_DAY, NULL);
            farm_collect(&f, cucina);
        }
        uint32_t used = 100000 - farm_stock_count(&f.stock, R("bacche"));
        uint64_t made = f.stats.produced[R("succo")];
        float per = made ? (float)used / (float)made : 0.0f;
        if (with) CHECK(made > 50 && per > 2.6f && per < 2.8f, "con la miglioria: %.2f bacche per Succo", per);
        else CHECK(made > 50 && per > 2.9f && per <= 3.01f, "senza: %.2f bacche per Succo", per);
        farm_free(&f);
    }
}

static int last_mail(const farm *f, unsigned kind) {
    for (int i = (int)f->mail_count - 1; i >= 0; i--)
        if (f->mail[i].kind == kind) return i;
    return -1;
}

static void test_story(void) {
    printf("Storia, profilo, titoli e Almanacco\n");
    // Dati.
    CHECK(FD.chapter_count == 6 && FD.title_count == 15, "%u capitoli, %u titoli", FD.chapter_count, FD.title_count);
    for (unsigned k = 0; k < FD.chapter_count; k++)
        CHECK(FD.chapters[k].text[LANG_IT] && FD.chapters[k].text[LANG_EN] && FD.chapters[k].n_cond >= 1 &&
                  FD.chapters[k].text[LANG_IT][strlen(FD.chapters[k].text[LANG_IT]) - 1] != '\n',
              "capitolo %s", FD.chapters[k].key);
    CHECK(FD.chapters[5].legend && FD.chapters[2].secret && FD.chapters[2].discount == P("frutteto") &&
              FD.chapters[4].n_cond == 2,
          "premi dei capitoli");

    farm f;
    CHECK(farm_new(&f, &FD, &GD, T0), "partita nuova");
    CHECK(f.story.discount == -1 && f.story.title == -1 && !f.story.chapters, "storia da iniziare");
    // Capitolo 1 subito, il 2 con 5 luoghi.
    CHECK(story_check(&f, &FD, &GD, T0) == 1 && f.story.chapters == 1, "la lettera del vecchio fattore");
    int ml = last_mail(&f, MAIL_STORY);
    CHECK(ml >= 0 && f.mail[ml].param == 0 && f.mail[ml].money == FD.chapters[0].money && mail_has_prize(&f.mail[ml]),
          "capitolo per posta con il premio");
    CHECK(story_check(&f, &FD, &GD, T0) == 0, "il 2 aspetta");
    f.places[P("pascolo")].owned = f.places[P("bosco")].owned = f.places[P("cucina")].owned = true;
    CHECK(story_check(&f, &FD, &GD, T0) == 1 && f.mail[last_mail(&f, MAIL_STORY)].res == R("concime"),
          "i primi raccolti");
    // Capitolo 3: una ricetta segreta e il Frutteto a meta' prezzo.
    unsigned secrets0 = lab_secrets_left(&f, &FD);
    f.reputation = 3;
    CHECK(story_check(&f, &FD, &GD, T0) == 1 && lab_secrets_left(&f, &FD) == secrets0 - 1, "ricetta segreta svelata");
    int fr = P("frutteto");
    CHECK(f.story.discount == fr && story_place_price(&f, &FD, fr) == FD.places[fr].price / 2 &&
              story_place_price(&f, &FD, P("lago")) == FD.places[P("lago")].price,
          "Frutteto a meta' prezzo");
    f.money = FD.places[fr].price / 2;
    CHECK(build_buy(&f, &FD, fr) == BUILD_OK && f.money == 0 && f.story.discount == -1, "comprato con lo sconto");
    // Capitolo 4 con il cliente speciale, 5 con reputazione 6 e 3 leggendari, 6 con reputazione 10.
    f.reputation = 10;
    CHECK(story_check(&f, &FD, &GD, T0) == 0, "la Viaggiatrice non e' ancora passata");
    f.legend_month = 2026 * 12 + 5;
    CHECK(story_check(&f, &FD, &GD, T0) == 1 && f.story.chapters == 4, "la Viaggiatrice");
    f.legends_got[0] = 150, f.legends_got[1] = 151, f.legends_got_n = 2;
    CHECK(story_check(&f, &FD, &GD, T0) == 0, "servono 3 leggendari");
    f.legends_got[2] = 249, f.legends_got_n = 3;
    CHECK(story_check(&f, &FD, &GD, T0) == 2 && f.story.chapters == 6, "il segreto e la promessa");
    ml = last_mail(&f, MAIL_STORY);
    CHECK(ml >= 0 && f.mail[ml].param == 5 && f.mail[ml].species && f.legends_got_n == 4 &&
              diary_has_legend(&f, f.mail[ml].species) && f.mail[ml].species != 150 && f.mail[ml].species != 151,
          "leggendario garantito: %u", f.mail[ml].species);
    unsigned before = f.mon_count;
    f.places[P("dormitorio")].level = 5;
    CHECK(mail_claim(&f, &FD, &GD, (unsigned)ml, NULL) == MAIL_CLAIM_OK && f.mon_count == before + 1 &&
              f.mons[before].species == f.mail[ml].species,
          "il leggendario arriva in fattoria");
    CHECK(story_check(&f, &FD, &GD, T0) == 0, "finita");

    // Titoli.
    CHECK(story_titles_check(&f, &FD) >= 1, "titoli sbloccati");
    int mano = fd_title_find(&FD, "mano_oro"), legg = fd_title_find(&FD, "fattore_legg");
    CHECK(story_title_got(&f, (unsigned)legg) && !story_title_got(&f, (unsigned)mano), "reputazione 10 si', mano d'oro no");
    CHECK(!story_set_title(&f, &FD, mano) && f.story.title == -1, "un titolo non sbloccato non si mostra");
    f.stats.stars3 = 100;
    story_titles_check(&f, &FD);
    CHECK(story_set_title(&f, &FD, mano) && !strcmp(story_title_name(&f, &FD, LANG_IT), "Mano d'oro") &&
              !strcmp(story_title_name(&f, &FD, LANG_EN), "Golden hand"),
          "titolo mostrato");

    // Profilo del 3DS.
    CHECK(!story_set_profile(&f, "Ada", 2, 30) && !story_set_profile(&f, "Ada", 13, 1), "date impossibili");
    CHECK(story_set_profile(&f, "Ada", 2, 29), "29 febbraio");
    sim_date d28 = {2027, 2, 28, 0, 0, 0}, d29 = {2028, 2, 29, 0, 0, 0}, d28b = {2028, 2, 28, 0, 0, 0};
    CHECK(story_is_birthday(&f, &d28) && story_is_birthday(&f, &d29) && !story_is_birthday(&f, &d28b),
          "negli anni non bisestili si festeggia il 28");
    story_set_name(&f, "àèìòùàèìòùàèìòùàè"); // 17 caratteri da 2 byte
    CHECK(strlen(f.story.name) == 30 && !strncmp(f.story.name, "àèìòùàèìòùàèìòù", 30), "nome tagliato: %s", f.story.name);
    CHECK(story_set_profile(&f, "Ada", 0, 0) && !f.story.bday_month, "senza compleanno");
    {
        sim_date c;
        sim_date_from_minutes(f.created, &c);
        CHECK(story_is_birthday(&f, &c), "senza compleanno vale la fondazione");
    }
    // Salvataggio di storia, titoli e Almanacco.
    almanac_update(&f, &FD);
    f.story.discount = (int16_t)P("lago");
    farm g;
    copy_farm(&g, &f);
    CHECK(same_state(&f, &g) && g.story.chapters == 6 && g.story.title == mano && g.story.titles == f.story.titles &&
              !strcmp(g.story.name, "Ada") && g.story.discount == P("lago") &&
              !memcmp(&g.almanac, &f.almanac, sizeof(f.almanac)),
          "salvataggio");
    farm_free(&g);
    // La Rifondazione tiene storia, titoli e Almanacco.
    f.mons[before].origin = MON_INTERNAL;
    for (unsigned i = 0; i < f.mon_count; i++)
        if (f.mons[i].origin == MON_BANK) f.mons[i].origin = MON_INTERNAL;
    for (unsigned p = 0; p < FD.place_count; p++)
        if (FD.places[p].kind == PLACE_FIELD) f.places[p].owned = true, f.places[p].level = FD_MAX_LEVEL;
    farm_almanac al = f.almanac;
    CHECK(refound(&f, &FD, &GD, NULL, 0, 0, NULL) == REFOUND_OK && f.story.chapters == 6 && f.story.title == mano &&
              !strcmp(f.story.name, "Ada") && !memcmp(&al, &f.almanac, sizeof(al)),
          "dopo la Rifondazione");
    farm_free(&f);

    // Compleanno: regalo per posta a mezzanotte, cliente speciale alle 9, pagina della Gazzetta.
    CHECK(farm_new(&f, &FD, &GD, T0), "partita nuova");
    sim_date t0;
    sim_date_from_minutes(T0, &t0);
    int64_t next = sim_minutes_from_date(t0.year, t0.month, t0.day, 0, 0) + SIM_MINUTES_PER_DAY;
    sim_date nd;
    sim_date_from_minutes(next, &nd);
    story_set_profile(&f, "Ada", (unsigned)nd.month, (unsigned)nd.day);
    sim_advance(&f, &FD, &GD, next + 10 * 60, NULL);
    int mb = last_mail(&f, MAIL_BIRTHDAY);
    CHECK(mb >= 0 && f.mail[mb].money == STORY_BIRTHDAY_MONEY &&
              (f.mail[mb].species || f.mail[mb].res == R(STORY_BIRTHDAY_RES)) && f.story.bday_year == nd.year,
          "regalo di compleanno");
    if (!FD.rom) CHECK(f.mail[mb].res == R(STORY_BIRTHDAY_RES) && f.mail[mb].qty == STORY_BIRTHDAY_QTY, "senza ROM: Perle");
    CHECK(f.orders[FARM_SLOT_LEGEND].kind == ORDER_LEGEND, "cliente speciale garantito, anche con reputazione 0");
    gazette gz;
    gazette_build(&f, &FD, &GD, next + 8 * 60, &gz);
    CHECK(gz.birthday, "pagina speciale della Gazzetta");
    gazette_build(&f, &FD, &GD, next + SIM_MINUTES_PER_DAY + 8 * 60, &gz);
    CHECK(!gz.birthday, "solo quel giorno");
    unsigned mails = f.mail_count;
    sim_advance(&f, &FD, &GD, next + SIM_MINUTES_PER_DAY - 1, NULL);
    unsigned gifts = 0;
    for (unsigned i = 0; i < f.mail_count; i++) gifts += f.mail[i].kind == MAIL_BIRTHDAY;
    CHECK(gifts == 1 && f.mail_count >= mails - 1, "un regalo solo");

    // Almanacco: cio' che si e' visto nel giorno simulato.
    CHECK(almanac_known(&f, &FD, ALM_RES, (unsigned)R("bacche")) && !almanac_known(&f, &FD, ALM_RES, (unsigned)R("perle")) &&
              almanac_known(&f, &FD, ALM_PLACE, (unsigned)P("orto")) &&
              !almanac_known(&f, &FD, ALM_PLACE, (unsigned)P("lago")),
          "risorse e luoghi");
    uint32_t tr = 0;
    for (unsigned i = 0; i < f.mon_count; i++) tr |= farm_traits(f.mons[i].pid);
    CHECK(f.almanac.traits == (tr & ((1u << TRAIT_COUNT) - 1u)) && almanac_count(&f, &FD, ALM_TRAIT) > 0, "tratti");
    CHECK(almanac_total(&FD, ALM_RES) == FD.res_count - 1 && almanac_total(&FD, ALM_AURA) == AURA_COUNT - 1 &&
              almanac_total(&FD, ALM_WILD) == FD.wild_count,
          "voci in tutto");
    int succo = recipe_of("succo");
    CHECK(!almanac_known(&f, &FD, ALM_RECIPE, (unsigned)succo), "ricetta mai usata");
    int cucina = P("cucina");
    f.places[cucina].owned = true;
    farm_set_choice(&f, &FD, cucina, succo);
    farm_stock_add(&f.stock, R("bacche"), 1, 100);
    farm_unassign(&f, 0);
    farm_assign(&f, &FD, 0, cucina, 0);
    sim_advance(&f, &FD, &GD, f.last_seen + 120, NULL);
    CHECK(almanac_known(&f, &FD, ALM_RECIPE, (unsigned)succo), "ricetta usata");
    int16_t rc[8];
    CHECK(almanac_made_by(&FD, R("succo"), rc, 8) == 1 && rc[0] == succo, "il Succo viene dalla Cucina");
    unsigned uses = almanac_used_by(&FD, R("bacche"), rc, 8);
    bool has = false;
    for (unsigned k = 0; k < uses && k < 8; k++) has |= rc[k] == succo;
    CHECK(uses >= 2 && has, "le Bacche servono a %u ricette", uses);
    // Selvatici e clienti.
    CHECK(!almanac_known(&f, &FD, ALM_WILD, 0), "selvatico mai visto");
    f.beasts[0] = (farm_beast){FD.wilds[0].species, 1, 0, 0};
    f.beast_count = 1;
    CHECK(almanac_known(&f, &FD, ALM_WILD, 0), "selvatico nel Bestiario");
    CHECK(almanac_known(&f, &FD, ALM_CLIENT, (unsigned)f.orders[FARM_SLOT_LEGEND].client), "cliente speciale conosciuto");
    farm_free(&f);
}

static void test_comfort(void) {
    printf("Comodita': registro, vacanza, assegnazione, liste, Fine giornata, minigiochi, notifiche\n");
    farm f;
    CHECK(farm_new(&f, &FD, &GD, T0), "partita nuova");
    CHECK(f.eod.steps == EOD_ALL && !f.events.n && !vacation_active(&f), "comodita' iniziali");

    // Registro degli eventi.
    int orto = P("orto");
    farm_stock_add(&f.places[orto].deposit, R("bacche"), 1, 12);
    CHECK(farm_collect(&f, orto) == 12, "raccolta");
    const farm_event *e = events_get(&f, 0);
    CHECK(e && e->kind == EV_COLLECT && e->place == orto && e->qty == 12, "evento di raccolta");
    uint64_t got = 0;
    CHECK(market_sell(&f, &FD, R("bacche"), 1, 5, f.last_seen, &got) == MARKET_OK, "vendita");
    e = events_get(&f, 0);
    CHECK(e && e->kind == EV_SELL && e->res == R("bacche") && e->qty == 5 && e->money == got && got > 0,
          "evento di vendita");
    sim_advance(&f, &FD, &GD, f.last_seen + 1440, NULL);
    bool gazette = false;
    for (unsigned k = 0; k < f.events.n; k++) gazette |= events_get(&f, k)->kind == EV_GAZETTE;
    CHECK(gazette, "la Gazzetta nel registro");
    CHECK(events_recent(&f, f.last_seen) == f.events.n && events_recent(&f, f.last_seen + 8 * 1440) == 0,
          "eventi recenti");
    farm g;
    copy_farm(&g, &f);
    for (unsigned k = 0; k < FARM_EVENTS + 10; k++) {
        farm_event x = {.t = g.last_seen, .kind = EV_HATCH, .place = -1, .res = -1, .species = (uint16_t)(k + 1)};
        events_add(&g, &x);
    }
    CHECK(g.events.n == FARM_EVENTS && events_get(&g, 0)->species == FARM_EVENTS + 10 &&
              events_get(&g, FARM_EVENTS - 1)->species == 11 && !events_get(&g, FARM_EVENTS),
          "anello degli eventi");
    farm_free(&g);

    // Vacanza: il tempo si ferma.
    copy_farm(&g, &f);
    int64_t t0 = g.last_seen;
    g.mons[0].cold_until = t0 + 100;
    g.mons[1].energy = 20;
    int pl = g.mons[0].place;
    uint32_t dep0 = farm_stock_total(&g.places[pl].deposit);
    CHECK(vacation_start(&g, 0) == VAC_ARGS && vacation_start(&g, 31) == VAC_ARGS, "giorni 1..30");
    CHECK(vacation_start(&g, 3) == VAC_OK && vacation_active(&g) && vacation_start(&g, 2) == VAC_ACTIVE, "in vacanza");
    sim_report rep;
    sim_advance(&g, &FD, &GD, t0 + 2 * 1440, &rep);
    CHECK(rep.vacation && g.last_seen == t0 && farm_stock_total(&g.places[pl].deposit) == dep0,
          "durante la vacanza non succede nulla");
    sim_advance(&g, &FD, &GD, t0 + 3 * 1440, &rep);
    CHECK(!vacation_active(&g) && g.last_seen == t0 + 3 * 1440, "vacanza finita");
    CHECK(g.mons[0].cold_until == t0 + 3 * 1440 + 100, "raffreddore spostato, non scaduto");
    CHECK(g.mons[1].energy == FARM_ENERGY_MAX, "energia piena al ritorno");
    CHECK(vacation_start(&g, 1) == VAC_TOO_SOON && vacation_next(&g) == t0 + 30 * 1440, "una ogni 30 giorni");
    sim_advance(&g, &FD, &GD, t0 + 30 * 1440, NULL);
    CHECK(vacation_start(&g, 5) == VAC_OK, "di nuovo dopo 30 giorni");
    CHECK(vacation_end(&g, g.last_seen + 1440) == VAC_OK && !vacation_active(&g) &&
              g.last_seen == t0 + 30 * 1440 + 1440 && vacation_end(&g, 0) == VAC_NONE,
          "rientro anticipato");
    farm_free(&g);

    // Assegnazione automatica.
    copy_farm(&g, &f);
    g.places[P("pascolo")].owned = true;
    for (unsigned i = 0; i < g.mon_count; i++) farm_unassign(&g, i);
    CHECK(autoassign_place_value(&g, &FD, orto) > 0, "valore dell'Orto");
    autoassign_move mv[AUTOASSIGN_MAX];
    float gain = 0;
    uint8_t *before;
    size_t nb;
    farm_serialize(&g, &FD, &before, &nb);
    unsigned n = autoassign_plan(&g, &FD, &GD, g.last_seen, mv, AUTOASSIGN_MAX, &gain);
    farm h;
    copy_farm(&h, &g);
    CHECK(n == g.mon_count && gain > 0, "%u spostamenti, %.1f ₽/h", n, gain);
    bool plan_same = true;
    {
        uint8_t *after;
        size_t na;
        farm_serialize(&g, &FD, &after, &na);
        plan_same = na == nb && !memcmp(before, after, na);
        free(after);
    }
    free(before);
    CHECK(plan_same, "l'anteprima non cambia la partita");
    CHECK(autoassign_apply(&g, &FD, mv, n) == n, "applicato");
    unsigned working = 0;
    for (unsigned i = 0; i < g.mon_count; i++) working += g.mons[i].place >= 0;
    CHECK(working == g.mon_count, "tutti al lavoro");
    // Lucchetto e preferiti.
    for (unsigned i = 0; i < h.mon_count; i++) farm_unassign(&h, i);
    farm_lock_slot(&h, orto, 0, true);
    CHECK(farm_slot_locked(&h, orto, 0) && !farm_slot_locked(&h, orto, 1), "posto chiuso");
    farm_set_favorite(&h, 0, true);
    n = autoassign_plan(&h, &FD, &GD, h.last_seen, mv, AUTOASSIGN_MAX, &gain);
    bool ok = n == h.mon_count - 1;
    for (unsigned k = 0; k < n; k++) ok &= !(mv[k].place == orto && mv[k].slot == 0) && mv[k].mon != h.mons[0].id;
    CHECK(ok, "rispetta lucchetti e preferiti");
    farm_lock_slot(&h, orto, 0, false);
    CHECK(!farm_slot_locked(&h, orto, 0), "posto riaperto");
    farm_free(&h);

    // Filtri e ordinamenti.
    uint16_t list[64];
    monlist_filter flt;
    monlist_filter_none(&flt);
    CHECK(monlist_build(&g, &FD, &GD, &flt, MON_SORT_NONE, -1, false, g.last_seen, list, 64) == g.mon_count,
          "tutti senza filtri");
    flt.only_free = true;
    CHECK(monlist_build(&g, &FD, &GD, &flt, MON_SORT_NONE, -1, false, g.last_seen, list, 64) == 0, "nessuno libero");
    monlist_filter_none(&flt);
    g.mons[0].level = 50;
    n = monlist_build(&g, &FD, &GD, &flt, MON_SORT_LEVEL, -1, false, g.last_seen, list, 64);
    ok = n == g.mon_count && list[0] == 0;
    for (unsigned k = 1; k < n; k++) ok &= g.mons[list[k - 1]].level >= g.mons[list[k]].level;
    CHECK(ok, "per livello");
    g.mons[1].energy = 5;
    flt.energy_max = 10;
    n = monlist_build(&g, &FD, &GD, &flt, MON_SORT_NONE, -1, false, g.last_seen, list, 64);
    CHECK(n >= 1 && list[0] == 1, "filtro dell'energia");
    monlist_filter_none(&flt);
    farm_set_favorite(&g, 2, true);
    n = monlist_build(&g, &FD, &GD, &flt, MON_SORT_LEVEL, -1, true, g.last_seen, list, 64);
    CHECK(n && list[0] == 2, "preferiti in cima");
    n = monlist_build(&g, &FD, &GD, &flt, MON_SORT_RATE, orto, false, g.last_seen, list, 64);
    CHECK(n == g.mon_count, "per resa nell'Orto");
    // Magazzino.
    farm_stock_add(&g.stock, R("legna"), 1, 40);
    farm_stock_add(&g.stock, R("perle"), 2, 3);
    stock_entry se[160];
    n = stock_list(&g, &FD, g.last_seen, 0, STOCK_SORT_QTY, LANG_IT, se, 160);
    ok = n >= 2;
    for (unsigned k = 1; k < n; k++) ok &= se[k - 1].qty >= se[k].qty;
    CHECK(ok, "magazzino per quantita'");
    n = stock_list(&g, &FD, g.last_seen, 0, STOCK_SORT_VALUE, LANG_IT, se, 160);
    ok = n >= 2;
    for (unsigned k = 1; k < n; k++) ok &= se[k - 1].value >= se[k].value;
    CHECK(ok, "magazzino per valore");
    g.places[P("cucina")].owned = true;
    farm_set_choice(&g, &FD, P("cucina"), fd_recipe_find(&FD, P("cucina"), R("succo")));
    n = stock_list(&g, &FD, g.last_seen, 0, STOCK_SORT_NAME, LANG_IT, se, 160);
    ok = true;
    for (unsigned k = 0; k < n; k++) ok &= se[k].idle == stock_idle(&g, &FD, se[k].res, g.last_seen);
    CHECK(ok && stock_in_use(&g, &FD, R("bacche")), "risorse ferme e usate");
    farm_free(&g);

    // Fine giornata.
    copy_farm(&g, &f);
    int cucina = P("cucina"), succo = fd_recipe_find(&FD, P("cucina"), R("succo"));
    g.places[cucina].owned = true;
    farm_set_choice(&g, &FD, cucina, succo);
    farm_stock_take(&g.stock, R("bacche"), farm_stock_count(&g.stock, R("bacche")));
    farm_stock_add(&g.places[orto].deposit, R("bacche"), 1, 200);
    CHECK(eod_set_keep(&g, &FD, R("bacche"), 20) && eod_keep_index(&g, R("bacche")) == 0, "soglia delle Bacche");
    CHECK(eod_set_keep(&g, &FD, R("bacche"), 30) && g.eod.surplus_n == 1 && g.eod.surplus[0].keep == 30, "soglia cambiata");
    g.mons[0].energy = 10;
    farm_stock_add(&g.stock, R("torta"), 1, 2);
    eod_report pr, rr;
    copy_farm(&h, &g);
    CHECK(eod_preview(&g, &FD, &GD, g.last_seen, EOD_ALL, &pr) && same_state(&g, &h), "anteprima senza cambiare nulla");
    farm_free(&h);
    eod_run(&g, &FD, &GD, g.last_seen, EOD_ALL, &rr);
    CHECK(rr.collected >= 200 && rr.collected == pr.collected && rr.sold_units == pr.sold_units && rr.money == pr.money &&
              rr.queued == pr.queued && rr.fed == pr.fed,
          "anteprima uguale al giorno vero");
    CHECK(rr.queued == legacy_lab_queue(&g) && lab_queue_len(&g, cucina) == rr.queued, "%u ricette in coda", rr.queued);
    uint32_t need = 0;
    const fd_recipe *rc = &FD.recipes[succo];
    for (unsigned i = 0; i < rc->n_in; i++)
        if (rc->in[i].res == R("bacche")) need = rc->in[i].qty;
    uint32_t keep = 30 + stock_needed(&g, &FD, R("bacche"), g.last_seen, NULL) + need * (1 + rr.queued);
    CHECK(rr.sold_units > 0 && farm_stock_count(&g.stock, R("bacche")) == keep && rr.money > 0,
          "vendute le eccedenze (restano %u)", farm_stock_count(&g.stock, R("bacche")));
    CHECK(rr.fed >= 1 && g.mons[0].energy > 10 && farm_stock_count(&g.stock, R("torta")) < 2, "nutrito chi era stanco");
    eod_report r2;
    eod_run(&g, &FD, &GD, g.last_seen, EOD_SELL | EOD_QUEUE, &r2);
    CHECK(!r2.sold_units && !r2.queued, "la seconda volta non c'e' altro");
    eod_clear_keep(&g, R("bacche"));
    CHECK(!g.eod.surplus_n && eod_keep_index(&g, R("bacche")) < 0, "soglia tolta");
    // Pasto per tutti (Fine giornata e Magazzino): sotto il 50% fino all'80%, al massimo 4
    // cibi a testa, mai un cibo sgradito.
    {
        for (unsigned r = 0; r < FD.res_count; r++)
            if (FD.res[r].cat == RES_FOOD) farm_stock_take(&g.stock, (int)r, farm_stock_count(&g.stock, (int)r));
        for (unsigned i = 0; i < g.mon_count; i++) g.mons[i].energy = 60;
        int juice = R("succo");
        int mi = -1;
        for (unsigned i = 0; i < g.mon_count && mi < 0; i++)
            if (!farm_mon_is_egg(&g.mons[i]) && farm_disliked_flavor(&g.mons[i]) != FD.res[juice].flavor) mi = (int)i;
        CHECK(mi >= 0, "un Pokemon a cui il Succo non dispiace");
        if (mi >= 0) {
            g.mons[mi].energy = 0;
            farm_stock_add(&g.stock, juice, 1, 10);
            eod_report fr;
            memset(&fr, 0, sizeof(fr));
            unsigned fed = eod_feed(&g, &FD, &fr);
            uint32_t used = 10 - farm_stock_count(&g.stock, juice);
            CHECK(fed == 1 && fr.fed == 1 && used >= 1 && used <= EOD_FEED_MAX &&
                      (g.mons[mi].energy >= EOD_FEED_UPTO || used == EOD_FEED_MAX) && fr.food_n == 1 &&
                      fr.food[0].qty == used,
                  "nutrito fino all'80%% (%u Succhi, energia %.0f)", used, (double)g.mons[mi].energy);
            unsigned others = 0;
            for (unsigned i = 0; i < g.mon_count; i++) others += (int)i != mi && g.mons[i].energy != 60.0f;
            CHECK(!others, "chi e' sopra il 50%% non mangia");
            CHECK(eod_feed(&g, &FD, NULL) == 0, "la seconda volta nessuno");
        }
        int hi = -1;
        for (unsigned i = 0; i < g.mon_count && hi < 0; i++)
            if (!farm_mon_is_egg(&g.mons[i]) && farm_disliked_flavor(&g.mons[i]) != FLAVOR_NONE) hi = (int)i;
        if (hi >= 0) {
            int bad = -1;
            for (unsigned r = 0; r < FD.res_count && bad < 0; r++)
                if (FD.res[r].cat == RES_FOOD && FD.res[r].flavor == farm_disliked_flavor(&g.mons[hi])) bad = (int)r;
            for (unsigned r = 0; r < FD.res_count; r++)
                if (FD.res[r].cat == RES_FOOD) farm_stock_take(&g.stock, (int)r, farm_stock_count(&g.stock, (int)r));
            for (unsigned i = 0; i < g.mon_count; i++) g.mons[i].energy = 60;
            g.mons[hi].energy = 0;
            if (bad >= 0) farm_stock_add(&g.stock, bad, 1, 5);
            CHECK(bad < 0 || (eod_feed(&g, &FD, NULL) == 0 && g.mons[hi].energy == 0.0f), "il cibo sgradito non si da'");
        }
    }

    // Assegnazione automatica e potenziamenti: un materiale che manca vale x3, anche come
    // ingrediente; un laboratorio senza ingredienti vale 0.
    {
        int bosco = P("bosco"), miniera = P("miniera"), fucina = P("fucina");
        g.places[bosco].owned = g.places[miniera].owned = g.places[fucina].owned = true;
        g.places[orto].level = 2; // il prossimo potenziamento dell'Orto chiede Legna e Lingotti
        farm_set_choice(&g, &FD, bosco, R("legna"));
        farm_set_choice(&g, &FD, miniera, R("minerale"));
        int ling = fd_recipe_find(&FD, fucina, R("lingotto"));
        farm_set_choice(&g, &FD, fucina, ling);
        const int mats[] = {R("legna"), R("minerale"), R("lingotto")};
        for (unsigned k = 0; k < 3; k++) farm_stock_take(&g.stock, mats[k], farm_stock_count(&g.stock, mats[k]));
        g.places[fucina].batch = false;
        CHECK(autoassign_place_value(&g, &FD, fucina) == 0.0f, "Fucina senza ingredienti: vale 0");
        float wood_short = autoassign_place_value(&g, &FD, bosco);
        float ore_short = autoassign_place_value(&g, &FD, miniera);
        farm_stock_add(&g.stock, R("minerale"), 1, 3);
        farm_stock_add(&g.stock, R("legna"), 1, 1);
        const fd_recipe *lr = &FD.recipes[ling];
        float forge_short = autoassign_place_value(&g, &FD, fucina);
        float gross = (float)FD.res[R("lingotto")].price * (float)lr->qty / lr->hours;
        CHECK(fabsf(forge_short - gross * 3.0f) < 0.01f, "Lingotti che mancano: valore pieno x3 (%.1f)", (double)forge_short);
        CHECK(fabsf(wood_short - (float)FD.res[R("legna")].price * 3.0f) < 0.01f, "Legna che manca: x3");
        CHECK(fabsf(ore_short - (float)FD.res[R("minerale")].price * 3.0f) < 0.01f, "Minerale per i Lingotti: x3");
        for (unsigned k = 0; k < 3; k++) farm_stock_add(&g.stock, mats[k], 1, 100000);
        CHECK(autoassign_place_value(&g, &FD, bosco) == (float)FD.res[R("legna")].price &&
                  autoassign_place_value(&g, &FD, miniera) == (float)FD.res[R("minerale")].price &&
                  autoassign_place_value(&g, &FD, fucina) < forge_short,
              "con il magazzino pieno tornano i valori normali");
    }

    CHECK(!eod_set_keep(&g, &FD, R("amuleto"), 0) || market_sells(&FD, R("amuleto")), "solo risorse che si vendono");
    farm_free(&g);

    // Minigiochi.
    copy_farm(&g, &f);
    int pascolo = P("pascolo");
    g.places[pascolo].owned = true;
    int cow = add_plain(&g, "Miltank", 10, 777);
    farm_assign(&g, &FD, (unsigned)cow, pascolo, 0);
    uint8_t fr0 = g.mons[cow].friendship;
    uint32_t milk0 = farm_stock_count(&g.stock, R("latte"));
    mg_reward mr;
    CHECK(minigame_play(&g, &FD, MG_MILK, -1, 1.0f, g.last_seen, &mr) == MG_OK && mr.qty[0] == 10 &&
              farm_stock_count(&g.stock, R("latte")) == milk0 + 10 && g.mons[cow].friendship == fr0 + 2,
          "mungitura");
    CHECK(minigame_play(&g, &FD, MG_MILK, -1, 1.0f, g.last_seen, &mr) == MG_ERR_PLAYED, "una volta al giorno");
    CHECK(minigame_can_play(&g, &FD, MG_MILK, -1, g.last_seen + 1440) == MG_OK, "domani si rigioca");
    e = events_get(&g, 0);
    CHECK(e && e->kind == EV_MINIGAME && e->param == MG_MILK && e->qty == 10, "evento del minigioco");
    CHECK(minigame_can_play(&g, &FD, MG_SHEAR, -1, g.last_seen) == MG_ERR_PLACE, "tosatura dal livello 3");
    g.places[pascolo].level = 3;
    CHECK(minigame_play(&g, &FD, MG_SHEAR, -1, 0.5f, g.last_seen, &mr) == MG_OK && mr.qty[0] == 4, "tosatura a meta'");
    CHECK(minigame_can_play(&g, &FD, MG_FISH, -1, g.last_seen) == MG_ERR_PLACE, "il Lago non c'e'");
    g.places[P("lago")].owned = true;
    CHECK(minigame_play(&g, &FD, MG_FISH, -1, 0.9f, g.last_seen, &mr) == MG_OK && mr.res[1] == R("perle") &&
              mr.qty[1] == 1 && mr.qty[0] == 9,
          "pesca con la perla");
    // Frutteto: il 20% della resa di ieri.
    int fru = P("frutteto");
    g.places[fru].owned = true;
    farm_day *yd = (farm_day *)stats_day_get(&g, g.last_seen, 1);
    CHECK(yd != NULL, "statistiche di ieri");
    if (yd) yd->produced[R("ghicocche")] = 50;
    CHECK(minigame_play(&g, &FD, MG_SHAKE, -1, 1.0f, g.last_seen, &mr) == MG_OK && mr.qty[0] == 10, "scuoti %u",
          mr.qty[0]);
    // Incendio: ripara un laboratorio.
    g.places[cucina].owned = true;
    CHECK(minigame_can_play(&g, &FD, MG_FIRE, cucina, g.last_seen) == MG_ERR_PLACE, "niente da spegnere");
    g.places[cucina].broken = true;
    CHECK(minigame_play(&g, &FD, MG_FIRE, cucina, 0.2f, g.last_seen, &mr) == MG_OK && !mr.repaired &&
              g.places[cucina].broken,
          "incendio non spento");
    g.minigame_day[MG_FIRE] = 0;
    CHECK(minigame_play(&g, &FD, MG_FIRE, cucina, 0.7f, g.last_seen, &mr) == MG_OK && mr.repaired &&
              !g.places[cucina].broken,
          "laboratorio riparato");
    farm_free(&g);

    // Notifiche.
    copy_farm(&g, &f);
    notify_item ni[NOTIFY_MAX];
    copy_farm(&h, &g);
    n = notify_plan(&g, &FD, &GD, g.last_seen, ni, NOTIFY_MAX);
    CHECK(same_state(&g, &h), "le notifiche non cambiano la partita");
    farm_free(&h);
    ok = true;
    for (unsigned k = 0; k < n; k++) {
        ok &= ni[k].t >= g.last_seen && (k == 0 || ni[k - 1].t <= ni[k].t);
        if (ni[k].kind == NOTIFY_DEPOSIT_FULL) ok &= ni[k].t <= g.last_seen + NOTIFY_HOURS * 60;
    }
    CHECK(ok, "%u notifiche in ordine", n);
    farm_stock_add(&g.places[orto].deposit, R("bacche"), 1, farm_capacity(&g, &FD, orto));
    n = notify_plan(&g, &FD, &GD, g.last_seen, ni, NOTIFY_MAX);
    CHECK(n >= 1 && ni[0].kind == NOTIFY_DEPOSIT_FULL && ni[0].place == orto && ni[0].t == g.last_seen,
          "deposito gia' pieno");
    g.reputation = 0;
    CHECK(notify_special_client(&g, &FD, g.last_seen) < 0, "cliente speciale con reputazione bassa");
    g.reputation = 10;
    g.legend_month = 0;
    int64_t sc = notify_special_client(&g, &FD, g.last_seen);
    sim_date sd;
    sim_date_from_minutes(sc, &sd);
    sim_date now_d;
    sim_date_from_minutes(g.last_seen, &now_d);
    CHECK(sc > g.last_seen && sd.hour == 9 && sd.minute == 0, "cliente speciale alle 9");
    // La simulazione lo porta davvero quel giorno.
    sim_advance(&g, &FD, &GD, sc, NULL);
    CHECK(g.legend_month == sd.year * 12 + sd.month - 1, "arrivato come previsto");
    g.legend_month = now_d.year * 12 + now_d.month - 1;
    sc = notify_special_client(&g, &FD, g.last_seen);
    sim_date_from_minutes(sc, &sd);
    CHECK(sd.month != now_d.month || sd.year != now_d.year, "gia' passato: il mese dopo");
    farm_free(&g);

    // Salvataggio delle comodita'.
    copy_farm(&g, &f);
    farm_lock_slot(&g, orto, 1, true);
    eod_set_keep(&g, &FD, R("legna"), 7);
    g.eod.steps = EOD_COLLECT | EOD_FEED;
    vacation_start(&g, 4);
    g.minigame_day[MG_FISH] = 12345;
    copy_farm(&h, &g);
    CHECK(same_state(&g, &h) && h.places[orto].locked == g.places[orto].locked && h.eod.steps == (EOD_COLLECT | EOD_FEED) &&
              h.eod.surplus_n == 1 && h.eod.surplus[0].res == R("legna") && h.eod.surplus[0].keep == 7 &&
              h.vacation.until == g.vacation.until && h.events.n == g.events.n &&
              events_get(&h, 0)->t == events_get(&g, 0)->t && h.minigame_day[MG_FISH] == 12345,
          "comodita' salvate");
    farm_free(&h);
    farm_free(&g);
    farm_free(&f);
}

// --- Fase 11, blocco 4: stato e tempi dei luoghi ---------------------------------------------

// Minuti veri fino a quando il deposito del luogo supera `above` unita' (o -1 oltre `limit`).
static int32_t real_minutes(const farm *src, int place, uint32_t above, int32_t limit) {
    farm c;
    copy_farm(&c, src);
    int32_t got = -1;
    for (int32_t k = 1; k <= limit; k++) {
        sim_advance(&c, &FD, &GD, src->last_seen + k, NULL);
        if (farm_stock_total(&c.places[place].deposit) > above) {
            got = k;
            break;
        }
    }
    farm_free(&c);
    return got;
}

// Tolleranza: 10% del tempo o 5 minuti.
static bool close_to(int32_t want, int32_t got) {
    if (want < 0 || got < 0) return want == got;
    int32_t d = want > got ? want - got : got - want, tol = got / 10 > 5 ? got / 10 : 5;
    return d <= tol;
}

static void check_times(const char *what, farm *f, int place, uint32_t full_from) {
    place_info pi;
    place_info_get(f, &FD, &GD, place, f->last_seen, &pi);
    CHECK(pi.state == PST_WORKING, "%s: stato %d", what, (int)pi.state);
    uint32_t stored = farm_stock_total(&f->places[place].deposit);
    int32_t next = real_minutes(f, place, stored, PLACE_INFO_HORIZON);
    printf("  %s: %.2f/h, prossimo fra %d min (vero %d)", what, pi.rate, pi.next_min, next);
    CHECK(close_to(pi.next_min, next), "%s: prossimo %d, vero %d", what, pi.next_min, next);
    if (full_from) {
        int32_t full = real_minutes(f, place, pi.cap - 1, PLACE_INFO_HORIZON);
        printf(", pieno fra %d min (vero %d)", pi.full_min, full);
        CHECK(close_to(pi.full_min, full), "%s: pieno %d, vero %d", what, pi.full_min, full);
    }
    printf("\n");
}

static void test_place_info(void) {
    printf("stato e tempi dei luoghi\n");
    farm f, g;
    rich_farm(&f, T0);
    int mine = P("miniera"), wood = P("bosco"), kitchen = P("cucina");
    // La previsione non cambia la partita.
    copy_farm(&g, &f);
    place_info pi;
    for (unsigned p = 0; p < f.place_count; p++) place_info_get(&f, &FD, &GD, (int)p, f.last_seen, &pi);
    CHECK(same_state(&f, &g), "place_info_get ha cambiato la partita");
    farm_free(&g);

    // Campi: prossima unita' e deposito pieno (riempito quasi tutto, per non aspettare giorni).
    uint32_t cap = farm_capacity(&f, &FD, mine);
    farm_stock_add(&f.places[mine].deposit, R("minerale"), 1, cap - 12);
    check_times("Miniera", &f, mine, 1);
    check_times("Bosco", &f, wood, 0);
    // Laboratorio: fine della partita.
    check_times("Cucina", &f, kitchen, 0);
    // Con poca energia i lavoratori rendono meno, e la previsione lo sa.
    for (unsigned i = 0; i < f.mon_count; i++)
        if (f.mons[i].place == mine) f.mons[i].energy = 55;
    check_times("Miniera stanca", &f, mine, 1);
    // Dopo qualche ora (sera, altra resa) i tempi tornano ancora.
    sim_advance(&f, &FD, &GD, T0 + 11 * 60, NULL);
    farm_collect_all(&f);
    farm_stock_add(&f.places[mine].deposit, R("minerale"), 1, cap - 8);
    check_times("Miniera di sera", &f, mine, 1);

    // Stati.
    place_info_get(&f, &FD, &GD, P("dormitorio"), f.last_seen, &pi);
    CHECK(pi.state == PST_SERVICE, "Dormitorio: stato %d", (int)pi.state);
    place_info_get(&f, &FD, &GD, P("lago"), f.last_seen, &pi);
    CHECK(pi.state == PST_NOT_OWNED, "Lago non comprato: stato %d", (int)pi.state);
    f.places[P("lago")].owned = true;
    place_info_get(&f, &FD, &GD, P("lago"), f.last_seen, &pi);
    CHECK(pi.state == PST_NO_WORKERS && pi.next_min < 0, "Lago senza lavoratori: stato %d", (int)pi.state);
    farm_stock_add(&f.places[mine].deposit, R("minerale"), 1, cap);
    place_info_get(&f, &FD, &GD, mine, f.last_seen, &pi);
    CHECK(pi.state == PST_FULL && place_info_stopped(&pi) && pi.next_min < 0, "Miniera piena: stato %d",
          (int)pi.state);
    // Cucina senza Bacche: ferma, e dice dove sono.
    farm_collect_all(&f);
    farm_place *kp = &f.places[kitchen];
    if (kp->batch) { // finisce la partita in corso
        kp->batch = false;
        kp->progress = 0;
    }
    uint32_t berries = farm_stock_count(&f.stock, R("bacche"));
    farm_stock_take(&f.stock, R("bacche"), berries);
    f.places[P("orto")].owned = true;
    farm_stock_add(&f.places[P("orto")].deposit, R("bacche"), 1, 7);
    place_info_get(&f, &FD, &GD, kitchen, f.last_seen, &pi);
    CHECK(pi.state == PST_NO_INPUT && pi.res_missing == R("bacche") && pi.missing_from == P("orto") &&
              pi.missing_there == 7,
          "Cucina senza ingredienti: stato %d, manca %d da %d (%u)", (int)pi.state, pi.res_missing, pi.missing_from,
          pi.missing_there);
    farm_stock_add(&f.stock, R("bacche"), 1, 50);
    kp->broken = true;
    place_info_get(&f, &FD, &GD, kitchen, f.last_seen, &pi);
    CHECK(pi.state == PST_BROKEN && place_info_stopped(&pi), "Cucina guasta: stato %d", (int)pi.state);
    kp->broken = false;
    kp->choice = -1;
    place_info_get(&f, &FD, &GD, kitchen, f.last_seen, &pi);
    CHECK(pi.state == PST_NO_CHOICE && !place_info_stopped(&pi), "Cucina senza ricetta: stato %d", (int)pi.state);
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
    // Gli imprevisti cambiano ₽ e depositi a caso: spenti, tranne nei loro test.
    INC_CHANCE = FD.cfg.inc_chance;
    FD.cfg.inc_chance = 0;
    GOAL_COUNT = FD.goal_count;
    FD.goal_count = 0;
    GUIDE_COUNT = FD.guide_count;
    FD.guide_count = 0;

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
    test_auras();
    test_explore();
    test_rescue();
    test_loans();
    test_gifts_and_file();
    test_bank();
    test_quality();
    test_market();
    test_exchange();
    test_reputation();
    test_orders();
    test_hearts();
    test_fair_and_legend();
    test_contract();
    test_mail_and_file();
    test_gazette();
    test_auction();
    test_vendor();
    test_barter();
    test_contest();
    test_week_file();
    test_town_levels_and_works();
    test_town_market_and_visits();
    test_town_tickets();
    test_build();
    test_consumables();
    test_rare();
    test_greenhouse();
    test_services_rest();
    test_services_trade();
    test_secrets();
    test_lab_queue();
    test_decor();
    test_incidents();
    test_diary();
    test_guide();
    test_festivals();
    test_legacy();
    test_story();
    test_comfort();
    test_place_info();
    if (BST_ROM) {
        FD.rom = &FROM;
        test_gifts_and_file(); // con la ROM: anche l'uovo accolto
        test_farmrom();
        test_breeding();
        test_fossils();
        test_items();
        test_records();
        test_vendor(); // con la ROM: anche le uova
        test_town_tiers();
        FD.rom = NULL;
        farmrom_free(&FROM);
        gbarom_close(&ROM);
    } else {
        printf("pensione, fossili e oggetti: saltati (serve FARMTEST_ROM)\n");
    }
    free(BST);

    printf("%s: %d controlli, %d falliti\n", g_fail ? "FALLITO" : "OK", g_checks, g_fail);
    farmdata_free(&FD);
    gamedata_free(&GD);
    return g_fail ? 1 : 0;
}
