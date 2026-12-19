// probe.h - accesso all'hardware e ai servizi del 3DS che la Pokefattoria usa
// oltre a quelli della Pokebanca: profilo (cfg), accelerometro (hid),
// microfono (mic) e notifiche del menu HOME (news).
//
// Fase 1 della ROADMAP: servono a provare questi rischi da .cia con Luma3DS.
// Le stesse funzioni verranno poi usate da compleanno, minigiochi e notifiche.
#pragma once

#include <3ds.h>
#include <stdbool.h>

// --- Profilo del 3DS ------------------------------------------------------------

typedef struct {
    bool ok;            // nome letto
    char name[64];      // UTF-8 (massimo 10 caratteri sul 3DS)
    bool birthday_ok;   // compleanno impostato (mese e giorno validi)
    u8 month, day;      // 1-12, 1-31
    bool lang_ok;
    u8 language;        // CFG_LANGUAGE_*
    Result rc;          // ultimo errore, 0 se tutto bene
} probe_profile;

void probe_profile_read(probe_profile *p);

// --- Accelerometro --------------------------------------------------------------

typedef struct {
    bool on;
    Result rc;
    accelVector last;   // ultima lettura grezza
    float shake;        // intensita' dello scuotimento, 0..1, si smorza da sola
} probe_accel;

void probe_accel_start(probe_accel *a);
void probe_accel_update(probe_accel *a); // una volta per frame
void probe_accel_stop(probe_accel *a);

// --- Microfono ------------------------------------------------------------------
// Solo il volume medio degli ultimi campioni: nulla viene registrato o salvato.

typedef struct {
    bool on;
    Result rc;
    u8 *buf;
    u32 data_size;
    float level;        // volume, 0..1
} probe_mic;

void probe_mic_start(probe_mic *m);
void probe_mic_update(probe_mic *m); // una volta per frame
void probe_mic_stop(probe_mic *m);

// --- Notifiche del menu HOME ----------------------------------------------------

typedef struct {
    bool on;
    Result rc_init;
    Result rc_last;     // risultato dell'ultimo invio
    int sent;           // invii riusciti
    u32 total;          // notifiche presenti nel sistema (se leggibile)
} probe_news;

void probe_news_start(probe_news *n);
// Titolo e messaggio in UTF-8. true se il sistema ha accettato la notifica.
bool probe_news_send(probe_news *n, const char *title, const char *message);
void probe_news_stop(probe_news *n);
