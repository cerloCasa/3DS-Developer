// farmsim.c - simulatore di partite con un giocatore automatico (fase 9, blocchi 1 e 3).
//
// Gioca una partita nuova per N giorni con il nucleo vero della fattoria, come farebbe
// una persona che apre l'app qualche volta al giorno. A ogni visita:
//   ritira i premi della posta, ripara i laboratori guasti, raccoglie, da' da mangiare a
//   tutti gli stanchi (come "Dai a tutti gli stanchi" del Magazzino), consegna ordini e
//   contratto, compra migliorie, luoghi e potenziamenti, assume all'Agenzia, sceglie
//   risorse e ricette (prima i materiali dei 3 potenziamenti piu' economici e il cibo),
//   riassegna i Pokemon e manda fino a 3 lavoratori nei laboratori dei materiali che
//   mancano; una volta alla settimana rivede tutte le assegnazioni; all'ultima visita fa
//   la Fine giornata.
// Non gioca i minigiochi, non usa la banca, non dona alle opere e non compra decorazioni.
// L'obiettivo si misura sulla mediana di 28 giorni dell'incasso.
//
// Uso (da tests/):  ./farmsim [opzioni]   (serie di 9 partite: farmsim_serie.sh)
//   -p calmo|normale|assiduo   visite al giorno: 1 (20:00), 3 (8, 13, 20), 6 (7..22)
//   -d giorni                  durata (120)
//   -s AAAA-MM-GG              primo giorno (2027-03-01)
//   -o file.csv                una riga per giorno (default: farmsim_<profilo>.csv)
//   -f file.pkf                salva la partita finale (per il visualizzatore)
//   -t ora                     la partita salvata si ferma a quell'ora del giorno dopo, con le visite di prima
//   -q                         solo il riepilogo
// Con FARMTEST_ROM i BST dell'Agenzia vengono dalla ROM, se no sono sintetici.
// Per i confronti: FARMSIM_NOFOOD=1 (niente cibo), FARMSIM_NOSTAFF=1 (solo assegnazione
// automatica), FARMSIM_NORESHUFFLE=1 (nessuna revisione settimanale).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "autoassign.h"
#include "build.h"
#include "diary.h"
#include "endday.h"
#include "farm.h"
#include "farmdata.h"
#include "farmrom.h"
#include "gamedata.h"
#include "gbarom.h"
#include "guide.h"
#include "incident.h"
#include "legacy.h"
#include "mail.h"
#include "market.h"
#include "orders.h"
#include "roster.h"
#include "sim.h"
#include "stats.h"
#include "story.h"
#include "town.h"

#define RESERVE 300     // ₽ che il giocatore tiene sempre da parte
#define MAX_VISITS 6

typedef struct {
    const char *name;
    unsigned n;
    int hours[MAX_VISITS];
} profile;

static const profile PROFILES[] = {
    {"calmo", 1, {20}},
    {"normale", 3, {8, 13, 20}},
    {"assiduo", 6, {7, 10, 13, 16, 19, 22}},
};

static gamedata GD;
static farmdata FD;
static roster_pool POOL;
static bool POOL_OK;
static gbarom ROM;
static farmrom FROM;
static bool HAS_ROM;

// Contatori delle azioni del giocatore (per il riepilogo).
static struct {
    unsigned bought, upgrades, hired, perks, orders, contracts, repairs, claimed;
    uint64_t order_money;
} ACT;

// --- Avvio --------------------------------------------------------------------------------

static void load_pool(void) {
    unsigned n = GD.species_count;
    uint16_t *bst = calloc(n, sizeof(uint16_t));
    const char *path = getenv("FARMTEST_ROM");
    if (path && gbarom_open(&ROM, path)) {
        for (unsigned id = 1; id < n; id++) {
            gbarom_breeding b;
            if (!gbarom_species_breeding(&ROM, id, &b)) continue;
            unsigned sum = 0;
            for (int k = 0; k < 6; k++) sum += b.base[k];
            bst[id] = (uint16_t)sum;
        }
        HAS_ROM = farmrom_load(&FROM, &ROM, &GD);
        if (HAS_ROM) FD.rom = &FROM;
    } else {
        for (unsigned id = 1; id < n; id++) bst[id] = (uint16_t)(200 + (id * 37u) % 500);
    }
    POOL_OK = roster_pool_build(&POOL, &GD, &FD, bst, n); // la tabella resta viva fino alla fine
}

