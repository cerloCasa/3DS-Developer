// audio.c - musica e suoni con ndsp (vedi audio.h).
#include "audio.h"

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MUSIC_CH 0
#define SFX_FIRST 1
#define SFX_CHANNELS 3

typedef struct {
    s16 *data;          // in memoria lineare (la legge il DSP)
    u32 samples;
    u32 rate;
    ndspWaveBuf wb;     // solo per la musica
} clip;

static bool g_ok, g_music_on = true, g_sfx_on = true, g_playing;
static clip g_music, g_sfx[SFX_COUNT];
static ndspWaveBuf g_chwb[SFX_CHANNELS]; // un buffer per canale: lo stesso suono puo' sovrapporsi
static unsigned g_next;

static const char *const SFX_FILES[SFX_COUNT] = {"raccolta", "vendita", "ordine", "schiusa", "leggendario"};

static u32 rd32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u16 rd16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }

// WAV PCM 16 bit mono: si cercano i blocchi "fmt " e "data".
static bool load_wav(const char *path, clip *c) {
    memset(c, 0, sizeof(*c));
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    u8 hdr[12];
    bool ok = fread(hdr, 1, 12, fp) == 12 && !memcmp(hdr, "RIFF", 4) && !memcmp(hdr + 8, "WAVE", 4);
    u32 rate = 0;
    while (ok) {
        u8 ch[8];
        if (fread(ch, 1, 8, fp) != 8) {
            ok = false;
            break;
        }
        u32 len = rd32(ch + 4);
        if (!memcmp(ch, "fmt ", 4)) {
            u8 f[16];
            if (len < 16 || fread(f, 1, 16, fp) != 16) {
                ok = false;
                break;
            }
            if (rd16(f) != 1 || rd16(f + 2) != 1 || rd16(f + 14) != 16) ok = false; // PCM, mono, 16 bit
            rate = rd32(f + 4);
            fseek(fp, (long)(len - 16 + (len & 1)), SEEK_CUR);
        } else if (!memcmp(ch, "data", 4)) {
            if (!rate || !len) {
                ok = false;
                break;
            }
            c->data = linearAlloc(len);
            if (!c->data || fread(c->data, 1, len, fp) != len) {
                ok = false;
                break;
            }
            DSP_FlushDataCache(c->data, len);
            c->samples = len / 2;
            c->rate = rate;
            break;
        } else {
            fseek(fp, (long)(len + (len & 1)), SEEK_CUR);
        }
    }
    fclose(fp);
    if (!ok && c->data) {
        linearFree(c->data);
        c->data = NULL;
    }
    return ok && c->data;
}

static void setup_channel(int ch, u32 rate, float vol) {
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, (float)rate);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    float mix[12] = {0};
    mix[0] = mix[1] = vol;
    ndspChnSetMix(ch, mix);
}

bool audio_init(void) {
    if (R_FAILED(ndspInit())) return false; // manca sdmc:/3ds/dspfirm.cdc
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    load_wav("romfs:/audio/musica.wav", &g_music);
    char path[64];
    for (unsigned k = 0; k < SFX_COUNT; k++) {
        snprintf(path, sizeof(path), "romfs:/audio/%s.wav", SFX_FILES[k]);
        load_wav(path, &g_sfx[k]);
    }
    g_ok = true;
    return true;
}

bool audio_ok(void) { return g_ok; }

void audio_exit(void) {
    if (!g_ok) return;
    for (int ch = 0; ch < SFX_FIRST + SFX_CHANNELS; ch++) ndspChnWaveBufClear(ch);
    ndspExit();
    if (g_music.data) linearFree(g_music.data);
    for (unsigned k = 0; k < SFX_COUNT; k++)
        if (g_sfx[k].data) linearFree(g_sfx[k].data);
    memset(&g_music, 0, sizeof(g_music));
    memset(g_sfx, 0, sizeof(g_sfx));
    g_ok = g_playing = false;
}

void audio_music(bool on) {
    if (!g_ok || !g_music.data) return;
    on = on && g_music_on;
    if (on == g_playing) return;
    if (on) {
        setup_channel(MUSIC_CH, g_music.rate, 0.55f);
        memset(&g_music.wb, 0, sizeof(g_music.wb));
        g_music.wb.data_vaddr = g_music.data;
        g_music.wb.nsamples = g_music.samples;
        g_music.wb.looping = true;
        ndspChnWaveBufAdd(MUSIC_CH, &g_music.wb);
    } else {
        ndspChnWaveBufClear(MUSIC_CH);
    }
    g_playing = on;
}

void audio_play(sfx_id id) {
    if (!g_ok || !g_sfx_on || id >= SFX_COUNT || !g_sfx[id].data) return;
    unsigned k = g_next++ % SFX_CHANNELS;
    int ch = SFX_FIRST + (int)k;
    ndspChnWaveBufClear(ch);
    setup_channel(ch, g_sfx[id].rate, 0.9f);
    ndspWaveBuf *wb = &g_chwb[k];
    memset(wb, 0, sizeof(*wb));
    wb->data_vaddr = g_sfx[id].data;
    wb->nsamples = g_sfx[id].samples;
    ndspChnWaveBufAdd(ch, wb);
}

void audio_set(bool music, bool sfx) {
    g_sfx_on = sfx;
    if (music != g_music_on) {
        g_music_on = music;
        if (!music) {
            if (g_ok && g_playing) ndspChnWaveBufClear(MUSIC_CH);
            g_playing = false;
        } else {
            audio_music(true);
        }
    }
}
