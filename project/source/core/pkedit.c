#include "pkedit.h"

#include <string.h>

#include "bytes.h"
#include "gen3text.h"
#include "pk.h"
#include "unbound.h"

// Campi del record dei box di Unbound (profilo unbound-cfru-compact-v1 di PUSE).
enum {
    R_PID = 0, R_OTID = 4, R_NICK = 8, R_LANG = 18, R_FLAGS = 19, R_OTNAME = 20, R_MARKS = 27,
    R_SPECIES = 28, R_ITEM = 30, R_EXP = 32, R_PPUPS = 36, R_FRIEND = 37, R_BALL = 38, R_MOVES = 39,
    R_EVS = 44, R_POKERUS = 50, R_METLOC = 51, R_ORIGINS = 52, R_IVS = 54,
};
#define FLAG_HAS_SPECIES 0x02
#define FLAG_EGG 0x04
#define IV_EGG_BIT (1u << 30)
#define IV_FLAGS 0xC0000000u
#define EV_STAT_MAX 252
#define EV_TOTAL_MAX 510
#define SHINY_THRESHOLD UNBOUND_SHINY_THRESHOLD
#define EGG_HATCH_LEVEL 1       // Unbound: movs #1 nei punti di EGG_HATCH_LEVEL della ROM
#define METLOC_SPECIAL_EGG 0xFD
#define BALL_POKE 3             // numerazione del campo ball di Unbound (pk_ball_name)

const char *pke_status_str(pke_status s) {
    switch (s) {
    case PKE_OK: return "Fatto";
    case PKE_EGG: return "Le uova non si modificano";
    case PKE_LIMIT: return "Già al limite";
    case PKE_ALREADY: return "È già così";
    case PKE_KNOWN: return "Conosce già la mossa";
    case PKE_NOT_LEARNABLE: return "Mossa che non può imparare";
    case PKE_BAD_ARGS: return "Valore non valido";
    case PKE_NO_DATA: return "Dati della specie mancanti";
    case PKE_NO_PID: return "Combinazione non trovata";
    case PKE_GENDER: return "Genere non possibile per la specie";
    }
    return "Errore";
}

// --- Lettura -------------------------------------------------------------------

static const gd_species *species_of(const uint8_t *rec, const gamedata *gd) {
    return gd_species_get(gd, rd16(rec + R_SPECIES));
}

unsigned pke_level(const uint8_t *rec, const gamedata *gd) {
    const gd_species *s = species_of(rec, gd);
    return s ? gd_level_from_exp(s->growth, rd32(rec + R_EXP)) : 0;
}

void pke_moves(const uint8_t *rec, uint16_t moves[4]) {
    uint64_t mv = 0;
    for (int i = 0; i < 5; i++) mv |= (uint64_t)rec[R_MOVES + i] << (8 * i);
    for (int i = 0; i < 4; i++) moves[i] = (uint16_t)((mv >> (10 * i)) & 0x3FF);
}

static void set_moves(uint8_t *rec, const uint16_t moves[4]) {
    uint64_t mv = 0;
    for (int i = 0; i < 4; i++) mv |= (uint64_t)(moves[i] & 0x3FF) << (10 * i);
    for (int i = 0; i < 5; i++) rec[R_MOVES + i] = (uint8_t)(mv >> (8 * i));
}

bool pke_is_egg(const uint8_t *rec) { return (rd32(rec + R_IVS) & IV_EGG_BIT) || (rec[R_FLAGS] & FLAG_EGG); }

static unsigned shiny_value(uint32_t otid, uint32_t pid) {
    return ((otid >> 16) ^ (otid & 0xFFFF) ^ (pid >> 16) ^ (pid & 0xFFFF)) & 0xFFFF;
}

bool pke_is_shiny(const uint8_t *rec) { return shiny_value(rd32(rec + R_OTID), rd32(rec + R_PID)) < SHINY_THRESHOLD; }

static char gender_of(uint32_t pid, uint8_t thr) {
    if (thr == 255) return 'N';
    if (thr == 254) return 'F';
    if (thr == 0) return 'M';
    return (pid & 0xFF) < thr ? 'F' : 'M';
}