// Materiali che servono ai prossimi potenziamenti dei luoghi posseduti (indice = risorsa).
static uint32_t NEED[512];

// --- Scelte ---------------------------------------------------------------------------------

// Campo: la risorsa che vale di piu' (prezzo x domanda, cosi' non si inonda il mercato).
static float field_score(const farm *f, int res) {
    const fd_res *r = &FD.res[res];
    float demand = r->demand > 40 ? 40 : r->demand;
    float s = (float)r->price * (10 + demand);
    // Materiale che manca a un potenziamento: prima quello.
    if (res < 512 && NEED[res] > farm_stock_count(&f->stock, res)) s *= 20;
    return s;
}

// Laboratorio: guadagno all'ora di una ricetta, se ci sono gli ingredienti per una partita.
static float recipe_score(const farm *f, int c) {
    const fd_recipe *rc = &FD.recipes[c];
    float in = 0;
    for (unsigned k = 0; k < rc->n_in; k++) {
        if (farm_stock_count(&f->stock, rc->in[k].res) < rc->in[k].qty) return -1;
        in += (float)FD.res[rc->in[k].res].price * rc->in[k].qty;
    }
    float out = (float)FD.res[rc->product].price * rc->qty;
    float s = (out - in) / (rc->hours > 0.1f ? rc->hours : 0.1f);
    if (rc->product < 512 && NEED[rc->product] > farm_stock_count(&f->stock, rc->product)) s = (s > 1 ? s : 1) * 20;
    return s;
}

static bool has_ingredients(const farm *f, int c) {
    const fd_recipe *rc = &FD.recipes[c];
    for (unsigned k = 0; k < rc->n_in; k++)
        if (farm_stock_count(&f->stock, rc->in[k].res) < rc->in[k].qty) return false;
    return true;
}

static void choose(farm *f) {
    for (unsigned p = 0; p < f->place_count; p++) {
        if (!f->places[p].owned) continue;
        const fd_place *d = &FD.places[p];
        if (d->kind == PLACE_SERVICE) continue;
        bool field = d->kind == PLACE_FIELD;
        unsigned total = field ? FD.res_count : FD.recipe_count;
        int best = -1;
        float best_s = 0;
        // Prima i materiali che mancano ai potenziamenti (anche senza ingredienti: arriveranno).
        // Nei laboratori conta prima una ricetta che puo' partire subito: se no un materiale
        // senza ingredienti blocca per sempre quelli che si potrebbero fare (attrezzi).
        uint32_t best_short = 0;
        bool best_ready = false;
        for (unsigned c = 0; c < total; c++) {
            if (!farm_choice_ok(f, &FD, (int)p, (int)c)) continue;
            int out = field ? (int)c : FD.recipes[c].product;
            if (out < 0 || out >= 512) continue;
            uint32_t have = farm_stock_count(&f->stock, out);
            if (NEED[out] <= have) continue;
            bool ready = field || has_ingredients(f, (int)c);
            if (ready < best_ready || (ready == best_ready && NEED[out] - have <= best_short)) continue;
            best_short = NEED[out] - have, best = (int)c, best_ready = ready;
        }
        if (best >= 0) {
            if (best != f->places[p].choice) farm_set_choice(f, &FD, (int)p, best);
            continue;
        }
        for (unsigned c = 0; c < total; c++) {
            if (!farm_choice_ok(f, &FD, (int)p, (int)c)) continue;
            float s = field ? field_score(f, (int)c) : recipe_score(f, (int)c);
            if (s > best_s) best_s = s, best = (int)c;
        }
        if (best >= 0 && best != f->places[p].choice) farm_set_choice(f, &FD, (int)p, best);
    }
}

// --- Spese ----------------------------------------------------------------------------------

