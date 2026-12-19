#include "unbound.h"

#include <string.h>

#include "bytes.h"
#include "gen3text.h"

// --- Layout del PC -------------------------------------------------------
// I box 1-24 sono un unico flusso di record da 58 byte, spezzato in queste
// regioni (sezione, inizio, fine) nell'ordine. Sezioni < 14 sono logiche
// (slot attivo), 30 e 31 sono settori fisici fuori dagli slot.
typedef struct {
    unsigned section;
    unsigned start, end;
} region;

static const region PC_REGIONS[] = {
    {5, 4, 4080},  {6, 0, 4080},  {7, 0, 4080},  {8, 0, 4080},  {9, 0, 4080},
    {10, 0, 4080}, {11, 0, 4080}, {12, 0, 4080}, {13, 0, 424},   // box 1-19
    {30, 2828, 4080}, {31, 0, 3968},                             // box 20-22
    {2, 3864, 4080},  {3, 0, 3264},                              // box 23-24
};
#define PC_REGION_COUNT (sizeof(PC_REGIONS) / sizeof(PC_REGIONS[0]))

#define PRESET_SECTION 0
#define PRESET_START   176

#define PARTY_SECTION      1
#define PARTY_COUNT_OFFSET 52
#define PARTY_START        56

// Copia `len` byte dal flusso del PC a partire da `offset`, attraversando le regioni.
static bool pc_stream_read(const gen3_save *save, size_t offset, uint8_t *dst, size_t len) {
    size_t base = 0;
    for (size_t r = 0; r < PC_REGION_COUNT && len > 0; r++) {
        size_t rlen = PC_REGIONS[r].end - PC_REGIONS[r].start;
        if (offset < base + rlen) {
            const uint8_t *sec = gen3_section(save, PC_REGIONS[r].section);
            if (!sec) return false;
            size_t in = offset - base;
            size_t n = rlen - in < len ? rlen - in : len;
            memcpy(dst, sec + PC_REGIONS[r].start + in, n);
            dst += n;
            offset += n;
            len -= n;
        }
        base += rlen;
    }
    return len == 0;
}

// Lunghezza su cui il gioco calcola il checksum di ogni sezione logica
// (profilo unbound-2.1.1.1 di PUSE, verificato sul salvataggio reale).
// 0 = non ricalcolabile ("opaque" in PUSE): la sezione 4 non va toccata.
static size_t checksum_len(unsigned id) {
    switch (id) {
    case 0: return 3876;
    case 4: return 0;
    case 13: return 1104;
    default: return 4080;
    }
}

static void touch(gen3_save *save, unsigned section) {
    size_t len = checksum_len(section);
    // I settori 30 e 31 sono fuori dagli slot e non hanno checksum.
    if (section < GEN3_SECTIONS_PER_SLOT && len) gen3_section_update_checksum(save, section, len);
}

static bool pc_stream_write(gen3_save *save, size_t offset, const uint8_t *src, size_t len) {
    size_t base = 0;
    for (size_t r = 0; r < PC_REGION_COUNT && len > 0; r++) {
        size_t rlen = PC_REGIONS[r].end - PC_REGIONS[r].start;
        if (offset < base + rlen) {
            unsigned id = PC_REGIONS[r].section;
            uint8_t *sec = gen3_section(save, id);
            if (!sec || (id < GEN3_SECTIONS_PER_SLOT && !checksum_len(id))) return false;
            size_t in = offset - base;
            size_t n = rlen - in < len ? rlen - in : len;
            memcpy(sec + PC_REGIONS[r].start + in, src, n);
            touch(save, id);
            src += n;
            offset += n;
            len -= n;
        }
        base += rlen;
    }
    return len == 0;
}

bool unbound_checksums_ok(const gen3_save *save) {
    for (unsigned id = 0; id < GEN3_SECTIONS_PER_SLOT; id++) {
        size_t len = checksum_len(id);
        if (!len) continue;
        const uint8_t *sec = gen3_section(save, id);
        if (gen3_checksum(sec, len) != gen3_section_stored_checksum(save, id)) return false;
    }
    return true;
}

bool unbound_box_raw(const gen3_save *save, unsigned box, unsigned slot, uint8_t rec[UNBOUND_BOX_SIZE]) {
    if (slot >= UNBOUND_BOX_SLOTS) return false;
    if (box == UNBOUND_PRESET_BOX) {
        memcpy(rec, gen3_section(save, PRESET_SECTION) + PRESET_START + slot * UNBOUND_BOX_SIZE, UNBOUND_BOX_SIZE);
        return true;
    }
    if (box >= UNBOUND_BOX_COUNT) return false;
    return pc_stream_read(save, (size_t)(box * UNBOUND_BOX_SLOTS + slot) * UNBOUND_BOX_SIZE, rec, UNBOUND_BOX_SIZE);
}

bool unbound_box_slot_empty(const uint8_t rec[UNBOUND_BOX_SIZE]) {
    for (unsigned i = 0; i < UNBOUND_BOX_SIZE; i++)
        if (rec[i]) return false;
    return true;
}

bool unbound_box_set(gen3_save *save, unsigned box, unsigned slot, const uint8_t *rec) {
    static const uint8_t EMPTY[UNBOUND_BOX_SIZE];
    if (box >= UNBOUND_BOX_COUNT || slot >= UNBOUND_BOX_SLOTS) return false; // Preset escluso
    return pc_stream_write(save, (size_t)(box * UNBOUND_BOX_SLOTS + slot) * UNBOUND_BOX_SIZE, rec ? rec : EMPTY,
                           UNBOUND_BOX_SIZE);
}

