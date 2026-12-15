#include "gbarom.h"

#include <stdlib.h>
#include <string.h>

#include "bytes.h"
#include "gen3text.h"
#include "pk.h"

// --- Profili ---------------------------------------------------------------
// Posizioni delle tabelle per ogni versione supportata. Per Unbound 2.1.1.1
// le tabelle grafiche seguono il registro di PUSE (MIT); mosse, tipi,
// evoluzioni e mosse per livello sono state individuate e verificate sulla ROM.

struct gbarom_profile {
    const char *name;
    long rom_size;
    unsigned species_count;
    // Indirizzi (nella ROM) dei puntatori alle tabelle grafiche.
    long gfx_front, gfx_normal_pal, gfx_shiny_pal, gfx_icons, gfx_icon_index, gfx_icon_pals;
    long moves;      unsigned move_size, move_count;
    long move_descs; // puntatori al testo, indicizzati per mossa (0 = "No move information.")
    long base_stats; unsigned base_stats_size;
    long evolutions;
    long learnsets;  // tabella di puntatori, voci (u16 mossa, u8 livello) chiuse da 00 00 FF
    long egg_nickname; // testo usato da CreateEgg di CFRU per il nome dell'uovo
};

static const gbarom_profile PROFILES[] = {
    {
        .name = "Pokemon Unbound 2.1.1.1",
        .rom_size = 32 * 1024 * 1024,
        .species_count = 1268,
        .gfx_front = 296, .gfx_normal_pal = 304, .gfx_shiny_pal = 308,
        .gfx_icons = 312, .gfx_icon_index = 316, .gfx_icon_pals = 320,
        .moves = 0xA769AF, .move_size = 12, .move_count = 922, // la tabella a 0x900000 e' una copia vecchia ferma alla mossa 677
        .move_descs = 0x99F190,
        .base_stats = 0x19E0C9C, .base_stats_size = 28,
        .evolutions = 0x19F3A7A,
        .learnsets = 0x1A2457C,
        .egg_nickname = 0x25F83E,
    },
};

#define EVO_ENTRY_SIZE 8
#define EVO_STRIDE (GBAROM_EVOS_MAX * EVO_ENTRY_SIZE)

// --- Lettura ---------------------------------------------------------------

static bool rd(const gbarom *rom, long off, void *dst, size_t len) {
    if (off < 0 || off + (long)len > rom->size) return false;
    if (fseek(rom->f, off, SEEK_SET) != 0) return false;
    return fread(dst, 1, len, rom->f) == len;
}

// Legge un puntatore GBA (0x08xxxxxx) e lo converte in offset nel file.
static long rd_ptr(const gbarom *rom, long off) {
    uint8_t b[4];
    if (!rd(rom, off, b, 4)) return -1;
    uint32_t v = rd32(b);
    if (v < 0x08000000 || v >= 0x0A000000) return -1;
    return (long)(v - 0x08000000);
}

// Controlli sul contenuto: la ROM deve avere i dati attesi nei punti del profilo.
static bool profile_matches(const gbarom *rom, const gbarom_profile *p) {
    if (rom->size != p->rom_size) return false;
    gbarom tmp = *rom;
    tmp.profile = p;
    uint8_t b[8];
    // Mossa 1 (Pound): effetto 0, potenza 40, Normale, precisione 100, 35 PP.
    static const uint8_t pound[5] = {0x00, 40, 0, 100, 35};
    if (!rd(&tmp, p->moves + p->move_size, b, 5) || memcmp(b, pound, 5) != 0) return false;
    // Specie 1 (Bulbasaur): statistiche 45/49/49/45/65/65, tipi Erba/Veleno.
    static const uint8_t bulba[8] = {45, 49, 49, 45, 65, 65, 12, 3};
    if (!rd(&tmp, p->base_stats + p->base_stats_size, b, 8) || memcmp(b, bulba, 8) != 0) return false;
    // Bulbasaur si evolve in Ivysaur (2) al livello 16.
    static const uint8_t evo[6] = {4, 0, 16, 0, 2, 0};
    if (!rd(&tmp, p->evolutions + EVO_STRIDE, b, 6) || memcmp(b, evo, 6) != 0) return false;
    // Le tabelle grafiche e delle mosse per livello devono puntare dentro la ROM.
    if (rd_ptr(&tmp, p->gfx_front) < 0 || rd_ptr(&tmp, p->gfx_icons) < 0) return false;
    if (rd_ptr(&tmp, p->learnsets + 4) < 0) return false;
    return true;
}

