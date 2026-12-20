// lang.c - testi dell'interfaccia (vedi lang.h).
#include "lang.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *key, *text;
} entry;

typedef struct {
    entry *v;
    unsigned n;
    char *buf;
} table;

static table g_main, g_base; // lingua scelta e italiano di riserva
static fd_lang g_lang = LANG_IT;

static const char *const PATHS[LANG_COUNT] = {"romfs:/lang/it.txt", "romfs:/lang/en.txt"};

static int cmp(const void *a, const void *b) { return strcmp(((const entry *)a)->key, ((const entry *)b)->key); }

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = '\0';
    return s;
}

// "\n" scritto nel file diventa un a capo vero.
static void unescape(char *s) {
    char *w = s;
    for (char *r = s; *r; r++) {
        if (r[0] == '\\' && r[1] == 'n') {
            *w++ = '\n';
            r++;
        } else {
            *w++ = *r;
        }
    }
    *w = '\0';
}

static void table_free(table *t) {
    free(t->v);
    free(t->buf);
    memset(t, 0, sizeof(*t));
}

static bool table_load(table *t, const char *path) {
    table_free(t);
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    t->buf = malloc((size_t)size + 1);
    if (!t->buf || fread(t->buf, 1, (size_t)size, fp) != (size_t)size) {
        fclose(fp);
        table_free(t);
        return false;
    }
    fclose(fp);
    t->buf[size] = '\0';
    unsigned lines = 1;
    for (long i = 0; i < size; i++) lines += t->buf[i] == '\n';
    t->v = malloc(lines * sizeof(entry));
    if (!t->v) {
        table_free(t);
        return false;
    }
    char *p = t->buf;
    // Salta il BOM UTF-8, se c'e'.
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    while (*p) {
        char *line = p;
        char *nl = strchr(p, '\n');
        if (nl) {
            *nl = '\0';
            p = nl + 1;
        } else {
            p += strlen(p);
        }
        line = trim(line);
        if (!*line || *line == '#') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = trim(line), *text = trim(eq + 1);
        if (!*key) continue;
        unescape(text);
        t->v[t->n++] = (entry){key, text};
    }
    qsort(t->v, t->n, sizeof(entry), cmp);
    return true;
}

static const char *find(const table *t, const char *key) {
    if (!t->n) return NULL;
    entry k = {(char *)key, NULL};
    const entry *e = bsearch(&k, t->v, t->n, sizeof(entry), cmp);
    return e ? e->text : NULL;
}

bool lang_load(fd_lang lang) {
    if ((unsigned)lang >= LANG_COUNT) lang = LANG_EN;
    g_lang = lang;
    if (!g_base.n) table_load(&g_base, PATHS[LANG_IT]);
    if (lang == LANG_IT) {
        table_free(&g_main);
        return g_base.n > 0;
    }
    return table_load(&g_main, PATHS[lang]);
}

void lang_free(void) {
    table_free(&g_main);
    table_free(&g_base);
}

fd_lang lang_current(void) { return g_lang; }

const char *T(const char *key) {
    const char *s = find(&g_main, key);
    if (!s) s = find(&g_base, key);
    return s ? s : key;
}