static void repair(farm *f) {
    int tools = fd_res_find(&FD, "attrezzi");
    for (unsigned p = 0; p < f->place_count; p++) {
        if (!f->places[p].owned || !f->places[p].broken) continue;
        if (incident_repair(f, &FD, (int)p) == REPAIR_NO_STOCK && tools >= 0) {
            unsigned need = incident_repair_cost(f, (int)p);
            uint32_t have = farm_stock_count(&f->stock, tools);
            uint64_t cost;
            if (need > have && (int64_t)(market_buy_price(&FD, tools) * (need - have)) + RESERVE <= f->money)
                market_buy(f, &FD, tools, need - have, &cost);
            if (incident_repair(f, &FD, (int)p) != REPAIR_OK) continue;
        }
        ACT.repairs++;
    }
}

static bool spend_once(farm *f) {
    // Migliorie: tutte quelle disponibili.
    for (unsigned k = 0; k < FD.perk_count; k++)
        if (perk_can_buy(f, &FD, k) == PERK_OK && perk_buy(f, &FD, k) == PERK_OK) {
            ACT.perks++;
            return true;
        }
    // Il luogo o il potenziamento piu' economico fra quelli possibili.
    int best = -1;
    bool upgrade = false;
    uint32_t best_price = UINT32_MAX;
    for (unsigned p = 0; p < f->place_count; p++) {
        uint32_t price;
        bool up = f->places[p].owned;
        if (up) {
            if (build_can_upgrade(f, &FD, (int)p) != BUILD_OK) continue;
            price = build_upgrade_price(&FD, (int)p, f->places[p].level + 1u);
        } else {
            price = story_place_price(f, &FD, (int)p);
            if (!price) continue;
        }
        if (price < best_price && (int64_t)price + RESERVE <= f->money) best_price = price, best = (int)p, upgrade = up;
    }
    if (best < 0) return false;
    if (upgrade) {
        if (build_upgrade(f, &FD, best) != BUILD_OK) return false;
        ACT.upgrades++;
    } else {
        if (build_buy(f, &FD, best) != BUILD_OK) return false;
        ACT.bought++;
    }
    return true;
}

static unsigned free_slots(const farm *f) {
    unsigned slots = 0;
    for (unsigned p = 0; p < f->place_count; p++) {
        if (!f->places[p].owned) continue;
        if (FD.places[p].kind == PLACE_SERVICE && farm_service_of(&FD, (int)p) == SERVICE_NONE) continue;
        slots += farm_place_slots(f, &FD, (int)p);
    }
    unsigned busy = 0;
    for (unsigned i = 0; i < f->mon_count; i++)
        if (f->mons[i].place >= 0) busy++;
    unsigned idle = 0;
    for (unsigned i = 0; i < f->mon_count; i++)
        if (f->mons[i].place < 0 && !farm_mon_is_egg(&f->mons[i]) && !farm_mon_is_away(&f->mons[i])) idle++;
    return slots > busy + idle ? slots - busy - idle : 0;
}

static void hire(farm *f) {
    if (!POOL_OK) return;
    roster_refresh(f, &FD, &POOL);
    for (unsigned k = 0; k < f->offer_count; k++) {
        const farm_offer *o = &f->offers[k];
        if (o->taken || free_slots(f) == 0 || farm_beds_used(f) >= farm_beds(f, &FD)) continue;
        if ((int64_t)o->price * 2 + RESERVE > f->money) continue; // assume solo se se lo puo' permettere bene
        int mon;
        if (roster_hire(f, &FD, &GD, k, &mon) == HIRE_OK) ACT.hired++;
    }
}

static void orders(farm *f, int64_t now) {
    for (unsigned s = 0; s < FARM_ORDER_SLOTS; s++) {
        orders_result r;
        if (orders_deliver(f, &FD, s, now, &r) == ORD_OK) {
            ACT.orders++;
            ACT.order_money += r.money;
        }
    }
    orders_contract_accept(f, now);
    uint32_t paid = 0;
    if (orders_contract_deliver(f, &FD, now, &paid) == CONTRACT_OK) ACT.contracts++;
}

static void claim_mail(farm *f) {
    for (unsigned k = 0; k < f->mail_count; k++) {
        if (!mail_has_prize(&f->mail[k])) continue;
        int mon;
        if (mail_claim(f, &FD, &GD, k, &mon) == MAIL_CLAIM_OK) ACT.claimed++;
    }
}


