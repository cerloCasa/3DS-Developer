#include "savefile.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir(p, 0777)
#endif

uint32_t crc32_buf(const void *data, size_t len) {
    const uint8_t *p = data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

bool savefile_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

uint8_t *savefile_read(const char *path, size_t *size) {
    *size = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    uint8_t *buf = malloc(n ? (size_t)n : 1);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    if (buf) *size = (size_t)n;
    return buf;
}

static bool write_all(const char *path, const void *data, size_t size) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = fflush(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    return ok;
}

static bool same_content(const char *path, const void *data, size_t size) {
    size_t n;
    uint8_t *buf = savefile_read(path, &n);
    bool ok = buf && n == size && memcmp(buf, data, size) == 0;
    free(buf);
    return ok;
}

bool savefile_write(const char *path, const void *data, size_t size) {
    char tmp[512];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) return false;
    remove(tmp);
    if (!write_all(tmp, data, size) || !same_content(tmp, data, size)) {
        remove(tmp);
        return false;
    }
    // Su FAT (SD del 3DS) rename non sovrascrive: si toglie prima l'originale.
    // Se ci si ferma qui, savefile_recover trova solo il .tmp gia' verificato.
    if (savefile_exists(path) && remove(path) != 0) {
        remove(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) return false; // il .tmp resta: lo recupera savefile_recover
    return same_content(path, data, size);
}

bool savefile_recover(const char *path) {
    char tmp[512];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) return savefile_exists(path);
    bool has_main = savefile_exists(path), has_tmp = savefile_exists(tmp);
    if (has_main && has_tmp) {
        // Scrittura interrotta prima di toccare l'originale: il .tmp non serve.
        remove(tmp);
    } else if (!has_main && has_tmp) {
        // Interrotta dopo la verifica del .tmp e la rimozione dell'originale.
        rename(tmp, path);
    }
    return savefile_exists(path);
}

bool savefile_mkdirs(const char *dir) {
    char buf[512];
    size_t n = strlen(dir);
    if (n == 0 || n >= sizeof(buf)) return false;
    memcpy(buf, dir, n + 1);
    for (size_t i = 1; i <= n; i++) {
        if (buf[i] == '/' || buf[i] == '\0') {
            char c = buf[i];
            buf[i] = '\0';
            // Salta "sdmc:" e simili: non sono cartelle da creare.
            if (buf[i - 1] != ':' && !savefile_exists(buf) && MKDIR(buf) != 0 && errno != EEXIST) return false;
            buf[i] = c;
        }
    }
    return true;
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

bool savefile_backup(const char *path, const char *dir, unsigned keep) {
    size_t size;
    uint8_t *data = savefile_read(path, &size);
    if (!data) return false;
    const char *base = strrchr(path, '/');
    bool ok = savefile_backup_buf(base ? base + 1 : path, data, size, dir, keep);
    free(data);
    return ok;
}

bool savefile_backup_buf(const char *base, const void *data, size_t size, const char *dir, unsigned keep) {
    if (!savefile_mkdirs(dir)) return false;
    const char *dot = strrchr(base, '.');
    size_t stem = dot ? (size_t)(dot - base) : strlen(base);
    const char *ext = dot ? dot : "";

    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    char stamp[32] = "00000000-000000";
    if (t) strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", t);
    char out[512];
    if (snprintf(out, sizeof(out), "%s/%.*s_%s%s", dir, (int)stem, base, stamp, ext) >= (int)sizeof(out))
        return false;

    if (!write_all(out, data, size) || !same_content(out, data, size)) return false;

    // Pulizia: i nomi contengono la data, quindi l'ordine alfabetico e' cronologico.
    DIR *d = opendir(dir);
    if (!d) return true;
    char *names[256];
    unsigned count = 0;
    struct dirent *de;
    while ((de = readdir(d)) && count < 256) {
        const char *nm = de->d_name;
        if (strncmp(nm, base, stem) == 0 && nm[stem] == '_' && strlen(nm) == stem + 1 + 15 + strlen(ext) &&
            strcmp(nm + strlen(nm) - strlen(ext), ext) == 0)
        {
            size_t l = strlen(nm) + 1;
            if ((names[count] = malloc(l))) memcpy(names[count++], nm, l);
        }
    }
    closedir(d);
    qsort(names, count, sizeof(names[0]), cmp_str);
    for (unsigned i = 0; i < count; i++) {
        if (i + keep < count) {
            char old[512];
            snprintf(old, sizeof(old), "%s/%s", dir, names[i]);
            remove(old);
        }
        free(names[i]);
    }
    return true;
}
