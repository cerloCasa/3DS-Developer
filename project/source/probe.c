#include "probe.h"

#include <malloc.h>
#include <stdlib.h>
#include <string.h>

// --- Profilo del 3DS ------------------------------------------------------------

#define CFG_BLK_USERNAME 0x000A0000 // 0x1C byte: nome in UTF-16, fino a 10 caratteri
#define CFG_BLK_BIRTHDAY 0x000A0001 // 2 byte: mese, giorno

void probe_profile_read(probe_profile *p) {
    memset(p, 0, sizeof(*p));
    p->rc = cfguInit();
    if (R_FAILED(p->rc)) return;

    u16 name16[0x1C / 2 + 1];
    memset(name16, 0, sizeof(name16));
    Result rc = CFGU_GetConfigInfoBlk2(0x1C, CFG_BLK_USERNAME, name16);
    if (R_SUCCEEDED(rc)) {
        size_t len = 0;
        while (len < 0x1C / 2 && name16[len]) len++;
        ssize_t n = utf16_to_utf8((uint8_t *)p->name, name16, sizeof(p->name) - 1);
        if (n >= 0 && (size_t)n < sizeof(p->name)) p->name[n] = '\0';
        else p->name[sizeof(p->name) - 1] = '\0';
        p->ok = len > 0;
    } else {
        p->rc = rc;
    }

    u8 bd[2] = {0, 0};
    rc = CFGU_GetConfigInfoBlk2(sizeof(bd), CFG_BLK_BIRTHDAY, bd);
    if (R_SUCCEEDED(rc)) {
        p->month = bd[0];
        p->day = bd[1];
        p->birthday_ok = bd[0] >= 1 && bd[0] <= 12 && bd[1] >= 1 && bd[1] <= 31;
    } else {
        p->rc = rc;
    }

    rc = CFGU_GetSystemLanguage(&p->language);
    if (R_SUCCEEDED(rc)) p->lang_ok = true;
    else p->rc = rc;

    cfguExit();
}

// --- Accelerometro --------------------------------------------------------------

void probe_accel_start(probe_accel *a) {
    memset(a, 0, sizeof(*a));
    a->rc = HIDUSER_EnableAccelerometer();
    a->on = R_SUCCEEDED(a->rc);
    if (a->on) hidAccelRead(&a->last);
}

void probe_accel_update(probe_accel *a) {
    if (!a->on) return;
    accelVector v;
    hidAccelRead(&v);
    // Scuotimento = variazione fra due letture consecutive, smorzata nel tempo.
    // Le unita' grezze vanno tarate sulla console (circa 500 per 1 g).
    int d = abs(v.x - a->last.x) + abs(v.y - a->last.y) + abs(v.z - a->last.z);
    a->last = v;
    float hit = d / 600.0f;
    a->shake = a->shake * 0.92f + hit * 0.25f;
    if (a->shake > 1.0f) a->shake = 1.0f;
}

void probe_accel_stop(probe_accel *a) {
    if (a->on) HIDUSER_DisableAccelerometer();
    a->on = false;
}

// --- Microfono ------------------------------------------------------------------

#define MIC_BUF_SIZE 0x30000
#define MIC_WINDOW 512 // ~60 ms a 8 kHz

void probe_mic_start(probe_mic *m) {
    memset(m, 0, sizeof(*m));
    m->buf = memalign(0x1000, MIC_BUF_SIZE);
    if (!m->buf) {
        m->rc = -1;
        return;
    }
    m->rc = micInit(m->buf, MIC_BUF_SIZE);
    if (R_FAILED(m->rc)) {
        free(m->buf);
        m->buf = NULL;
        return;
    }
    m->data_size = micGetSampleDataSize();
    m->rc = MICU_StartSampling(MICU_ENCODING_PCM8_SIGNED, MICU_SAMPLE_RATE_8180, 0, m->data_size, true);
    if (R_FAILED(m->rc)) {
        micExit();
        free(m->buf);
        m->buf = NULL;
        return;
    }
    m->on = true;
}

void probe_mic_update(probe_mic *m) {
    if (!m->on || m->data_size < MIC_WINDOW) return;
    u32 end = micGetLastSampleOffset();
    if (end >= m->data_size) return;
    u32 sum = 0;
    for (u32 i = 0; i < MIC_WINDOW; i++) {
        u32 pos = (end + m->data_size - i) % m->data_size;
        s8 s = (s8)m->buf[pos];
        sum += s < 0 ? -s : s;
    }
    float lvl = (float)sum / MIC_WINDOW / 64.0f;
    if (lvl > 1.0f) lvl = 1.0f;
    // Sale subito, scende piano: il soffio si vede bene anche se e' irregolare.
    m->level = lvl > m->level ? lvl : m->level * 0.9f + lvl * 0.1f;
}

void probe_mic_stop(probe_mic *m) {
    if (m->on) {
        MICU_StopSampling();
        micExit();
    }
    free(m->buf);
    m->buf = NULL;
    m->on = false;
}

// --- Notifiche del menu HOME ----------------------------------------------------

void probe_news_start(probe_news *n) {
    memset(n, 0, sizeof(*n));
    n->rc_init = newsInit();
    n->on = R_SUCCEEDED(n->rc_init);
    if (n->on && R_FAILED(NEWS_GetTotalNotifications(&n->total))) n->total = 0;
}

static u32 to_utf16(u16 *out, size_t max, const char *s) {
    ssize_t n = utf8_to_utf16(out, (const uint8_t *)s, max - 1);
    if (n < 0) n = 0;
    if ((size_t)n > max - 1) n = max - 1;
    out[n] = 0;
    return (u32)n;
}

bool probe_news_send(probe_news *n, const char *title, const char *message) {
    if (!n->on) return false;
    // Limiti del servizio: titolo 32 caratteri, messaggio 0x1780 byte.
    static u16 t16[33], m16[512];
    u32 tl = to_utf16(t16, 33, title);
    u32 ml = to_utf16(m16, 512, message);
    n->rc_last = NEWS_AddNotification(t16, tl, m16, ml, NULL, 0, false);
    if (R_SUCCEEDED(n->rc_last)) n->sent++;
    if (R_FAILED(NEWS_GetTotalNotifications(&n->total))) n->total = 0;
    return R_SUCCEEDED(n->rc_last);
}

void probe_news_stop(probe_news *n) {
    if (n->on) newsExit();
    n->on = false;
}