// Il giocatore mette da parte i materiali solo per i prossimi potenziamenti (i piu'
// economici): il resto lo vende, se no all'inizio terrebbe tutto e resterebbe senza ₽.
#define NEXT_UPGRADES 3
static void upgrade_needs(const farm *f) {
    memset(NEED, 0, sizeof(NEED));
    int pick[NEXT_UPGRADES];
    uint32_t price[NEXT_UPGRADES];
    unsigned n = 0;
    for (unsigned p = 0; p < f->place_count; p++) {
        if (!f->places[p].owned || f->places[p].level >= 5) continue;
        if (!build_upgrade_needs(&FD, (int)p, f->places[p].level + 1u)) continue;
        uint32_t pr = build_upgrade_price(&FD, (int)p, f->places[p].level + 1u);
        unsigned at = n < NEXT_UPGRADES ? n++ : NEXT_UPGRADES;
        while (at > 0 && price[at - 1] > pr) {
            if (at < NEXT_UPGRADES) pick[at] = pick[at - 1], price[at] = price[at - 1];
            at--;
        }
        if (at < NEXT_UPGRADES) pick[at] = (int)p, price[at] = pr;
    }
    for (unsigned j = 0; j < n; j++) {
        const fd_upgrade *u = build_upgrade_needs(&FD, pick[j], f->places[pick[j]].level + 1u);
        for (unsigned k = 0; k < u->n; k++)
            if (u->res[k] >= 0 && u->res[k] < 512) NEED[u->res[k]] += u->qty[k];
    }
    // Per i prodotti che mancano servono anche i loro ingredienti (una ricetta per prodotto).
    for (unsigned c = 0; c < FD.recipe_count; c++) {
        const fd_recipe *rc = &FD.recipes[c];
        if (rc->product < 0 || rc->product >= 512 || rc->secret >= 0) continue;
        uint32_t need = NEED[rc->product], have = farm_stock_count(&f->stock, rc->product);
        if (need <= have || !f->places[rc->place].owned) continue;
        unsigned batches = (need - have + rc->qty - 1) / (rc->qty ? rc->qty : 1);
        for (unsigned k = 0; k < rc->n_in; k++)
            if (rc->in[k].res >= 0 && rc->in[k].res < 512 && NEED[rc->in[k].res] < batches * rc->in[k].qty)
                NEED[rc->in[k].res] = batches * rc->in[k].qty;
    }
}

// Cibo: il giocatore tiene una scorta per qualche pasto a testa e la fa produrre al
// laboratorio (il cibo piu' economico fra quelli che puo' cucinare).
#define FOOD_PER_WORKER 3
static int FOOD = -1;   // cibo da produrre (-1 = nessun laboratorio adatto)
static uint32_t FOOD_STOCK;

static unsigned workers(const farm *f) {
    unsigned n = 0;
    for (unsigned i = 0; i < f->mon_count; i++) n += f->mons[i].place >= 0;
    return n;
}

static void food_needs(const farm *f) {
    FOOD = -1;
    FOOD_STOCK = 0;
    if (getenv("FARMSIM_NOFOOD")) return; // per confronto: il giocatore che non pensa al cibo
    for (unsigned c = 0; c < FD.recipe_count; c++) {
        const fd_recipe *rc = &FD.recipes[c];
        if (rc->secret >= 0 || rc->product < 0 || FD.res[rc->product].cat != RES_FOOD) continue;
        if (!f->places[rc->place].owned || f->places[rc->place].level < rc->level) continue;
        if (FOOD < 0 || FD.res[rc->product].price < FD.res[FOOD].price) FOOD = rc->product;
    }
    if (FOOD < 0 || FOOD >= 512) return;
    FOOD_STOCK = workers(f) * FOOD_PER_WORKER;
    if (NEED[FOOD] < FOOD_STOCK) NEED[FOOD] = FOOD_STOCK;
    for (unsigned c = 0; c < FD.recipe_count; c++) {
        const fd_recipe *rc = &FD.recipes[c];
        if (rc->product != FOOD || rc->secret >= 0) continue;
        for (unsigned k = 0; k < rc->n_in; k++)
            if (rc->in[k].res >= 0 && rc->in[k].res < 512) NEED[rc->in[k].res] += FOOD_STOCK * rc->in[k].qty / 2;
        break;
    }
}

