#include "playcoins.h"

#include <3ds.h>
#include <string.h>

static FS_Archive g_arc;
static bool g_open;

static const char COIN_FILE[] = "/gamecoin.dat";

static bool pc_load(void *ctx, uint8_t *buf, size_t max, size_t *size) {
    (void)ctx;
    Handle f;
    if (R_FAILED(FSUSER_OpenFile(&f, g_arc, fsMakePath(PATH_ASCII, COIN_FILE), FS_OPEN_READ, 0))) return false;
    u64 len = 0;
    u32 got = 0;
    bool ok = R_SUCCEEDED(FSFILE_GetSize(f, &len)) && len >= 6 && len <= max &&
              R_SUCCEEDED(FSFILE_Read(f, &got, 0, buf, (u32)len)) && got == len;
    FSFILE_Close(f);
    if (ok) *size = (size_t)len;
    return ok;
}

// Il file esiste gia' e ha sempre la stessa dimensione: si riscrive sul posto.
static bool pc_store(void *ctx, const uint8_t *buf, size_t size) {
    (void)ctx;
    Handle f;
    if (R_FAILED(FSUSER_OpenFile(&f, g_arc, fsMakePath(PATH_ASCII, COIN_FILE), FS_OPEN_WRITE, 0))) return false;
    u32 put = 0;
    bool ok = R_SUCCEEDED(FSFILE_Write(f, &put, 0, buf, (u32)size, FS_WRITE_FLUSH)) && put == size;
    FSFILE_Close(f);
    return ok;
}

bool playcoins_open(wallet *w) {
    memset(w, 0, sizeof(*w));
    if (!g_open) {
        static const u32 path[3] = {MEDIATYPE_NAND, 0xF000000B, 0x00048000};
        FS_Path p = {PATH_BINARY, sizeof(path), path};
        g_open = R_SUCCEEDED(FSUSER_OpenArchive(&g_arc, ARCHIVE_SHARED_EXTDATA, p));
    }
    if (!g_open) return false;
    w->ctx = NULL;
    w->load = pc_load;
    w->store = pc_store;
    uint16_t c;
    return wallet_read(w, &c);
}

void playcoins_close(void) {
    if (g_open) FSUSER_CloseArchive(g_arc);
    g_open = false;
}