char pke_gender(const uint8_t *rec, const gamedata *gd) {
    const gd_species *s = species_of(rec, gd);
    return s ? gender_of(rd32(rec + R_PID), s->gender) : 'N';
}

// --- PID ---------------------------------------------------------------------

bool pke_find_pid(uint32_t start, uint32_t otid, unsigned nature, bool shiny, char gender, uint8_t thr, int ability,
                  uint32_t *out) {
    if (nature >= 25) return false;
    const unsigned tidsid = ((otid >> 16) ^ (otid & 0xFFFF)) & 0xFFFF;
    const unsigned low0 = start & 0xFFFF, high0 = start >> 16;
    const bool dynamic = thr != 0 && thr != 254 && thr != 255;
    for (unsigned d = 0; d < 0x10000; d++) {
        unsigned low = (low0 + d) & 0xFFFF;
        if (ability >= 0 && (int)(low & 1) != ability) continue;
        if (gender && dynamic && gender_of(low, thr) != gender) continue;
        // PID % 25 = (alto * 11 + basso) % 25, perche' 65536 % 25 = 11; 16 e' l'inverso di 11 modulo 25.
        unsigned req = ((nature + 25 - low % 25) % 25) * 16 % 25;
        if (shiny) {
            for (unsigned sv = 0; sv < SHINY_THRESHOLD; sv++) {
                unsigned high = tidsid ^ low ^ sv;
                if (high % 25 == req) {
                    *out = (high << 16) | low;
                    return true;
                }
            }
            continue;
        }
        // Il valore alto piu' vicino a quello di partenza con il resto giusto e non cromatico.
        int base = (int)high0 - (int)((high0 + 25 - req) % 25);
        for (int k = 0; k < 12; k++) {
            int off = (k % 2 ? -1 : 1) * ((k + 1) / 2) * 25;
            int high = base + off;
            if (high < 0 || high > 0xFFFF) continue;
            uint32_t pid = ((uint32_t)high << 16) | low;
            if (shiny_value(otid, pid) >= SHINY_THRESHOLD) {
                *out = pid;
                return true;
            }
        }
    }
    return false;
}

static pke_status repid(uint8_t *rec, const gamedata *gd, unsigned nature, bool shiny) {
    const gd_species *s = species_of(rec, gd);
    if (!s) return PKE_NO_DATA;
    uint32_t pid = rd32(rec + R_PID), npid;
    if (!pke_find_pid(pid, rd32(rec + R_OTID), nature, shiny, gender_of(pid, s->gender), s->gender, (int)(pid & 1),
                      &npid))
        return PKE_NO_PID;
    wr32(rec + R_PID, npid);
    return PKE_OK;
}

pke_status pke_set_nature(uint8_t *rec, const gamedata *gd, unsigned nature) {
    if (nature >= 25) return PKE_BAD_ARGS;
    if (pke_is_egg(rec)) return PKE_EGG;
    if (rd32(rec + R_PID) % 25 == nature) return PKE_ALREADY;
    return repid(rec, gd, nature, pke_is_shiny(rec));
}

pke_status pke_make_shiny(uint8_t *rec, const gamedata *gd) {
    if (pke_is_egg(rec)) return PKE_EGG;
    if (pke_is_shiny(rec)) return PKE_ALREADY;
    return repid(rec, gd, rd32(rec + R_PID) % 25, true);
}

// --- IV, EV -------------------------------------------------------------------

pke_status pke_iv(uint8_t *rec, unsigned stat, int delta) {
    if (stat > PK_SPD || !delta) return PKE_BAD_ARGS;
    if (pke_is_egg(rec)) return PKE_EGG;
    uint32_t w = rd32(rec + R_IVS);
    int v = (int)((w >> (5 * stat)) & 0x1F) + delta;
    if (v < 0 || v > 31) return PKE_LIMIT;
    w = (w & ~(0x1Fu << (5 * stat))) | ((uint32_t)v << (5 * stat));
    wr32(rec + R_IVS, w);
    return PKE_OK;
}

