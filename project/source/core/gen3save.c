#include "gen3save.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytes.h"

uint16_t gen3_checksum(const uint8_t *payload, size_t length) {
    uint32_t sum = 0;
    for (size_t i = 0; i + 4 <= length; i += 4) sum += rd32(payload + i);
    return (uint16_t)((sum >> 16) + (sum & 0xFFFF));
}

// Uno slot e' valido se i 14 settori hanno ID 0..13 tutti diversi,
// la stessa firma e lo stesso contatore.
static bool slot_scan(const uint8_t *data, int slot, uint8_t **sections,
                      uint32_t *signature, uint32_t *counter) {
    bool seen[GEN3_SECTIONS_PER_SLOT] = {false};
    for (int i = 0; i < GEN3_SECTIONS_PER_SLOT; i++) {
        uint8_t *sec = (uint8_t *)data + (size_t)(slot * GEN3_SECTIONS_PER_SLOT + i) * GEN3_SECTOR_SIZE;
        uint16_t id = rd16(sec + GEN3_FOOTER_ID);
        uint32_t sig = rd32(sec + GEN3_FOOTER_SIGNATURE);
        uint32_t cnt = rd32(sec + GEN3_FOOTER_COUNTER);
        if (id >= GEN3_SECTIONS_PER_SLOT || seen[id]) return false;
        if (i == 0) {
            *signature = sig;
            *counter = cnt;
        } else if (sig != *signature || cnt != *counter) {
            return false;
        }
        if (sig == 0xFFFFFFFF || sig == 0) return false;
        seen[id] = true;
        if (sections) sections[id] = sec;
    }
    return true;
}

gen3_status gen3_save_from_buffer(gen3_save *save, uint8_t *data, size_t size) {
    memset(save, 0, sizeof(*save));
    save->data = data;
    save->size = size;
    // 128 KB, oppure 128 KB + 16 byte di RTC (alcuni emulatori/flashcart).
    if (size != GEN3_FLASH_SIZE && size != GEN3_FLASH_SIZE + 16) return GEN3_ERR_SIZE;

    uint8_t *secs[2][GEN3_SECTIONS_PER_SLOT];
    uint32_t sig[2] = {0}, cnt[2] = {0};
    bool ok[2];
    for (int s = 0; s < 2; s++) ok[s] = slot_scan(data, s, secs[s], &sig[s], &cnt[s]);

    int best;
    if (ok[0] && ok[1]) {
        // Confronto modulo 2^32: gestisce il riavvolgimento del contatore.
        best = (int32_t)(cnt[1] - cnt[0]) > 0 ? 1 : 0;
    } else if (ok[0]) {
        best = 0;
    } else if (ok[1]) {
        best = 1;
    } else {
        return GEN3_ERR_NO_SLOT;
    }
    save->active_slot = best;
    save->signature = sig[best];
    save->counter = cnt[best];
    memcpy(save->sections, secs[best], sizeof(save->sections));
    return GEN3_OK;
}

gen3_status gen3_save_load(gen3_save *save, const char *path) {
    memset(save, 0, sizeof(*save));
    FILE *f = fopen(path, "rb");
    if (!f) return GEN3_ERR_IO;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > GEN3_FLASH_SIZE + 16) {
        fclose(f);
        return GEN3_ERR_SIZE;
    }
    uint8_t *data = malloc((size_t)size);
    if (!data) {
        fclose(f);
        return GEN3_ERR_IO;
    }
    size_t got = fread(data, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size) {
        free(data);
        return GEN3_ERR_IO;
    }
    gen3_status st = gen3_save_from_buffer(save, data, (size_t)size);
    if (st != GEN3_OK) gen3_save_free(save);
    return st;
}

void gen3_save_free(gen3_save *save) {
    free(save->data);
    memset(save, 0, sizeof(*save));
}

uint8_t *gen3_section(const gen3_save *save, unsigned id) {
    if (id < GEN3_SECTIONS_PER_SLOT) return save->sections[id];
    if ((size_t)(id + 1) * GEN3_SECTOR_SIZE <= GEN3_FLASH_SIZE)
        return save->data + (size_t)id * GEN3_SECTOR_SIZE;
    return NULL;
}

uint16_t gen3_section_stored_checksum(const gen3_save *save, unsigned id) {
    uint8_t *sec = gen3_section(save, id);
    return sec ? rd16(sec + GEN3_FOOTER_CHECKSUM) : 0;
}

void gen3_section_update_checksum(gen3_save *save, unsigned id, size_t length) {
    if (id >= GEN3_SECTIONS_PER_SLOT || length > GEN3_PAYLOAD_SIZE) return;
    uint8_t *sec = save->sections[id];
    wr16(sec + GEN3_FOOTER_CHECKSUM, gen3_checksum(sec, length));
}

const char *gen3_status_str(gen3_status s) {
    switch (s) {
    case GEN3_OK: return "ok";
    case GEN3_ERR_IO: return "file non leggibile";
    case GEN3_ERR_SIZE: return "dimensione non valida (serve un salvataggio da 128 KB)";
    case GEN3_ERR_NO_SLOT: return "nessuna copia valida nel salvataggio";
    }
    return "errore sconosciuto";
}
