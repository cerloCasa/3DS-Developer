#include "mail.h"

#include <string.h>

#include "away.h"
#include "farmrom.h"
#include "stats.h"

bool mail_has_prize(const farm_mail *m) {
    if (m->kind == MAIL_MONTH_MON) return false; // la specie e' solo per il testo
    return !m->claimed && (m->money || (m->res >= 0 && m->qty) || m->species);
}

unsigned mail_unread(const farm *f) {
    unsigned n = 0;
    for (unsigned i = 0; i < f->mail_count; i++) n += !f->mail[i].read;
    return n;
}

static void remove_at(farm *f, unsigned i) {
    memmove(&f->mail[i], &f->mail[i + 1], (f->mail_count - i - 1) * sizeof(farm_mail));
    f->mail_count--;
}

void mail_post(farm *f, const farm_mail *m) {
    if (f->mail_count >= FARM_MAIL_MAX) {
        int drop = -1;
        for (unsigned i = 0; i < f->mail_count && drop < 0; i++)
            if (f->mail[i].read && !mail_has_prize(&f->mail[i])) drop = (int)i;
        for (unsigned i = 0; i < f->mail_count && drop < 0; i++)
            if (f->mail[i].read) drop = (int)i;
        remove_at(f, drop < 0 ? 0 : (unsigned)drop);
    }
    farm_mail *x = &f->mail[f->mail_count++];
    *x = *m;
    x->read = false;
    x->claimed = false;
    if (!x->qty) x->res = -1;
}

void mail_mark_read(farm *f, unsigned idx) {
    if (idx < f->mail_count) f->mail[idx].read = true;
}

void mail_delete(farm *f, unsigned idx) {
    if (idx < f->mail_count && !mail_has_prize(&f->mail[idx])) remove_at(f, idx);
}

static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

mail_claim_result mail_claim(farm *f, const farmdata *fd, const gamedata *gd, unsigned idx, int *mon) {
    if (mon) *mon = -1;
    if (idx >= f->mail_count) return MAIL_CLAIM_ARGS;
    farm_mail *m = &f->mail[idx];
    m->read = true;
    if (!mail_has_prize(m)) return MAIL_CLAIM_NOTHING;
    if (m->species && (m->stars & MAIL_FLAG_EGG)) {
        // Uovo (asta o venditore ambulante): IV dal PID.
        if (farm_beds_used(f) >= farm_beds(f, fd)) return MAIL_CLAIM_NO_BED;
        uint8_t ivs[6];
        uint32_t h = mix(m->pid ^ 0x45474721u);
        for (int k = 0; k < 6; k++) ivs[k] = (uint8_t)((h >> (k * 5)) & 31);
        int x = away_new_egg(f, fd, gd, m->species, m->pid, ivs);
        if (x < 0) return MAIL_CLAIM_ARGS;
        if (m->stars & MAIL_FLAG_SHINY) f->mons[x].flags |= FARM_MON_SHINY;
        if (mon) *mon = x;
    } else if (m->species) {
        if (farm_beds_used(f) >= farm_beds(f, fd)) return MAIL_CLAIM_NO_BED;
        // IV del leggendario: tre statistiche perfette, le altre dal PID.
        uint8_t ivs[6];
        uint32_t h = mix(m->pid ^ 0x4C454744u);
        for (int k = 0; k < 6; k++) ivs[k] = (uint8_t)((h >> (k * 5)) & 31);
        for (int k = 0, done = 0; done < 3 && k < 12; k++) {
            unsigned s = mix(h + (uint32_t)k) % 6;
            if (ivs[s] != 31) ivs[s] = 31, done++;
        }
        int x = farm_add_internal(f, gd, m->species, MAIL_LEGEND_LEVEL, m->pid, ivs);
        if (x < 0) return MAIL_CLAIM_ARGS;
        if (fd->rom) farmrom_initial_moves((const farmrom *)fd->rom, m->species, MAIL_LEGEND_LEVEL, f->mons[x].moves);
        if (mon) *mon = x;
    }
    f->money += m->money;
    farm_income src = m->kind == MAIL_CONTEST ? INCOME_CONTESTS
                    : m->kind == MAIL_HEART || m->kind == MAIL_PRIZE || m->kind == MAIL_CONTRACT_DONE ? INCOME_ORDERS
                    : INCOME_OTHER;
    stats_income(f, src, m->money, f->last_seen);
    if (m->res >= 0 && m->qty) farm_stock_add(&f->stock, m->res, m->stars >= 1 && m->stars <= 3 ? m->stars : 1, m->qty);
    m->claimed = true;
    return MAIL_CLAIM_OK;
}
