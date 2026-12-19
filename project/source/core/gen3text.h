// gen3text.h - conversione del testo Gen3 (tabella caratteri occidentale) in UTF-8.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Decodifica al massimo `len` byte (si ferma a 0xFF) in `out` UTF-8 terminato da \0.
void gen3_text_decode(const uint8_t *src, size_t len, char *out, size_t out_size);