pke_status pke_ev(uint8_t *rec, unsigned stat, int delta) {
    if (stat > PK_SPD || !delta) return PKE_BAD_ARGS;
    if (pke_is_egg(rec)) return PKE_EGG;
    unsigned total = 0;
    for (int i = 0; i < 6; i++) total += rec[R_EVS + i];
    unsigned cur = rec[R_EVS + stat];
    if (delta > 0) {
        unsigned add = (unsigned)delta;
        if (add > EV_STAT_MAX - cur) add = EV_STAT_MAX - cur;
        if (total >= EV_TOTAL_MAX) add = 0;
        else if (add > EV_TOTAL_MAX - total) add = EV_TOTAL_MAX - total;
        if (!add) return PKE_LIMIT;
        rec[R_EVS + stat] = (uint8_t)(cur + add);
    } else {
        unsigned sub = (unsigned)-delta;
        if (sub > cur) sub = cur;
        if (!sub) return PKE_LIMIT;
        rec[R_EVS + stat] = (uint8_t)(cur - sub);
    }
    return PKE_OK;
}

// --- Livello e mosse ------------------------------------------------------------

static bool knows(const uint16_t m[4], uint16_t move) {
    for (int i = 0; i < 4; i++)
        if (m[i] == move) return true;
    return false;
}

static void learn_range(uint8_t *rec, const gbarom *rom, unsigned species, unsigned lv, unsigned to,
                        pke_levelup *out);

pke_status pke_level_up(uint8_t *rec, const gamedata *gd, const gbarom *rom, unsigned levels, pke_levelup *out) {
    memset(out, 0, sizeof(*out));
    if (!levels) return PKE_BAD_ARGS;
    if (pke_is_egg(rec)) return PKE_EGG;
    const gd_species *s = species_of(rec, gd);
    if (!s) return PKE_NO_DATA;
    unsigned lv = gd_level_from_exp(s->growth, rd32(rec + R_EXP));
    if (lv >= 100) return PKE_LIMIT;
    unsigned to = lv + levels > 100 ? 100 : lv + levels;
    out->from = lv;
    out->to = to;
    wr32(rec + R_EXP, gd_exp_for_level(s->growth, to));
    learn_range(rec, rom, rd16(rec + R_SPECIES), lv, to, out);
    return PKE_OK;
}

// Mosse dei livelli (lv, to] negli slot liberi; le altre si contano come saltate.
static void learn_range(uint8_t *rec, const gbarom *rom, unsigned species, unsigned lv, unsigned to,
                        pke_levelup *out) {
    gbarom_learn ls[128];
    unsigned n = rom ? gbarom_learnset(rom, species, ls, 128) : 0;
    uint16_t m[4];
    pke_moves(rec, m);
    for (unsigned i = 0; i < n; i++) {
        if (!ls[i].move || ls[i].level <= lv || ls[i].level > to || knows(m, ls[i].move)) continue;
        int free_slot = -1;
        for (int k = 0; k < 4 && free_slot < 0; k++)
            if (!m[k]) free_slot = k;
        if (free_slot >= 0) {
            m[free_slot] = ls[i].move;
            if (out->nlearned < PKE_LEARN_MAX) out->learned[out->nlearned++] = ls[i].move;
        } else if (out->nskipped < PKE_LEARN_MAX) {
            out->skipped[out->nskipped++] = ls[i].move;
        }
    }
    set_moves(rec, m);
}

unsigned pke_learnable(const uint8_t *rec, const gbarom *rom, uint16_t *out, unsigned max) {
    gbarom_learn ls[128];
    unsigned n = rom ? gbarom_learnset(rom, rd16(rec + R_SPECIES), ls, 128) : 0, k = 0;
    uint16_t m[4];
    pke_moves(rec, m);
    for (unsigned i = 0; i < n && k < max; i++) {
        if (!ls[i].move || knows(m, ls[i].move)) continue;
        bool dup = false;
        for (unsigned j = 0; j < k; j++) dup |= out[j] == ls[i].move;
        if (!dup) out[k++] = ls[i].move;
    }
    return k;
}