// A ogni visita "Dai a tutti gli stanchi" dal Magazzino (lo stesso passo della Fine giornata).
static unsigned FED;
static void feed(farm *f) {
    eod_report r;
    memset(&r, 0, sizeof(r));
    eod_feed(f, &FD, &r);
    for (unsigned k = 0; k < r.food_n; k++) FED += r.food[k].qty;
}

// Un laboratorio che fa un materiale mancante, con la ricetta scelta, deve avere almeno un
// lavoratore: si sposta quello del campo piu' affollato (come farebbe un giocatore).
static void staff_needed(farm *f) {
    if (getenv("FARMSIM_NOSTAFF")) return; // per confronto: solo l'assegnazione automatica
    for (unsigned p = 0; p < f->place_count; p++) {
        if (!f->places[p].owned || FD.places[p].kind == PLACE_SERVICE || f->places[p].broken) continue;
        int c = f->places[p].choice;
        if (c < 0) continue;
        int prod = FD.places[p].kind == PLACE_FIELD ? c : FD.recipes[c].product;
        if (prod < 0 || prod >= 512 || NEED[prod] <= farm_stock_count(&f->stock, prod)) continue;
        // Uno basta per poco; per una mancanza grande se ne mettono fino a 3.
        unsigned want = NEED[prod] - farm_stock_count(&f->stock, prod) > 20 ? 3 : 1;
        unsigned slots = farm_place_slots(f, &FD, (int)p);
        if (want > slots) want = slots;
        if (farm_place_workers(f, (int)p) >= want) continue;
        int free_slot = -1;
        for (unsigned k = 0; k < slots && free_slot < 0; k++)
            if (farm_slot_mon(f, (int)p, k) < 0 && !farm_slot_locked(f, (int)p, k)) free_slot = (int)k;
        if (free_slot < 0) continue;
        int from = -1;
        unsigned most = 1;
        for (unsigned q = 0; q < f->place_count; q++) {
            if (FD.places[q].kind == PLACE_SERVICE || q == p) continue;
            unsigned w = farm_place_workers(f, (int)q);
            if (w > most) most = w, from = (int)q;
        }
        if (from < 0) continue;
        for (unsigned i = 0; i < f->mon_count; i++) {
            if (f->mons[i].place != from || f->mons[i].slot == FARM_GUARD_SLOT) continue;
            unsigned old_slot = f->mons[i].slot;
            farm_unassign(f, i);
            if (farm_assign(f, &FD, i, (int)p, (unsigned)free_slot) != ASSIGN_OK) farm_assign(f, &FD, i, from, old_slot);
            break;
        }
    }
}

// Soglie della Fine giornata: si tengono i materiali dei prossimi potenziamenti e 15
// unita' degli ingredienti delle ricette; il resto (e i prodotti finiti) si vende.
static bool is_ingredient(int res) {
    for (unsigned c = 0; c < FD.recipe_count; c++)
        for (unsigned k = 0; k < FD.recipes[c].n_in; k++)
            if (FD.recipes[c].in[k].res == res) return true;
    return false;
}

static void thresholds(farm *f) {
    for (unsigned r = 0; r < FD.res_count; r++) {
        if (!market_sells(&FD, (int)r)) continue;
        uint32_t keep = (is_ingredient((int)r) ? 15 : 0) + (r < 512 ? NEED[r] : 0);
        if (FD.res[r].cat == RES_FOOD) keep = (int)r == FOOD ? FOOD_STOCK : 0;
        int k = eod_keep_index(f, (int)r);
        if (k >= 0 ? f->eod.surplus[k].keep != keep : farm_stock_count(&f->stock, (int)r) > 0)
            eod_set_keep(f, &FD, (int)r, keep);
    }
}

