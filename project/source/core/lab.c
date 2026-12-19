// lab.c - ricette segrete e coda dei laboratori (vedi lab.h).
#include "lab.h"

#include <string.h>

#include "legacy.h"
#include "mail.h"

const char *lab_result_str(lab_result r) {
    switch (r) {
    case LAB_OK: return "OK";
    case LAB_NOTHING: return "Non e' successo niente";
    case LAB_FOUND: return "Ricetta segreta scoperta!";
    case LAB_HINT: return "Un indizio";
    case LAB_ERR_ARGS: return "Argomenti non validi";
    case LAB_ERR_NOT_OWNED: return "Laboratorio non comprato";
    case LAB_ERR_NO_STOCK: return "Ingredienti insufficienti";
    case LAB_ERR_FULL: return "Coda piena";
    case LAB_ERR_RECIPE: return "Ricetta non disponibile qui";
    }
    return "?";
}

static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

bool lab_secret_known(const farm *f, unsigned secret) { return secret < 16 && (f->secrets_known >> secret & 1); }

unsigned lab_secrets_left(const farm *f, const farmdata *fd) {
    unsigned n = 0;
    for (unsigned k = 0; k < fd->secret_count; k++) n += !lab_secret_known(f, k);
    return n;
}

int lab_secret_recipe(const farmdata *fd, unsigned secret) {
    return secret < fd->secret_count ? fd->secrets[secret] : -1;
}

static void learn(farm *f, unsigned secret, lab_secret_source how, int client, int64_t t) {
    f->secrets_known |= (uint16_t)(1u << secret);
    // Lettera senza premi: la ricetta in param, come e' stata scoperta in stars.
    farm_mail m = {.kind = MAIL_SECRET, .client = (int8_t)client, .param = (uint8_t)secret, .time = t, .res = -1,
                   .stars = (uint8_t)how};
    mail_post(f, &m);
}

int lab_secret_discover(farm *f, const farmdata *fd, uint32_t seed, lab_secret_source how, int client, int64_t t) {
    unsigned left = lab_secrets_left(f, fd);
    if (!left) return -1;
    unsigned pick = mix(seed) % left;
    for (unsigned k = 0; k < fd->secret_count; k++) {
        if (lab_secret_known(f, k)) continue;
        if (!pick--) {
            learn(f, k, how, client, t);
            return (int)k;
        }
    }
    return -1;
}

static int find_in(const fd_amount *in, unsigned n, int res) {
    for (unsigned k = 0; k < n; k++)
        if (in[k].res == res) return (int)k;
    return -1;
}

lab_result lab_try(farm *f, const farmdata *fd, int place, const fd_amount *in, unsigned n, int *secret,
                   int *ingredient) {
    if (secret) *secret = -1;
    if (ingredient) *ingredient = -1;
    if (place < 0 || (unsigned)place >= fd->place_count || fd->places[place].kind != PLACE_LAB) return LAB_ERR_ARGS;
    if (!n || n > FD_RECIPE_IN) return LAB_ERR_ARGS;
    for (unsigned k = 0; k < n; k++) {
        if (in[k].res < 0 || (unsigned)in[k].res >= fd->res_count || !in[k].qty) return LAB_ERR_ARGS;
        if (find_in(in, k, in[k].res) >= 0) return LAB_ERR_ARGS; // ingrediente ripetuto
    }
    if (!f->places[place].owned) return LAB_ERR_NOT_OWNED;
    for (unsigned k = 0; k < n; k++)
        if (farm_stock_count(&f->stock, in[k].res) < in[k].qty) return LAB_ERR_NO_STOCK;
    for (unsigned k = 0; k < n; k++) farm_stock_take(&f->stock, in[k].res, in[k].qty);

    int best = -1, best_common = 0;
    for (unsigned s = 0; s < fd->secret_count; s++) {
        const fd_recipe *r = &fd->recipes[fd->secrets[s]];
        if (r->place != place || lab_secret_known(f, s)) continue;
        int common = 0;
        bool enough = r->n_in == n;
        for (unsigned j = 0; j < r->n_in; j++) {
            int k = find_in(in, n, r->in[j].res);
            if (k < 0) {
                enough = false;
                continue;
            }
            common++;
            if (in[k].qty < r->in[j].qty) enough = false;
        }
        if (enough) {
            learn(f, s, SECRET_BY_TRY, -1, f->last_seen);
            if (secret) *secret = (int)s;
            return LAB_FOUND;
        }
        if (common > best_common) best = (int)s, best_common = common;
    }
    if (best < 0) return LAB_NOTHING;
    // Indizio: il primo ingrediente non ancora svelato della ricetta piu' vicina.
    const fd_recipe *r = &fd->recipes[fd->secrets[best]];
    for (unsigned j = 0; j < r->n_in; j++) {
        if (f->secret_hints[best] >> j & 1) continue;
        f->secret_hints[best] |= (uint8_t)(1u << j);
        if (secret) *secret = best;
        if (ingredient) *ingredient = (int)j;
        return LAB_HINT;
    }
    return LAB_NOTHING; // tutti gli ingredienti gia' svelati
}

// --- Coda ---------------------------------------------------------------------------------

static bool recipe_ok(const farm *f, const farmdata *fd, int place, int recipe) {
    if (recipe < 0 || (unsigned)recipe >= fd->recipe_count) return false;
    const fd_recipe *r = &fd->recipes[recipe];
    if (r->place != place || r->level > f->places[place].level) return false;
    if (!legacy_charm_allowed(f, fd, r->product)) return false; // Amuleto cromatico
    return r->secret < 0 || lab_secret_known(f, (unsigned)r->secret);
}

unsigned lab_queue_len(const farm *f, int place) {
    unsigned n = 0;
    while (n < FARM_LAB_QUEUE && f->places[place].queue[n] >= 0) n++; // anche oltre i posti usabili
    return n;
}

lab_result lab_queue_add(farm *f, const farmdata *fd, int place, int recipe) {
    if (place < 0 || (unsigned)place >= fd->place_count || fd->places[place].kind != PLACE_LAB) return LAB_ERR_ARGS;
    if (!f->places[place].owned) return LAB_ERR_NOT_OWNED;
    if (!recipe_ok(f, fd, place, recipe)) return LAB_ERR_RECIPE;
    unsigned n = lab_queue_len(f, place);
    if (n >= legacy_lab_queue(f)) return LAB_ERR_FULL; // 4 con la miglioria "Lavagna dei turni"
    f->places[place].queue[n] = (int16_t)recipe;
    return LAB_OK;
}

bool lab_queue_remove(farm *f, int place, unsigned k) {
    unsigned n = lab_queue_len(f, place);
    if (k >= n) return false;
    int16_t *q = f->places[place].queue;
    for (unsigned j = k; j + 1 < FARM_LAB_QUEUE; j++) q[j] = q[j + 1];
    q[FARM_LAB_QUEUE - 1] = -1;
    return true;
}

void lab_queue_next(farm *f, const farmdata *fd, int place) {
    farm_place *p = &f->places[place];
    while (p->queue[0] >= 0) {
        int next = p->queue[0];
        lab_queue_remove(f, place, 0);
        if (recipe_ok(f, fd, place, next)) {
            p->choice = (int16_t)next;
            p->batch = false;
            p->progress = 0.0f;
            return;
        }
    }
}