bool unbound_pc_find_free(const gen3_save *save, unsigned *box, unsigned *slot) {
    uint8_t rec[UNBOUND_BOX_SIZE];
    for (unsigned b = 0; b < UNBOUND_BOX_COUNT; b++)
        for (unsigned k = 0; k < UNBOUND_BOX_SLOTS; k++)
            if (unbound_box_raw(save, b, k, rec) && unbound_box_slot_empty(rec)) {
                *box = b;
                *slot = k;
                return true;
            }
    return false;
}

#define DEX_SECTION       1
#define DEX_CAUGHT_OFFSET 909
#define DEX_MAX           809

bool unbound_dex_caught(const gen3_save *save, unsigned national) {
    if (national == 0 || national > DEX_MAX) return false;
    unsigned bit = national - 1;
    return (gen3_section(save, DEX_SECTION)[DEX_CAUGHT_OFFSET + bit / 8] >> (bit % 8)) & 1;
}

// --- Detect / allenatore ---------------------------------------------------

bool unbound_detect(const gen3_save *save) {
    return save->signature == UNBOUND_SIG_A || save->signature == UNBOUND_SIG_B;
}

void unbound_trainer(const gen3_save *save, char *name, unsigned name_size, uint32_t *otid) {
    const uint8_t *s0 = gen3_section(save, 0);
    gen3_text_decode(s0, 7, name, name_size);
    if (otid) *otid = rd32(s0 + 0x0A);
}

// --- Decodifica record -----------------------------------------------------

static void unpack_ivs(uint32_t w, pk_mon *m) {
    for (int i = 0; i < 6; i++) m->ivs[i] = (uint8_t)((w >> (5 * i)) & 0x1F);
    m->is_egg = (w >> 30) & 1;
    m->hidden_ability = (w >> 31) & 1;
}

void unbound_decode_party(const uint8_t *rec, pk_mon *m) {
    memset(m, 0, sizeof(*m));
    memcpy(m->raw, rec, UNBOUND_PARTY_SIZE);
    m->format = PK_FMT_UNBOUND_PARTY;
    m->pid = rd32(rec + 0);
    m->otid = rd32(rec + 4);
    gen3_text_decode(rec + 8, 10, m->nickname, sizeof(m->nickname));
    gen3_text_decode(rec + 20, 7, m->ot_name, sizeof(m->ot_name));

    // 48 byte di dati non cifrati, ordine fisso: Crescita, Mosse, EV, Varie.
    const uint8_t *g = rec + 32, *a = rec + 44, *e = rec + 56, *x = rec + 68;
    m->species = rd16(g + 0);
    m->item = rd16(g + 2);
    m->exp = rd32(g + 4);
    m->pp_ups = g[8];
    m->friendship = g[9];
    m->ball = g[10];
    for (int i = 0; i < 4; i++) m->moves[i] = rd16(a + 2 * i);
    for (int i = 0; i < 6; i++) m->evs[i] = e[i];
    m->pokerus = x[0];
    m->met_location = x[1];
    unpack_ivs(rd32(x + 4), m);
    if (rec[19] & 0x04) m->is_egg = true;

    m->level = rec[84];
    m->present = m->species != 0;
}

void unbound_decode_box(const uint8_t *rec, pk_mon *m) {
    memset(m, 0, sizeof(*m));
    memcpy(m->raw, rec, UNBOUND_BOX_SIZE);
    m->format = PK_FMT_UNBOUND_BOX;
    m->pid = rd32(rec + 0);
    m->otid = rd32(rec + 4);
    gen3_text_decode(rec + 8, 10, m->nickname, sizeof(m->nickname));
    gen3_text_decode(rec + 20, 7, m->ot_name, sizeof(m->ot_name));
    m->species = rd16(rec + 28);
    m->item = rd16(rec + 30);
    m->exp = rd32(rec + 32);
    m->pp_ups = rec[36];
    m->friendship = rec[37];
    m->ball = rec[38];

    // 4 mosse da 10 bit impacchettate in 5 byte.
    uint64_t mv = 0;
    for (int i = 0; i < 5; i++) mv |= (uint64_t)rec[39 + i] << (8 * i);
    for (int i = 0; i < 4; i++) m->moves[i] = (uint16_t)((mv >> (10 * i)) & 0x3FF);

    for (int i = 0; i < 6; i++) m->evs[i] = rec[44 + i];
    m->pokerus = rec[50];
    m->met_location = rec[51];
    unpack_ivs(rd32(rec + 54), m);
    if (rec[19] & 0x04) m->is_egg = true;

    m->level = 0; // nei box c'e' solo l'esperienza: il livello va calcolato con la curva della specie
    m->present = m->species != 0;
}

// --- Accesso party / box ---------------------------------------------------

unsigned unbound_party_count(const gen3_save *save) {
    unsigned n = rd32(gen3_section(save, PARTY_SECTION) + PARTY_COUNT_OFFSET);
    return n > UNBOUND_PARTY_MAX ? UNBOUND_PARTY_MAX : n;
}

bool unbound_party_get(const gen3_save *save, unsigned index, pk_mon *out) {
    if (index >= unbound_party_count(save)) return false;
    const uint8_t *sec = gen3_section(save, PARTY_SECTION);
    unbound_decode_party(sec + PARTY_START + index * UNBOUND_PARTY_SIZE, out);
    return true;
}

bool unbound_box_get(const gen3_save *save, unsigned box, unsigned slot, pk_mon *out) {
    uint8_t rec[UNBOUND_BOX_SIZE];
    if (!unbound_box_raw(save, box, slot, rec)) return false;
    unbound_decode_box(rec, out);
    return true;
}
