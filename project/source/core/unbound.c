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
    if (slot >= UNBOUND_BOX_SLOTS) return false;
    if (box == UNBOUND_PRESET_BOX) {
        const uint8_t *sec = gen3_section(save, PRESET_SECTION);
        memcpy(rec, sec + PRESET_START + slot * UNBOUND_BOX_SIZE, UNBOUND_BOX_SIZE);
    } else if (box < UNBOUND_BOX_COUNT) {
        size_t off = (size_t)(box * UNBOUND_BOX_SLOTS + slot) * UNBOUND_BOX_SIZE;
        if (!pc_stream_read(save, off, rec, UNBOUND_BOX_SIZE)) return false;
    } else {
        return false;
    }
    unbound_decode_box(rec, out);
    return true;
}