bool gbarom_open(gbarom *rom, const char *path) {
    memset(rom, 0, sizeof(*rom));
    rom->f = fopen(path, "rb");
    if (!rom->f) return false;
    // Buffer piccolo: le letture sono brevi e sparse, ma le tabelle si scorrono in sequenza.
    setvbuf(rom->f, NULL, _IOFBF, 4096);
    fseek(rom->f, 0, SEEK_END);
    rom->size = ftell(rom->f);
    for (size_t i = 0; i < sizeof(PROFILES) / sizeof(PROFILES[0]); i++) {
        if (profile_matches(rom, &PROFILES[i])) {
            rom->profile = &PROFILES[i];
            return true;
        }
    }
    gbarom_close(rom);
    return false;
}

void gbarom_close(gbarom *rom) {
    if (rom->f) fclose(rom->f);
    memset(rom, 0, sizeof(*rom));
}

const char *gbarom_profile_name(const gbarom *rom) {
    return rom->profile ? rom->profile->name : "";
}

// --- Dati ------------------------------------------------------------------

bool gbarom_move_info(const gbarom *rom, unsigned move, gbarom_move *out) {
    const gbarom_profile *p = rom->profile;
    uint8_t e[12];
    if (!p || move == 0 || move >= p->move_count) return false;
    if (!rd(rom, p->moves + (long)move * p->move_size, e, sizeof(e))) return false;
    if (e[2] == 0xFF) return false; // voce non usata
    out->power = e[1];
    out->type = e[2];
    out->accuracy = e[3];
    out->pp = e[4];
    out->priority = (int8_t)e[7];
    out->category = e[10];
    return true;
}

bool gbarom_move_desc(const gbarom *rom, unsigned move, char *out, unsigned out_size) {
    const gbarom_profile *p = rom->profile;
    if (out_size) out[0] = '\0';
    if (!p || !p->move_descs || move == 0 || move >= p->move_count || out_size == 0) return false;
    long off = rd_ptr(rom, p->move_descs + (long)move * 4);
    if (off < 0) return false;
    uint8_t raw[256];
    size_t n = sizeof(raw);
    if (off + (long)n > rom->size) n = (size_t)(rom->size - off);
    if (!rd(rom, off, raw, n)) return false;
    // 0xFE e' l'a capo del gioco: lo si toglie qui e si va a capo dove serve a chi disegna.
    for (size_t i = 0; i < n && raw[i] != 0xFF; i++)
        if (raw[i] == 0xFE) raw[i] = 0x00;
    gen3_text_decode(raw, n, out, out_size);
    // Spazi doppi (a capo dopo uno spazio) e in coda.
    char *w = out;
    for (const char *r = out; *r; r++)
        if (*r != ' ' || (w > out && w[-1] != ' ')) *w++ = *r;
    while (w > out && w[-1] == ' ') w--;
    *w = '\0';
    // Le mosse senza testo (Z, Max...) puntano a "-".
    return strlen(out) > 2;
}

bool gbarom_species_types(const gbarom *rom, unsigned species, uint8_t types[2]) {
    const gbarom_profile *p = rom->profile;
    if (!p || species == 0 || species >= p->species_count) return false;
    return rd(rom, p->base_stats + (long)species * p->base_stats_size + 6, types, 2);
}

unsigned gbarom_evolutions(const gbarom *rom, unsigned species, gbarom_evo out[GBAROM_EVOS_MAX]) {
    const gbarom_profile *p = rom->profile;
    uint8_t raw[EVO_STRIDE];
    if (!p || species == 0 || species >= p->species_count) return 0;
    if (!rd(rom, p->evolutions + (long)species * EVO_STRIDE, raw, sizeof(raw))) return 0;
    unsigned n = 0;
    for (unsigned k = 0; k < GBAROM_EVOS_MAX; k++) {
        const uint8_t *e = raw + k * EVO_ENTRY_SIZE;
        gbarom_evo ev = {rd16(e), rd16(e + 2), rd16(e + 4), rd16(e + 6)};
        // Vuota, mega/gigamax (>= 0xFD) o "forma di se' stesso".
        if (ev.method == 0 || ev.method >= 0xFD || ev.target == 0 || ev.target == species ||
            ev.target >= p->species_count)
            continue;
        out[n++] = ev;
    }
    return n;
}

