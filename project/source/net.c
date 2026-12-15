#include "net.h"

#include <3ds.h>
#include <curl/curl.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SOC_ALIGN      0x1000
#define SOC_BUFFERSIZE 0x100000
#define CA_FILE        "romfs:/cacert.pem"
#define TIMEOUT_S      20L

static u32 *g_soc_buf;
static char g_userpwd[160];
static bool g_has_cred;

bool net_init(void) {
    g_soc_buf = memalign(SOC_ALIGN, SOC_BUFFERSIZE);
    if (!g_soc_buf) return false;
    if (R_FAILED(socInit(g_soc_buf, SOC_BUFFERSIZE))) {
        free(g_soc_buf);
        g_soc_buf = NULL;
        return false;
    }
    return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
}

void net_exit(void) {
    curl_global_cleanup();
    if (g_soc_buf) {
        socExit();
        free(g_soc_buf);
        g_soc_buf = NULL;
    }
}

void net_set_credenziali(const char *username, const char *password) {
    if (!username || !password) {
        memset(g_userpwd, 0, sizeof(g_userpwd));
        g_has_cred = false;
        return;
    }
    snprintf(g_userpwd, sizeof(g_userpwd), "%s:%s", username, password);
    g_has_cred = true;
}

// --- Buffer di risposta ------------------------------------------------------

typedef struct {
    char *data;
    size_t len, cap;
} buffer;

static size_t on_write(char *ptr, size_t size, size_t n, void *ud) {
    buffer *b = ud;
    size_t add = size * n;
    if (b->len + add + 1 > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 16384;
        while (cap < b->len + add + 1) cap *= 2;
        char *d = realloc(b->data, cap);
        if (!d) return 0;
        b->data = d;
        b->cap = cap;
    }
    memcpy(b->data + b->len, ptr, add);
    b->len += add;
    b->data[b->len] = 0;
    return add;
}

static api_esito errore(const char *codice, const char *messaggio, long http) {
    api_esito e = {.ok = false, .http = http};
    snprintf(e.codice, sizeof(e.codice), "%s", codice);
    snprintf(e.messaggio, sizeof(e.messaggio), "%s", messaggio);
    return e;
}

// Messaggio per l'utente dagli errori di curl piu' comuni sul 3DS.
static const char *messaggio_curl(CURLcode c) {
    switch (c) {
    case CURLE_COULDNT_RESOLVE_HOST:
    case CURLE_COULDNT_CONNECT:
        return "Il server non e' raggiungibile. Controlla il Wi-Fi.";
    case CURLE_OPERATION_TIMEDOUT:
        return "Il server non ha risposto in tempo.";
    case CURLE_PEER_FAILED_VERIFICATION:
    case CURLE_SSL_CACERT_BADFILE:
        return "Certificato del sito non valido. Controlla data e ora della console.";
    case CURLE_SSL_CONNECT_ERROR:
        return "Connessione sicura non riuscita. Controlla data e ora della console.";
    default:
        return curl_easy_strerror(c);
    }
}

