// audio.h - musica e suoni della Pokefattoria con ndsp (fase 10).
//
// I WAV (PCM 16 bit mono) stanno in romfs:/audio e sono generati da tools/audio.py.
// ndsp ha bisogno di sdmc:/3ds/dspfirm.cdc (si crea con DSP1): se manca, l'app resta
// muta e funziona lo stesso. La musica gira sul canale 0 in loop, i suoni sui canali
// 1-3 a turno.
#pragma once

#include <stdbool.h>

typedef enum {
    SFX_COLLECT,    // raccolta
    SFX_SELL,       // vendita
    SFX_ORDER,      // ordine o contratto consegnato
    SFX_HATCH,      // uovo schiuso
    SFX_LEGEND,     // leggendario arrivato
    SFX_COUNT
} sfx_id;

bool audio_init(void);          // false = niente audio (manca il firmware del DSP)
void audio_exit(void);
bool audio_ok(void);
void audio_music(bool on);      // avvia o ferma il tema
void audio_play(sfx_id id);     // niente se i suoni sono spenti
void audio_set(bool music, bool sfx);
