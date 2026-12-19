#include "gen3text.h"

#include <string.h>

// Caratteri Gen3 (versione occidentale). NULL = non mappato -> '?'.
static const char *const CHARMAP[256] = {
    [0x00] = " ",
    [0x01] = "À", [0x02] = "Á", [0x03] = "Â", [0x04] = "Ç", [0x05] = "È", [0x06] = "É",
    [0x07] = "Ê", [0x08] = "Ë", [0x09] = "Ì", [0x0B] = "Î", [0x0C] = "Ï", [0x0D] = "Ò",
    [0x0E] = "Ó", [0x0F] = "Ô", [0x10] = "Œ", [0x11] = "Ù", [0x12] = "Ú", [0x13] = "Û",
    [0x14] = "Ñ", [0x15] = "ß", [0x16] = "à", [0x17] = "á", [0x19] = "ç", [0x1A] = "è",
    [0x1B] = "é", [0x1C] = "ê", [0x1D] = "ë", [0x1E] = "ì", [0x20] = "î", [0x21] = "ï",
    [0x22] = "ò", [0x23] = "ó", [0x24] = "ô", [0x25] = "œ", [0x26] = "ù", [0x27] = "ú",
    [0x28] = "û", [0x29] = "ñ", [0x2A] = "º", [0x2B] = "ª", [0x2D] = "&", [0x2E] = "+",
    [0x35] = "=", [0x36] = ";", [0x51] = "¿", [0x52] = "¡", [0x5A] = "Í", [0x5B] = "%",
    [0x5C] = "(", [0x5D] = ")", [0x68] = "â", [0x6F] = "í", [0x85] = "<", [0x86] = ">",
    [0xA1] = "0", [0xA2] = "1", [0xA3] = "2", [0xA4] = "3", [0xA5] = "4",
    [0xA6] = "5", [0xA7] = "6", [0xA8] = "7", [0xA9] = "8", [0xAA] = "9",
    [0xAB] = "!", [0xAC] = "?", [0xAD] = ".", [0xAE] = "-", [0xAF] = "·",
    [0xB0] = "…", [0xB1] = "“", [0xB2] = "”", [0xB3] = "‘", [0xB4] = "'",
    [0xB5] = "♂", [0xB6] = "♀", [0xB7] = "$", [0xB8] = ",", [0xB9] = "×", [0xBA] = "/",
    [0xEF] = "▶", [0xF0] = ":", [0xF1] = "Ä", [0xF2] = "Ö", [0xF3] = "Ü",
    [0xF4] = "ä", [0xF5] = "ö", [0xF6] = "ü",
};

void gen3_text_decode(const uint8_t *src, size_t len, char *out, size_t out_size) {
    size_t o = 0;
    if (out_size == 0) return;
    for (size_t i = 0; i < len && src[i] != 0xFF; i++) {
        uint8_t c = src[i];
        char buf[2] = {0, 0};
        const char *s;
        if (c >= 0xBB && c <= 0xD4) {
            buf[0] = (char)('A' + (c - 0xBB));
            s = buf;
        } else if (c >= 0xD5 && c <= 0xEE) {
            buf[0] = (char)('a' + (c - 0xD5));
            s = buf;
        } else {
            s = CHARMAP[c] ? CHARMAP[c] : "?";
        }
        size_t n = strlen(s);
        if (o + n >= out_size) break;
        memcpy(out + o, s, n);
        o += n;
    }
    out[o] = '\0';
}

bool gen3_text_encode(const char *utf8, uint8_t *out, size_t max) {
    size_t o = 0;
    memset(out, 0xFF, max);
    const char *p = utf8;
    while (*p) {
        if (o >= max) return false;
        int code = -1;
        size_t used = 0;
        if (*p >= 'A' && *p <= 'Z') {
            code = 0xBB + (*p - 'A');
            used = 1;
        } else if (*p >= 'a' && *p <= 'z') {
            code = 0xD5 + (*p - 'a');
            used = 1;
        } else {
            // Il carattere piu' lungo della tabella che combacia (UTF-8 fino a 3 byte).
            for (int c = 0; c < 256; c++) {
                const char *s = CHARMAP[c];
                if (!s) continue;
                size_t n = strlen(s);
                if (n > used && !strncmp(p, s, n)) {
                    code = c;
                    used = n;
                }
            }
        }
        if (code < 0) return false;
        out[o++] = (uint8_t)code;
        p += used;
    }
    return true;
}