unsigned gbarom_special_forms(const gbarom *rom, unsigned species, uint16_t *out, unsigned max) {
    const gbarom_profile *p = rom->profile;
    uint8_t raw[EVO_STRIDE];
    if (!p || species == 0 || species >= p->species_count) return 0;
    if (!rd(rom, p->evolutions + (long)species * EVO_STRIDE, raw, sizeof(raw))) return 0;
    unsigned n = 0;
    for (unsigned k = 0; k < GBAROM_EVOS_MAX && n < max; k++) {
        const uint8_t *e = raw + k * EVO_ENTRY_SIZE;
        uint16_t method = rd16(e), target = rd16(e + 4);
        if (method >= 0xFD && target && target != species && target < p->species_count) out[n++] = target;
    }
    return n;
}

unsigned gbarom_learnset(const gbarom *rom, unsigned species, gbarom_learn *out, unsigned max) {
    const gbarom_profile *p = rom->profile;
    if (!p || species == 0 || species >= p->species_count) return 0;
    long q = rd_ptr(rom, p->learnsets + (long)species * 4);
    if (q < 0) return 0;
    uint8_t buf[3 * 64];
    unsigned n = 0;
    while (n < max) {
        size_t chunk = sizeof(buf);
        if (q + (long)chunk > rom->size) chunk = (size_t)(rom->size - q);
        if (chunk < 3 || !rd(rom, q, buf, chunk)) break;
        for (size_t i = 0; i + 3 <= chunk && n < max; i += 3) {
            uint16_t mv = rd16(buf + i);
            uint8_t lv = buf[i + 2];
            if (mv == 0 && lv == 0xFF) return n;
            out[n].move = mv;
            out[n].level = lv;
            n++;
        }
        q += (long)(chunk / 3 * 3);
    }
    return n;
}

bool gbarom_species_breeding(const gbarom *rom, unsigned species, gbarom_breeding *out) {
    const gbarom_profile *p = rom->profile;
    uint8_t b[28];
    if (!p || species == 0 || species >= p->species_count || p->base_stats_size < 22) return false;
    if (!rd(rom, p->base_stats + (long)species * p->base_stats_size, b, sizeof(b))) return false;
    memcpy(out->base, b, 6);
    out->gender = b[16];
    out->egg_cycles = b[17];
    out->growth = b[19];
    out->egg_groups[0] = b[20];
    out->egg_groups[1] = b[21];
    return true;
}

bool gbarom_egg_nickname(const gbarom *rom, uint8_t out[10]) {
    const gbarom_profile *p = rom->profile;
    if (!p || !p->egg_nickname || !rd(rom, p->egg_nickname, out, 10)) return false;
    // Dopo il terminatore il gioco copia byte qualsiasi: meglio riempire con 0xFF.
    bool end = false;
    for (int i = 0; i < 10; i++) {
        if (end) out[i] = 0xFF;
        else if (out[i] == 0xFF) end = true;
    }
    return end && out[0] != 0xFF;
}

// --- Grafica ---------------------------------------------------------------

// LZ77 del BIOS GBA (tipo 0x10). Decomprime al massimo out_max byte.
static size_t lz77(const uint8_t *src, size_t src_len, uint8_t *out, size_t out_max) {
    if (src_len < 4) return 0;
    size_t size = src[1] | (src[2] << 8) | ((size_t)src[3] << 16);
    if (size > out_max) size = out_max;
    size_t o = 0, pos = 4;
    while (o < size) {
        if (pos >= src_len) return 0;
        uint8_t flags = src[pos++];
        for (int bit = 7; bit >= 0 && o < size; bit--) {
            if (flags & (1 << bit)) {
                if (pos + 2 > src_len) return 0;
                uint8_t a = src[pos], b = src[pos + 1];
                pos += 2;
                size_t n = (size_t)(a >> 4) + 3, dist = (size_t)(((a & 15) << 8) | b) + 1;
                if (dist > o) return 0;
                while (n-- && o < size) {
                    out[o] = out[o - dist];
                    o++;
                }
            } else {
                if (pos >= src_len) return 0;
                out[o++] = src[pos++];
            }
        }
    }
    return o;
}

// Legge e decomprime una risorsa LZ77 a partire da `off`.
static size_t rd_lz(const gbarom *rom, long off, uint8_t *out, size_t out_max) {
    size_t cap = out_max + out_max / 8 + 64; // caso peggiore della compressione
    if (off + (long)cap > rom->size) cap = (size_t)(rom->size - off);
    uint8_t *tmp = malloc(cap);
    if (!tmp) return 0;
    size_t n = rd(rom, off, tmp, cap) ? lz77(tmp, cap, out, out_max) : 0;
    free(tmp);
    return n;
}

