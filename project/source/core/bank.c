#include "bank.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "savefile.h"

#define MAGIC "PKBANCA"
#define VERSION 1
#define HDR_SIZE 32
#define SLOT_SIZE 112
#define BOX_SIZE (BANK_NAME_MAX + BANK_SLOTS * SLOT_SIZE)

static void default_name(char *out, unsigned i) { snprintf(out, BANK_NAME_MAX, "Banca %u", i + 1); }

void bank_init_empty(bank *b, unsigned boxes) {
    b->box_count = 0;
    b->boxes = NULL;
    for (unsigned i = 0; i < boxes; i++) bank_add_box(b);
}

bool bank_add_box(bank *b) {
    if (b->box_count >= BANK_MAX_BOXES) return false;
    bank_box *nb = realloc(b->boxes, sizeof(bank_box) * (b->box_count + 1));
    if (!nb) return false;
    b->boxes = nb;
    memset(&nb[b->box_count], 0, sizeof(bank_box));
    default_name(nb[b->box_count].name, b->box_count);
    b->box_count++;
    return true;
}

void bank_rename_box(bank *b, unsigned box, const char *name) {
    if (box >= b->box_count) return;
    if (!name || !name[0]) {
        default_name(b->boxes[box].name, box);
        return;
    }
    snprintf(b->boxes[box].name, BANK_NAME_MAX, "%s", name);
}

void bank_free(bank *b) {
    free(b->boxes);
    b->boxes = NULL;
    b->box_count = 0;
}

unsigned bank_box_count(const bank *b, unsigned box) {
    unsigned n = 0;
    if (box < b->box_count)
        for (unsigned s = 0; s < BANK_SLOTS; s++) n += b->boxes[box].slots[s].present;
    return n;
}

unsigned bank_total(const bank *b) {
    unsigned n = 0;
    for (unsigned i = 0; i < b->box_count; i++) n += bank_box_count(b, i);
    return n;
}

bool bank_find_free(const bank *b, unsigned from_box, unsigned *box, unsigned *slot) {
    for (unsigned k = 0; k < b->box_count; k++) {
        unsigned bx = (from_box + k) % b->box_count;
        for (unsigned s = 0; s < BANK_SLOTS; s++)
            if (!b->boxes[bx].slots[s].present) {
                *box = bx;
                *slot = s;
                return true;
            }
    }
    return false;
}

bank_status bank_load(bank *b, const char *path) {
    b->box_count = 0;
    b->boxes = NULL;
    if (!savefile_recover(path)) {
        bank_init_empty(b, BANK_START_BOXES);
        return BANK_NEW;
    }
    size_t size;
    uint8_t *d = savefile_read(path, &size);
    if (!d) return BANK_ERR_IO;
    bank_status st = BANK_ERR_CORRUPT;
    if (size >= HDR_SIZE && memcmp(d, MAGIC, 8) == 0 && rd16(d + 8) == VERSION) {
        unsigned n = rd16(d + 10);
        if (n >= 1 && n <= BANK_MAX_BOXES && size == HDR_SIZE + (size_t)n * BOX_SIZE &&
            crc32_buf(d + HDR_SIZE, size - HDR_SIZE) == rd32(d + 12) && (b->boxes = calloc(n, sizeof(bank_box)))) {
            b->box_count = n;
            for (unsigned i = 0; i < n; i++) {
                const uint8_t *p = d + HDR_SIZE + (size_t)i * BOX_SIZE;
                memcpy(b->boxes[i].name, p, BANK_NAME_MAX);
                b->boxes[i].name[BANK_NAME_MAX - 1] = '\0';
                for (unsigned s = 0; s < BANK_SLOTS; s++) {
                    const uint8_t *q = p + BANK_NAME_MAX + s * SLOT_SIZE;
                    bank_slot *sl = &b->boxes[i].slots[s];
                    sl->present = q[0] != 0;
                    sl->format = q[1];
                    memcpy(sl->raw, q + 4, PK_RAW_MAX);
                }
            }
            st = BANK_OK;
        }
    }
    free(d);
    return st;
}

bool bank_save(const bank *b, const char *path) {
    size_t size = HDR_SIZE + (size_t)b->box_count * BOX_SIZE;
    uint8_t *d = calloc(1, size);
    if (!d) return false;
    memcpy(d, MAGIC, 8);
    wr16(d + 8, VERSION);
    wr16(d + 10, (uint16_t)b->box_count);
    for (unsigned i = 0; i < b->box_count; i++) {
        uint8_t *p = d + HDR_SIZE + (size_t)i * BOX_SIZE;
        memcpy(p, b->boxes[i].name, strlen(b->boxes[i].name)); // terminato: sempre < BANK_NAME_MAX
        for (unsigned s = 0; s < BANK_SLOTS; s++) {
            uint8_t *q = p + BANK_NAME_MAX + s * SLOT_SIZE;
            const bank_slot *sl = &b->boxes[i].slots[s];
            if (!sl->present) continue;
            q[0] = 1;
            q[1] = sl->format;
            memcpy(q + 4, sl->raw, PK_RAW_MAX);
        }
    }
    wr32(d + 12, crc32_buf(d + HDR_SIZE, size - HDR_SIZE));
    bool ok = savefile_write(path, d, size);
    free(d);
    return ok;
}