static api_esito richiesta(const char *metodo, const char *percorso, json_t *body, json_t **out) {
    if (out) *out = NULL;

    char url[512];
    snprintf(url, sizeof(url), "%s%s", API_BASE, percorso);

    CURL *h = curl_easy_init();
    if (!h) return errore("RETE", "Rete non disponibile.", 0);

    char *corpo = body ? json_dumps(body, JSON_COMPACT) : NULL;
    struct curl_slist *headers = curl_slist_append(NULL, "Accept: application/json");
    if (corpo) headers = curl_slist_append(headers, "Content-Type: application/json");

    buffer b = {0};
    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_CUSTOMREQUEST, metodo);
    curl_easy_setopt(h, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(h, CURLOPT_USERAGENT, "FantaVincenzo-3DS/" APP_VERSION);
    curl_easy_setopt(h, CURLOPT_CAINFO, CA_FILE);
    curl_easy_setopt(h, CURLOPT_TIMEOUT, TIMEOUT_S);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, on_write);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &b);
    if (g_has_cred) {
        curl_easy_setopt(h, CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
        curl_easy_setopt(h, CURLOPT_USERPWD, g_userpwd);
    }
    if (corpo) curl_easy_setopt(h, CURLOPT_POSTFIELDS, corpo);

    CURLcode c = curl_easy_perform(h);
    long http = 0;
    curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &http);
    curl_easy_cleanup(h);
    curl_slist_free_all(headers);
    free(corpo);

    if (c != CURLE_OK) {
        free(b.data);
        return errore(c == CURLE_OPERATION_TIMEDOUT ? "TEMPO_SCADUTO" : "RETE", messaggio_curl(c), 0);
    }

    json_error_t jerr;
    json_t *root = b.data ? json_loadb(b.data, b.len, 0, &jerr) : NULL;
    free(b.data);
    if (!json_is_object(root)) {
        json_decref(root);
        char m[96];
        snprintf(m, sizeof(m), "Risposta non valida dal server (HTTP %ld).", http);
        return errore("RISPOSTA_NON_VALIDA", m, http);
    }

    if (!json_is_true(json_object_get(root, "stato"))) {
        api_esito e = errore(js(root, "codice"), js(root, "errore"), http);
        if (!e.codice[0]) snprintf(e.codice, sizeof(e.codice), "HTTP_%ld", http);
        if (!e.messaggio[0]) snprintf(e.messaggio, sizeof(e.messaggio), "Errore del server (HTTP %ld).", http);
        // Il primo dettaglio (campo o slot non valido) aiuta a capire cosa correggere.
        json_t *det = ja(root, "dettagli");
        json_t *d0 = det && json_array_size(det) ? json_array_get(det, 0) : NULL;
        if (json_is_object(d0) && *js(d0, "motivo")) {
            size_t l = strlen(e.messaggio);
            if (!jnull(d0, "slot"))
                snprintf(e.messaggio + l, sizeof(e.messaggio) - l, " (slot %lld: %s)", ji(d0, "slot"), js(d0, "motivo"));
            else if (*js(d0, "campo"))
                snprintf(e.messaggio + l, sizeof(e.messaggio) - l, " (%s: %s)", js(d0, "campo"), js(d0, "motivo"));
            else
                snprintf(e.messaggio + l, sizeof(e.messaggio) - l, " (%s)", js(d0, "motivo"));
        }
        json_decref(root);
        return e;
    }

    api_esito ok = {.ok = true, .http = http};
    if (out) *out = root;
    else json_decref(root);
    return ok;
}

api_esito api_get(const char *percorso, json_t **out) { return richiesta("GET", percorso, NULL, out); }

api_esito api_send(const char *metodo, const char *percorso, json_t *body, json_t **out) {
    return richiesta(metodo, percorso, body, out);
}

// --- JSON --------------------------------------------------------------------

const char *js(json_t *o, const char *k) {
    const char *s = json_string_value(json_object_get(o, k));
    return s ? s : "";
}

long long ji(json_t *o, const char *k) {
    json_t *v = json_object_get(o, k);
    return json_is_integer(v) ? json_integer_value(v) : (long long)json_number_value(v);
}

double jd(json_t *o, const char *k) { return json_number_value(json_object_get(o, k)); }

bool jnull(json_t *o, const char *k) {
    json_t *v = json_object_get(o, k);
    return !v || json_is_null(v);
}

bool jb(json_t *o, const char *k) { return json_is_true(json_object_get(o, k)); }

json_t *jo(json_t *o, const char *k) {
    json_t *v = json_object_get(o, k);
    return v && !json_is_null(v) ? v : NULL;
}

json_t *ja(json_t *o, const char *k) {
    json_t *v = json_object_get(o, k);
    return json_is_array(v) ? v : NULL;
}

void url_encode(const char *in, char *out, size_t out_size) {
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && o + 4 < out_size; p++) {
        unsigned char c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            out[o++] = c;
        } else {
            out[o++] = '%';
            out[o++] = hex[c >> 4];
            out[o++] = hex[c & 15];
        }
    }
    out[o] = 0;
}