static uint32_t bgr555_to_rgba(uint16_t c, bool transparent) {
    uint32_t r = (c & 31) * 255 / 31, g = ((c >> 5) & 31) * 255 / 31, b = ((c >> 10) & 31) * 255 / 31;
    return (r << 24) | (g << 16) | (b << 8) | (transparent ? 0 : 0xFF);
}

// Grafica 4bpp a tile 8x8 -> RGBA. Il colore 0 della palette e' trasparente.
static void tiles_to_rgba(const uint8_t *tiles, const uint8_t *pal, unsigned w, unsigned h, uint32_t *rgba) {
    uint32_t colors[16];
    for (int i = 0; i < 16; i++) colors[i] = bgr555_to_rgba(rd16(pal + i * 2), i == 0);
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
            unsigned p = ((y / 8) * (w / 8) + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2;
            rgba[y * w + x] = colors[(tiles[p] >> (4 * (x % 2))) & 15];
        }
}

bool gbarom_front(const gbarom *rom, unsigned species, bool shiny, uint32_t rgba[64 * 64]) {
    const gbarom_profile *p = rom->profile;
    if (!p || species >= p->species_count) return false;
    long front_table = rd_ptr(rom, p->gfx_front);
    long pal_table = rd_ptr(rom, shiny ? p->gfx_shiny_pal : p->gfx_normal_pal);
    if (front_table < 0 || pal_table < 0) return false;
    long tiles_off = rd_ptr(rom, front_table + (long)species * 8);
    long pal_off = rd_ptr(rom, pal_table + (long)species * 8);
    if (tiles_off < 0 || pal_off < 0) return false;

    static uint8_t tiles[2048];
    uint8_t pal[32];
    if (rd_lz(rom, tiles_off, tiles, sizeof(tiles)) != sizeof(tiles)) return false;
    if (rd_lz(rom, pal_off, pal, sizeof(pal)) != sizeof(pal)) return false;
    tiles_to_rgba(tiles, pal, 64, 64, rgba);
    return true;
}

bool gbarom_icon(const gbarom *rom, unsigned species, uint32_t rgba[32 * 32]) {
    const gbarom_profile *p = rom->profile;
    if (!p || species >= p->species_count) return false;
    long icons = rd_ptr(rom, p->gfx_icons);
    long index_table = rd_ptr(rom, p->gfx_icon_index);
    long pals = rd_ptr(rom, p->gfx_icon_pals);
    if (icons < 0 || index_table < 0 || pals < 0) return false;
    long tiles_off = rd_ptr(rom, icons + (long)species * 4);
    uint8_t idx;
    if (tiles_off < 0 || !rd(rom, index_table + species, &idx, 1) || idx >= 6) return false;
    long pal_off = rd_ptr(rom, pals + (long)idx * 8);
    uint8_t tiles[512], pal[32];
    if (pal_off < 0 || !rd(rom, tiles_off, tiles, sizeof(tiles)) || !rd(rom, pal_off, pal, sizeof(pal)))
        return false;
    tiles_to_rgba(tiles, pal, 32, 32, rgba); // primo fotogramma dell'animazione
    return true;
}

// --- Testi -----------------------------------------------------------------

void gbarom_evo_text(const gbarom_evo *e, const char *item_name, const char *move_name,
                     char *out, unsigned out_size) {
    const char *item = item_name ? item_name : "Strumento";
    const char *female = e->extra == 254 ? " (femmina)" : "";
    switch (e->method) {
    case 1: snprintf(out, out_size, "Amicizia"); break;
    case 2: snprintf(out, out_size, "Amicizia (giorno)"); break;
    case 3: snprintf(out, out_size, "Amicizia (notte)"); break;
    case 4: snprintf(out, out_size, "Lv %u", e->param); break;
    case 5: snprintf(out, out_size, "Scambio"); break;
    case 6: snprintf(out, out_size, "Scambio con %s", item); break;
    case 7: snprintf(out, out_size, "%s%s", item, female); break;
    case 17: snprintf(out, out_size, "Mossa %s", pk_type_name((uint8_t)e->param)); break;
    case 20: snprintf(out, out_size, "Lv %u (maschio)", e->param); break;
    case 21: snprintf(out, out_size, "Lv %u (femmina)", e->param); break;
    case 22: snprintf(out, out_size, "Lv %u (notte)", e->param); break;
    case 23: snprintf(out, out_size, "Lv %u (giorno)", e->param); break;
    case 26: snprintf(out, out_size, "Conosce %s", move_name ? move_name : "una mossa"); break;
    case 34: snprintf(out, out_size, "%s (luogo)", item); break;
    default: snprintf(out, out_size, "Condizione speciale"); break;
    }
}