pke_status pke_set_move(uint8_t *rec, const gbarom *rom, unsigned slot, uint16_t move) {
    if (slot > 3 || !move) return PKE_BAD_ARGS;
    if (pke_is_egg(rec)) return PKE_EGG;
    uint16_t m[4];
    pke_moves(rec, m);
    if (knows(m, move)) return PKE_KNOWN;
    uint16_t ok[128];
    unsigned n = pke_learnable(rec, rom, ok, 128);
    bool found = false;
    for (unsigned i = 0; i < n; i++) found |= ok[i] == move;
    if (!found) return PKE_NOT_LEARNABLE;
    // Uno slot vuoto prima di quello scelto: la mossa va nel primo libero (niente buchi).
    for (unsigned k = 0; k < slot; k++)
        if (!m[k]) {
            slot = k;
            break;
        }
    m[slot] = move;
    set_moves(rec, m);
    rec[R_PPUPS] &= (uint8_t)~(3u << (2 * slot));
    return PKE_OK;
}

// --- Uova ----------------------------------------------------------------------

void pke_trainer_from_save(const gen3_save *save, pke_trainer *t) {
    const uint8_t *s0 = gen3_section(save, 0);
    memset(t, 0, sizeof(*t));
    memcpy(t->ot_name, s0, 7);
    t->ot_gender = s0[8] & 1;
    t->otid = rd32(s0 + 0x0A);
    t->language = 2; // inglese, come i Pokemon presi nel gioco
    t->game = 4;     // FireRed
    pk_mon m;
    if (unbound_party_get(save, 0, &m) && m.present) {
        t->language = m.raw[R_LANG];
        t->game = (uint8_t)((rd16(m.raw + 68 + 2) >> 7) & 0xF); // origini del primo della squadra
        if (!t->game) t->game = 4;
    }
}

pke_egg_check pke_egg_species_ok(const gbarom *rom, unsigned species, bool has_prevo, bool evolves) {
    gbarom_breeding b;
    if (!rom || !gbarom_species_breeding(rom, species, &b)) return PKE_EGG_NO_DATA;
    if (has_prevo) return PKE_EGG_NOT_BASE;
    bool ditto = b.egg_groups[0] == GBAROM_EGG_GROUP_DITTO || b.egg_groups[1] == GBAROM_EGG_GROUP_DITTO;
    bool undiscovered = b.egg_groups[0] == GBAROM_EGG_GROUP_UNDISCOVERED && b.egg_groups[1] == GBAROM_EGG_GROUP_UNDISCOVERED;
    // I baby (Pichu, Riolu...) sono "Sconosciuto" ma nascono dalle uova: li tiene l'evoluzione.
    if (ditto || (undiscovered && !evolves)) return PKE_EGG_NO_BREED;
    return PKE_EGG_OK;
}

static uint32_t xorshift(uint32_t *s) {
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *s = x;
}