// Una volta alla settimana il giocatore rivede le assegnazioni: libera tutti (tranne guardie
// e preferiti) e lascia che l'assegnazione automatica li rimetta dove servono adesso.
static void reshuffle(farm *f) {
    if (getenv("FARMSIM_NORESHUFFLE")) return;
    for (unsigned i = 0; i < f->mon_count; i++) {
        farm_mon *m = &f->mons[i];
        if (m->place < 0 || m->slot == FARM_GUARD_SLOT || (m->flags & FARM_MON_FAVORITE)) continue;
        if (FD.places[m->place].kind == PLACE_SERVICE) continue;
        farm_unassign(f, i);
    }
}

static void visit(farm *f, int64_t now, bool first, bool weekly, bool last) {
    upgrade_needs(f);
    food_needs(f);
    claim_mail(f);
    repair(f);
    farm_collect_all(f);
    if (!getenv("FARMSIM_NOFOOD")) feed(f);
    orders(f, now);
    for (int k = 0; k < 8 && spend_once(f); k++) {
    }
    hire(f);
    choose(f);
    if (first && weekly) reshuffle(f);
    autoassign_move moves[64];
    unsigned n = autoassign_plan(f, &FD, &GD, now, moves, 64, NULL);
    autoassign_apply(f, &FD, moves, n);
    staff_needed(f);
    guide_check(f, &FD, now);
    diary_check(f, &FD, now);
    if (last) {
        thresholds(f);
        eod_report r;
        eod_run(f, &FD, &GD, now, f->eod.steps, &r);
        if (getenv("FARMSIM_DEBUG"))
            printf("  eod: raccolte %u, vendute %u (%llu P), code %u, nutriti %u, magazzino %u\n", r.collected,
                   r.sold_units, (unsigned long long)r.money, r.queued, r.fed, farm_stock_total(&f->stock));
    }
}

// --- Misure ---------------------------------------------------------------------------------

typedef struct {
    int day;
    int64_t money;
    uint64_t income[INCOME_COUNT], total;
    unsigned owned, levels, mons, workers, reputation, town, perks;
    float energy;   // energia media dei lavoratori a mezzanotte
} day_row;

static void measure(const farm *f, int64_t t, int day, day_row *row) {
    memset(row, 0, sizeof(*row));
    row->day = day;
    row->money = f->money;
    const farm_day *d = stats_day_get(f, t, 1); // ieri, il giorno appena finito
    for (int k = 0; k < INCOME_COUNT; k++) {
        row->income[k] = d ? d->income[k] : 0;
        row->total += row->income[k];
    }
    for (unsigned p = 0; p < f->place_count; p++)
        if (f->places[p].owned) {
            row->owned++;
            row->levels += f->places[p].level;
        }
    for (unsigned i = 0; i < f->mon_count; i++) {
        if (farm_mon_is_egg(&f->mons[i])) continue;
        row->mons++;
        if (f->mons[i].place >= 0) row->workers++, row->energy += f->mons[i].energy;
    }
    if (row->workers) row->energy /= (float)row->workers;
    row->reputation = f->reputation;
    row->town = town_level(f, &FD);
    row->perks = perk_owned(f);
}

#define WINDOW 28
static int cmp_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}
static uint64_t median(const uint64_t *v, int n) {
    uint64_t t[WINDOW];
    memcpy(t, v, (size_t)n * sizeof(uint64_t));
    qsort(t, (size_t)n, sizeof(uint64_t), cmp_u64);
    return n % 2 ? t[n / 2] : (t[n / 2 - 1] + t[n / 2]) / 2;
}

static const char *const INCOME_NAMES[INCOME_COUNT] = {"mercato", "ordini", "molo", "bancarella", "concorsi",
                                                        "biglietteria", "altro"};

