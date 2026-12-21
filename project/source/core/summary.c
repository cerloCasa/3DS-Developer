#include "summary.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "incident.h"

typedef struct {
    summary_line *out;
    unsigned max, n;
} sb;

static void add(sb *b, const char *fmt, ...) {
    if (b->n >= b->max) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b->out[b->n].text, SUMMARY_LINE, fmt, ap);
    va_end(ap);
    b->n++;
}

// 12345 -> "12.345"
static const char *num(char *buf, size_t size, uint64_t v) {
    char tmp[32];
    snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)v);
    size_t len = strlen(tmp), j = 0;
    for (size_t i = 0; i < len && j + 2 < size; i++) {
        if (i && (len - i) % 3 == 0) buf[j++] = '.';
        buf[j++] = tmp[i];
    }
    buf[j] = '\0';
    return buf;
}

static const char *res_name(const farmdata *fd, int res) {
    return res >= 0 && (unsigned)res < fd->res_count ? fd->res[res].name[LANG_IT] : "?";
}

static const char *place_name(const farmdata *fd, int place) {
    return place >= 0 && (unsigned)place < fd->place_count ? fd->places[place].name[LANG_IT] : "?";
}

static const char *species_name(const gamedata *gd, unsigned sp) {
    return gd && sp < gd->species_count && gd->species[sp].name ? gd->species[sp].name : "Pokemon";
}

bool summary_worth(const sim_report *r) {
    return r->clock_back || r->simulated >= SUMMARY_MIN_MINUTES || r->incident_total > 0;
}

void summary_incident(const farmdata *fd, const gamedata *gd, const sim_incident *x, char *buf, size_t size) {
    const char *sp = species_name(gd, x->species), *pl = place_name(fd, x->place);
    char n[32];
    switch (x->kind) {
    case INC_WILD_ATE:
        snprintf(buf, size, "%s: un %s selvatico (liv. %u) ha mangiato %u %s", pl, sp, x->level, x->qty,
                 res_name(fd, x->res));
        break;
    case INC_WILD_LOST:
        snprintf(buf, size, "%s: la guardia ha perso, un %s (liv. %u) ha mangiato %u %s", pl, sp, x->level, x->qty,
                 res_name(fd, x->res));
        break;
    case INC_WILD_CHASED:
        snprintf(buf, size, "%s: la guardia ha cacciato un %s (liv. %u), che vuole restare", pl, sp, x->level);
        break;
    case INC_WILD_SCARED: snprintf(buf, size, "%s: lo Spaventapasseri ha messo in fuga un %s", pl, sp); break;
    case INC_BREAKDOWN: snprintf(buf, size, "%s: guasto! Si ripara con Attrezzi o un Kit", pl); break;
    case INC_RARE: snprintf(buf, size, "%s: trovata una rarità nel deposito, %s", pl, res_name(fd, x->res)); break;
    case INC_VISITOR: snprintf(buf, size, "Un visitatore ha lasciato %s ₽", num(n, sizeof(n), x->money)); break;
    case INC_EGG: snprintf(buf, size, "Un uovo misterioso è arrivato per posta"); break;
    default: snprintf(buf, size, "?"); break;
    }
}