pke_status pke_egg_build(uint8_t rec[58], const gamedata *gd, const gbarom *rom, const pke_trainer *t, unsigned species,
                         char gender, unsigned nature, uint32_t seed) {
    const gd_species *s = gd_species_get(gd, species);
    gbarom_breeding b;
    uint8_t nick[10];
    if (!s || !rom || !gbarom_species_breeding(rom, species, &b) || !gbarom_egg_nickname(rom, nick)) return PKE_NO_DATA;
    if (nature >= 25) return PKE_BAD_ARGS;
    char fixed = s->gender == 255 ? 'N' : s->gender == 254 ? 'F' : s->gender == 0 ? 'M' : 0;
    if ((fixed && gender != fixed) || (!fixed && gender != 'M' && gender != 'F')) return PKE_GENDER;

    uint32_t rng = seed ^ 0xA5A5F00Du, pid;
    uint32_t start = xorshift(&rng);
    if (!pke_find_pid(start, t->otid, nature, false, gender, s->gender, -1, &pid)) return PKE_NO_PID;

    memset(rec, 0, 58);
    wr32(rec + R_PID, pid);
    wr32(rec + R_OTID, t->otid);
    memcpy(rec + R_NICK, nick, 10);
    rec[R_LANG] = t->language;
    rec[R_FLAGS] = FLAG_HAS_SPECIES | FLAG_EGG;
    memcpy(rec + R_OTNAME, t->ot_name, 7);
    wr16(rec + R_SPECIES, (uint16_t)species);
    // Esperienza 1 = livello 1 con tutte le curve (il livello 2 parte da 4 punti).
    // Alla schiusa il gioco ricrea comunque il Pokemon al livello EGG_HATCH_LEVEL.
    wr32(rec + R_EXP, 1);
    rec[R_FRIEND] = b.egg_cycles; // passi alla schiusa
    rec[R_BALL] = BALL_POKE;
    rec[R_METLOC] = METLOC_SPECIAL_EGG;
    wr16(rec + R_ORIGINS, (uint16_t)(((t->game & 0xF) << 7) | ((t->ot_gender & 1) << 15))); // livello d'incontro 0

    // Mosse iniziali come GiveMonInitialMoveset: quelle fino al livello di schiusa,
    // le piu' recenti scalano le prime se sono piu' di 4.
    gbarom_learn ls[128];
    unsigned n = gbarom_learnset(rom, species, ls, 128);
    uint16_t m[4] = {0};
    for (unsigned i = 0; i < n && ls[i].level <= EGG_HATCH_LEVEL; i++) {
        if (!ls[i].move || knows(m, ls[i].move)) continue;
        int k = 0;
        while (k < 4 && m[k]) k++;
        if (k == 4) {
            memmove(m, m + 1, 3 * sizeof(m[0]));
            k = 3;
        }
        m[k] = ls[i].move;
    }
    set_moves(rec, m);

    uint32_t ivs = xorshift(&rng) & 0x3FFFFFFFu; // 6 x 5 bit casuali
    wr32(rec + R_IVS, ivs | IV_EGG_BIT);         // abilita' nascosta: no
    return PKE_OK;
}

// --- Pokefattoria ------------------------------------------------------------------

static bool encode_name(const char *utf8, uint8_t out[10]) {
    memset(out, 0xFF, 10);
    return utf8 && utf8[0] && gen3_text_encode(utf8, out, 10);
}

pke_status pke_create_mon(uint8_t rec[58], const gamedata *gd, const gbarom *rom, const pke_trainer *t,
                          const pke_newmon *n) {
    const gd_species *s = gd_species_get(gd, n->species);
    if (!s || !t) return PKE_NO_DATA;
    if (n->level < 1 || n->level > 100) return PKE_BAD_ARGS;
    for (int k = 0; k < 6; k++)
        if (n->ivs[k] > 31) return PKE_BAD_ARGS;
    uint8_t nick[10];
    bool named = n->nickname && n->nickname[0] ? encode_name(n->nickname, nick) : encode_name(s->name, nick);
    if (!named) return PKE_BAD_ARGS;

    // Il cromatico dipende dall'allenatore: se il PID non da' quello voluto (in un senso o
    // nell'altro) se ne cerca uno vicino con la stessa natura, lo stesso genere e la stessa abilita'.
    uint32_t pid = n->pid;
    if (n->shiny != (shiny_value(t->otid, pid) < SHINY_THRESHOLD)) {
        char g = gender_of(pid, s->gender);
        if (!pke_find_pid(pid, t->otid, pid % 25, n->shiny, g, s->gender, (int)(pid & 1), &pid)) return PKE_NO_PID;
    }

    memset(rec, 0, 58);
    wr32(rec + R_PID, pid);
    wr32(rec + R_OTID, t->otid);
    memcpy(rec + R_NICK, nick, 10);
    rec[R_LANG] = t->language;
    rec[R_FLAGS] = FLAG_HAS_SPECIES;
    memcpy(rec + R_OTNAME, t->ot_name, 7);
    wr16(rec + R_SPECIES, n->species);
    wr32(rec + R_EXP, gd_exp_for_level(s->growth, n->level));
    rec[R_FRIEND] = n->friendship;
    rec[R_BALL] = n->ball ? n->ball : BALL_POKE;
    rec[R_METLOC] = n->met_location;
    wr16(rec + R_ORIGINS,
         (uint16_t)((n->met_level & 0x7F) | ((t->game & 0xF) << 7) | ((t->ot_gender & 1) << 15)));

    uint16_t m[4];
    memcpy(m, n->moves, sizeof(m));
    if (!m[0] && !m[1] && !m[2] && !m[3]) {
        gbarom_learn ls[128];
        unsigned cnt = rom ? gbarom_learnset(rom, n->species, ls, 128) : 0;
        for (unsigned i = 0; i < cnt && ls[i].level <= n->level; i++) {
            if (!ls[i].move || knows(m, ls[i].move)) continue;
            int k = 0;
            while (k < 4 && m[k]) k++;
            if (k == 4) {
                memmove(m, m + 1, 3 * sizeof(m[0]));
                k = 3;
            }
            m[k] = ls[i].move;
        }
    }
    set_moves(rec, m);

    uint32_t ivs = 0;
    for (int k = 0; k < 6; k++) ivs |= (uint32_t)n->ivs[k] << (5 * k);
    if (n->hidden_ability) ivs |= 1u << 31;
    wr32(rec + R_IVS, ivs);
    return PKE_OK;
}