int main(int argc, char **argv) {
    const profile *pr = &PROFILES[1];
    int days = 120;
    int y = 2027, mo = 3, dd = 1;
    const char *csv = NULL, *pkf = NULL;
    bool quiet = false;
    int stop_hour = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            const char *n = argv[++i];
            pr = NULL;
            for (unsigned k = 0; k < sizeof(PROFILES) / sizeof(PROFILES[0]); k++)
                if (!strcmp(PROFILES[k].name, n)) pr = &PROFILES[k];
            if (!pr) {
                fprintf(stderr, "profilo sconosciuto: %s\n", n);
                return 1;
            }
        } else if (!strcmp(argv[i], "-d") && i + 1 < argc) days = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) sscanf(argv[++i], "%d-%d-%d", &y, &mo, &dd);
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) csv = argv[++i];
        else if (!strcmp(argv[i], "-f") && i + 1 < argc) pkf = argv[++i];
        else if (!strcmp(argv[i], "-q")) quiet = true;
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) stop_hour = atoi(argv[++i]);
        else {
            fprintf(stderr, "uso: farmsim [-p calmo|normale|assiduo] [-d giorni] [-s AAAA-MM-GG] [-o csv] [-f pkf] [-q] [-t ora]\n");
            return 1;
        }
    }
    if (!gamedata_load(&GD, "../romfs/data/unbound") || !farmdata_load(&FD, "../romfs/data/fattoria", &GD)) {
        fprintf(stderr, "dati non trovati (da lanciare in tests/)\n");
        return 2;
    }
    load_pool();
    char csv_name[64];
    if (!csv) {
        snprintf(csv_name, sizeof(csv_name), "farmsim_%s.csv", pr->name);
        csv = csv_name;
    }
    FILE *out = fopen(csv, "w");
    if (!out) {
        fprintf(stderr, "non posso scrivere %s\n", csv);
        return 3;
    }
    fprintf(out, "giorno,pokedollari");
    for (int k = 0; k < INCOME_COUNT; k++) fprintf(out, ",%s", INCOME_NAMES[k]);
    fprintf(out, ",incasso,monete,luoghi,livelli,pokemon,al_lavoro,reputazione,paese,migliorie,energia\n");

    int64_t start = sim_minutes_from_date(y, mo, dd, 7, 0);
    farm f;
    if (!farm_new(&f, &FD, &GD, start)) return 4;
    printf("profilo %s, %d giorni dal %04d-%02d-%02d, BST %s\n", pr->name, days, y, mo, dd,
           HAS_ROM ? "dalla ROM" : "sintetici");

    static const int MARKS[] = {1, 3, 7, 14, 30, 60, 90, 120, 180, 240, 365};
    // Obiettivo: la mediana degli incassi degli ultimi 28 giorni (i premi una tantum degli
    // obiettivi e i colpi di fortuna non la spostano).
    int first_100 = -1;
    uint64_t month[WINDOW] = {0};
    if (!quiet)
        printf("%6s %10s %9s %8s %7s %8s %6s %4s %5s\n", "giorno", "P", "incasso/g", "mediana", "luoghi", "livelli",
               "lavoro", "rep", "paese");
    for (int day = 1; day <= days; day++) {
        int64_t base = start - 7 * 60 + (int64_t)(day - 1) * SIM_MINUTES_PER_DAY;
        for (unsigned v = 0; v < pr->n; v++) {
            int64_t t = base + pr->hours[v] * 60;
            if (t > f.last_seen) sim_advance(&f, &FD, &GD, t, NULL);
            visit(&f, f.last_seen, v == 0, day % 7 == 0, v + 1 == pr->n);
        }
        // Fine del giorno: la riga si misura subito dopo mezzanotte.
        int64_t midnight = base + SIM_MINUTES_PER_DAY + 1;
        sim_advance(&f, &FD, &GD, midnight, NULL);
        day_row row;
        measure(&f, midnight, day, &row);
        month[(day - 1) % WINDOW] = row.total;
        uint64_t avg = median(month, day < WINDOW ? day : WINDOW);
        if (first_100 < 0 && day >= WINDOW && avg >= 100ull * FD.cfg.coin_price) first_100 = day;
        fprintf(out, "%d,%lld", day, (long long)row.money);
        for (int k = 0; k < INCOME_COUNT; k++) fprintf(out, ",%llu", (unsigned long long)row.income[k]);
        fprintf(out, ",%llu,%.1f,%u,%u,%u,%u,%u,%u,%u,%.0f\n", (unsigned long long)row.total,
                (double)row.total / FD.cfg.coin_price, row.owned, row.levels, row.mons, row.workers, row.reputation,
                row.town, row.perks, (double)row.energy);
        bool mark = false;
        for (unsigned k = 0; k < sizeof(MARKS) / sizeof(MARKS[0]); k++) mark |= MARKS[k] == day;
        if (!quiet && (mark || day == days))
            printf("%6d %10lld %9llu %8llu %7u %8.1f %6u %4u %5u\n", day, (long long)row.money,
                   (unsigned long long)row.total, (unsigned long long)avg, row.owned,
                   row.owned ? (double)row.levels / row.owned : 0.0, row.workers, row.reputation, row.town);
    }
    fclose(out);
    // -t: la partita salvata si ferma a quell'ora del giorno dopo (con le visite prima di quell'ora), per
    // avere luoghi al lavoro invece della mezzanotte (dati di esempio di tools/design_dati.py).
    if (stop_hour >= 0) {
        int64_t base = start - 7 * 60 + (int64_t)days * SIM_MINUTES_PER_DAY;
        for (unsigned v = 0; v < pr->n && pr->hours[v] < stop_hour; v++) {
            int64_t t = base + pr->hours[v] * 60;
            if (t > f.last_seen) sim_advance(&f, &FD, &GD, t, NULL);
            visit(&f, f.last_seen, v == 0, false, false);
        }
        int64_t t = base + stop_hour * 60;
        if (t > f.last_seen) sim_advance(&f, &FD, &GD, t, NULL);
    }

    printf("azioni: %u luoghi, %u potenziamenti, %u assunzioni, %u migliorie, %u ordini (%llu P), %u contratti, %u pasti, "
           "%u riparazioni, %u premi della posta\n",
           ACT.bought, ACT.upgrades, ACT.hired, ACT.perks, ACT.orders, (unsigned long long)ACT.order_money,
           ACT.contracts, FED, ACT.repairs, ACT.claimed);
    uint64_t produced = 0;
    for (unsigned r = 0; r < FARM_STATS_RES; r++) produced += f.stats.produced[r];
    printf("totali: incassi di sempre %llu P, prodotte %llu unita'\n", (unsigned long long)stats_income_total(&f),
           (unsigned long long)produced);
    if (first_100 > 0) printf("obiettivo 100 Monete al giorno (mediana di 28 giorni): giorno %d\n", first_100);
    else printf("obiettivo 100 Monete al giorno (mediana di 28 giorni): non raggiunto in %d giorni\n", days);
    printf("righe per giorno in %s\n", csv);
    // Diagnosi: perche' i luoghi non salgono di livello e quanti letti ci sono.
    unsigned why[16] = {0};
    for (unsigned p = 0; p < f.place_count; p++)
        if (f.places[p].owned) why[build_can_upgrade(&f, &FD, (int)p) & 15]++;
    printf("potenziamenti possibili adesso:");
    for (int k = 0; k < 16; k++)
        if (why[k]) printf(" %s=%u", build_status_str((build_status)k), why[k]);
    upgrade_needs(&f);
    printf("\nmateriali dei prossimi potenziamenti (servono/in magazzino, chi li fa):");
    for (unsigned r = 0; r < FD.res_count && r < 512; r++) {
        if (!NEED[r]) continue;
        int maker = -1;
        for (unsigned p = 0; p < f.place_count && maker < 0; p++)
            if (farm_choice_ok(&f, &FD, (int)p, (int)r) && FD.places[p].kind == PLACE_FIELD) maker = (int)p;
        for (unsigned c = 0; c < FD.recipe_count && maker < 0; c++)
            if (FD.recipes[c].product == (int)r) maker = FD.recipes[c].place;
        printf(" %s %u/%u (%s%s)", FD.res[r].key, NEED[r], farm_stock_count(&f.stock, (int)r),
               maker >= 0 ? FD.places[maker].key : "-", maker >= 0 && !f.places[maker].owned ? ", non posseduto" : "");
    }
    printf("\nletti %u/%u, offerte dell'Agenzia %u, slot liberi %u\n", farm_beds_used(&f), farm_beds(&f, &FD),
           f.offer_count, free_slots(&f));
    if (pkf) printf("partita finale %s %s\n", farm_save(&f, &FD, pkf) ? "salvata in" : "NON salvata in", pkf);
    farm_free(&f);
    return 0;
}