unsigned summary_build(const farmdata *fd, const gamedata *gd, const sim_report *r, summary_line *out, unsigned max) {
    sb b = {out, max, 0};
    char n1[32], n2[32];
    if (r->clock_back) {
        add(&b, "L'orologio è tornato indietro: nulla è cambiato");
        return b.n;
    }
    int64_t h = r->simulated / 60, m = r->simulated % 60;
    // Singolare e plurale: "1 giorno e 4 ore", "2 ore e 1 minuto".
    long long d = (long long)(h / 24), hh = (long long)(h % 24), mm = (long long)m;
    if (h >= 24)
        add(&b, "Mentre eri via... (%lld %s e %lld %s)", d, d == 1 ? "giorno" : "giorni", hh, hh == 1 ? "ora" : "ore");
    else
        add(&b, "Mentre eri via... (%lld %s e %lld %s)", hh, hh == 1 ? "ora" : "ore", mm, mm == 1 ? "minuto" : "minuti");
    if (r->lost) add(&b, "Oltre i 7 giorni il tempo non conta: %lld ore perse", (long long)(r->lost / 60));

    // Produzione: totale e le 3 risorse piu' prodotte.
    uint64_t tot = 0;
    for (unsigned i = 0; i < 128; i++) tot += r->produced[i];
    if (tot) {
        add(&b, "Prodotte %s unità (%u a 2 stelle, %u a 3 stelle)", num(n1, sizeof(n1), tot), r->stars[0], r->stars[1]);
        bool used[128] = {false};
        for (unsigned k = 0; k < 3; k++) {
            int best = -1;
            for (unsigned i = 0; i < 128 && i < fd->res_count; i++)
                if (!used[i] && r->produced[i] && (best < 0 || r->produced[i] > r->produced[best])) best = (int)i;
            if (best < 0) break;
            used[best] = true;
            add(&b, "  %s: %s", res_name(fd, best), num(n1, sizeof(n1), r->produced[best]));
        }
    }
    if (r->rares) add(&b, "Risorse rare trovate nei campi: %u", r->rares);
    if (r->batches) add(&b, "Partite finite nei laboratori: %u", r->batches);
    if (r->full_places) {
        char list[SUMMARY_LINE] = "";
        for (unsigned p = 0; p < 64 && p < fd->place_count; p++) {
            if (!(r->full_places >> p & 1)) continue;
            size_t len = strlen(list);
            snprintf(list + len, sizeof(list) - len, "%s%s", len ? ", " : "", place_name(fd, (int)p));
        }
        add(&b, "Depositi pieni: %s", list);
    }

    // Pokemon.
    if (r->levelups) add(&b, "Livelli guadagnati: %u", r->levelups);
    if (r->moves_learned) add(&b, "Mosse imparate: %u", r->moves_learned);
    if (r->colds) add(&b, "Raffreddori: %u", r->colds);
    if (r->eggs) add(&b, "Uova deposte in pensione: %u", r->eggs);
    if (r->hatched) add(&b, "Uova schiuse: %u", r->hatched);
    if (r->fossils) add(&b, "Fossili rianimati: %u", r->fossils);
    if (r->plans_applied) add(&b, "Piani di turno applicati: %u", r->plans_applied);
    if (r->plan_missing) add(&b, "Posti dei piani rimasti vuoti: %u", r->plan_missing);

    // Viaggi.
    if (r->trips) add(&b, "Viaggi finiti: %u (soccorsi: %u)", r->trips, r->rescues);
    if (r->loot) add(&b, "Bottino delle esplorazioni: %u unità", r->loot);
    if (r->gifts) add(&b, "Uova e selvatici che aspettano di entrare: %u", r->gifts);
    if (r->gifts_lost) add(&b, "Regali persi (nessun posto o scaduti): %u", r->gifts_lost);
    if (r->loans_ended) add(&b, "Prestiti tornati dal proprietario: %u", r->loans_ended);
    if (r->secrets) add(&b, "Ricette segrete scoperte: %u", r->secrets);

    // Economia.
    if (r->orders_new) add(&b, "Ordini arrivati: %u", r->orders_new);
    if (r->orders_expired) add(&b, "Ordini scaduti: %u", r->orders_expired);
    if (r->contracts_broken) add(&b, "Contratto rotto");
    if (r->auctions_won) add(&b, "Lotti vinti all'asta: %u", r->auctions_won);
    if (r->contest_rank) add(&b, "Concorso: %u° posto", r->contest_rank);
    if (r->tickets) add(&b, "Biglietteria: %s ₽", num(n1, sizeof(n1), r->tickets));
    if (r->stall_money) add(&b, "Bancarella: %s ₽", num(n1, sizeof(n1), r->stall_money));
    if (r->ships) add(&b, "Navi tornate al Molo: %u (%s ₽)", r->ships, num(n1, sizeof(n1), r->ship_money));

    // Imprevisti e Bestiario.
    for (unsigned k = 0; k < r->incident_count; k++) {
        char line[SUMMARY_LINE];
        summary_incident(fd, gd, &r->incidents[k], line, sizeof(line));
        add(&b, "%s", line);
    }
    if (r->incident_total > r->incident_count) add(&b, "...e altri %u imprevisti", r->incident_total - r->incident_count);
    if (r->beasts_new)
        add(&b, "Bestiario: %u specie nuove (+%s ₽)", r->beasts_new, num(n2, sizeof(n2), r->beast_money));
    if (b.n == 1) add(&b, "Niente di nuovo in fattoria");
    return b.n;
}