pke_status pke_add_exp(uint8_t *rec, const gamedata *gd, const gbarom *rom, uint32_t exp, pke_levelup *out) {
    memset(out, 0, sizeof(*out));
    if (pke_is_egg(rec)) return PKE_EGG;
    const gd_species *s = species_of(rec, gd);
    if (!s) return PKE_NO_DATA;
    uint32_t cur = rd32(rec + R_EXP), max = gd_exp_for_level(s->growth, 100);
    if (cur >= max) return PKE_LIMIT;
    unsigned lv = gd_level_from_exp(s->growth, cur);
    uint32_t now = exp > max - cur ? max : cur + exp;
    wr32(rec + R_EXP, now);
    out->from = lv;
    out->to = gd_level_from_exp(s->growth, now);
    if (out->to > lv) learn_range(rec, rom, rd16(rec + R_SPECIES), lv, out->to, out);
    return PKE_OK;
}

pke_status pke_evolve(uint8_t *rec, const gamedata *gd, const gbarom *rom, unsigned target, pke_levelup *out) {
    memset(out, 0, sizeof(*out));
    if (pke_is_egg(rec)) return PKE_EGG;
    const gd_species *s = species_of(rec, gd), *ns = gd_species_get(gd, target);
    if (!s || !ns || !rom) return PKE_NO_DATA;
    gbarom_evo ev[GBAROM_EVOS_MAX];
    unsigned ne = gbarom_evolutions(rom, rd16(rec + R_SPECIES), ev);
    bool ok = false;
    for (unsigned k = 0; k < ne; k++) ok |= ev[k].target == target;
    if (!ok) return PKE_BAD_ARGS;

    unsigned lv = gd_level_from_exp(s->growth, rd32(rec + R_EXP));
    uint8_t old_name[10];
    bool species_name = encode_name(s->name, old_name) && !memcmp(old_name, rec + R_NICK, 10);
    wr16(rec + R_SPECIES, (uint16_t)target);
    // Stesso livello anche se la curva di crescita cambia.
    uint32_t lo = gd_exp_for_level(ns->growth, lv);
    uint32_t hi = lv < 100 ? gd_exp_for_level(ns->growth, lv + 1) - 1 : lo;
    uint32_t exp = rd32(rec + R_EXP);
    wr32(rec + R_EXP, exp < lo ? lo : exp > hi ? hi : exp);
    uint8_t nick[10];
    if (species_name && encode_name(ns->name, nick)) memcpy(rec + R_NICK, nick, 10);
    out->from = out->to = lv;
    if (lv > 0) learn_range(rec, rom, target, lv - 1, lv, out);
    return PKE_OK;
}

pke_status pke_set_friendship(uint8_t *rec, uint8_t value) {
    if (pke_is_egg(rec)) return PKE_EGG;
    rec[R_FRIEND] = value;
    return PKE_OK;
}

uint32_t pke_exp(const uint8_t *rec) { return rd32(rec + R_EXP); }
