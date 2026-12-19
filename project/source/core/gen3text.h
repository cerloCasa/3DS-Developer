// gen3text.h - conversione del testo Gen3 (tabella caratteri occidentale) in UTF-8.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Decodifica al massimo `len` byte (si ferma a 0xFF) in `out` UTF-8 terminato da \0.
void gen3_text_decode(const uint8_t *src, size_t len, char *out, size_t out_size);

// Codifica UTF-8 nel set Gen3 occidentale: al massimo `max` caratteri, il resto
// di `out` (max byte) riempito con 0xFF. false se un carattere non esiste nel
// set o se il testo e' piu' lungo di `max`: in quel caso `out` non e' valido.
bool gen3_text_encode(const char *utf8, uint8_t *out, size_t max);
