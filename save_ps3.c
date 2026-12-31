#include "host_ps3.h"
#include <fs/fs.h>
#include <ppu/ppu_thread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* 📌 Única línea a cambiar si tu PARAM.SFO tiene otro TITLE_ID */
#ifndef SAVE_ROOT
#define SAVE_ROOT "/dev_hdd0/game/ZELDA0001/SAVEDATA"
#endif
#define PKG_ROOT      "/dev_hdd0/game/ZELDA0001"
#define SAVE_MAGIC    0x4F505333u   /* "OPS3" */
#define SAVE_VERSION  1u
#define HDR_SIZE      64u
#define DEBOUNCE      30u           /* 30 frames = 0.5 s sin cambios -> escribe */

typedef struct {
    uint32_t magic, version, slot, size, crc32;
    uint64_t tick;
    uint32_t pad[7];                /* relleno hasta 64 B */
} SaveHeader;

static sys_ppu_thread_t  g_tid = 0;
static volatile int      g_run = 1, g_flush_req = 0, g_busy = 0;
static volatile uint32_t g_dirty_frames = 0;
static uint64_t          g_frame = 0;
static uint8_t          *g_stage = NULL;
static size_t            g_stage_sz = 0;
static uint32_t          g_stage_slot = 0;

static uint32_t crc32(const void *p, size_t n)
{
    uint32_t c = ~0u;
    const uint8_t *b = (const uint8_t *)p;
    while (n--) {
        c ^= *b++;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(c & 1u)));
    }
    return ~c;
}

static void slot_paths(uint32_t s, char *dst, char *bak, char *tmp)
{
    if (s >= SAVE_SLOTS) s = 0;
    snprintf(dst, 256, "%s/oot_slot%u.bin",     SAVE_ROOT, s);
    snprintf(bak, 256, "%s/oot_slot%u.bin.bak", SAVE_ROOT, s);
    snprintf(tmp, 256, "%s/oot_slot%u.bin.tmp", SAVE_ROOT, s);
}

/* Escritura atómica: SOLO corre en el hilo de save */
static int write_slot(uint32_t slot, const uint8_t *stage, size_t sz)
{
    char dst[256], bak[256], tmp[256];
    CellFsFd fd; uint64_t n = 0;

    slot_paths(slot, dst, bak, tmp);
    cellFsUnlink(tmp);

    if (cellFsOpen(tmp, CELL_FS_O_WRONLY | CELL_FS_O_CREAT,
                   &fd, NULL, 0) != CELL_FS_SUCCEEDED) return -1;
    cellFsWrite(fd, stage, sz, &n);
#ifdef CELL_FS_HAS_FSYNC
    cellFsFsync(fd);     /* si no existe, cellFsClose() ya hace flush en LV2 */
#endif
    cellFsClose(fd);
    if (n != sz) { cellFsUnlink(tmp); return -2; }

    cellFsRename(dst, bak);   /* ignoramos error = primera partida */
    return cellFsRename(tmp, dst) == CELL_FS_SUCCEEDED ? 0 : -3;
}

/* Hilo prio 2000: NUNCA toca el frame */
static void save_thread(void *arg)
{
    (void)arg;
    uint8_t local[HDR_SIZE + SAVE_MAX];   /* vive en el stack de 256 KB del hilo */

    while (g_run) {
        sys_ppu_thread_sleep(16000);   /* 📌 µs en LV2; si tu psl1ght usa ms -> 16 */
        if (!__sync_lock_test_and_set(&g_flush_req, 0)) continue;

        while (__sync_lock_test_and_set(&g_busy, 1)) sys_ppu_thread_yield();
        size_t  sz = g_stage_sz;
        uint32_t sl = g_stage_slot;
        if (sz && sz <= sizeof(local)) memcpy(local, g_stage, sz);
        __sync_lock_release(&g_busy);
        __sync_synchronize();

        if (sz && sz <= sizeof(local)) write_slot(sl, local, sz);
    }
    sys_ppu_thread_exit(0);
}

size_t Host_SaveAutodetectSize(const NupImage *img)
{
    static const char *keys[] = {
        "OOTSAVE", "oot_save", "save.dat", "SRAM", "FLASHRAM", "SAVEDATA", NULL
    };
    if (img && img->blob && img->blob_sz >= 8) {
        const uint8_t *b = (const uint8_t *)img->blob;
        for (int k = 0; keys[k]; k++) {
            size_t kl = strlen(keys[k]);
            for (size_t i = 0; i + kl <= img->blob_sz; i += 4)
                if (!memcmp(b + i, keys[k], kl)) return 128u * 1024u;
        }
        if (img->hdr.asset_count) {
            size_t g = (size_t)img->hdr.asset_count * 4096u;
            if (g < 32u * 1024u) g = 32u * 1024u;
            if (g > SAVE_MAX)    g = SAVE_MAX;
            return g;
        }
    }
    return 128u * 1024u;   /* FlashRAM clásico de OoT, seguro para el remake NS2 */
}

int Host_SaveInit(const char *title_id)
{
    (void)title_id;
    /* 📌 psl1ght antiguo: cellFsMkdir(SAVE_ROOT, CELL_FS_S_IFDIR|0777) */
    cellFsMkdir(SAVE_ROOT, 0777);

    /* Icono del XMB: copia el ICON0.PNG de tu PKG ya hecho (best-effort) */
    {
        CellFsFd in, out; uint64_t n = 0;
        uint8_t buf[64 * 1024];
        char ip[256], op[256];
        snprintf(ip, sizeof(ip), "%s/ICON0.PNG", PKG_ROOT);
        snprintf(op, sizeof(op), "%s/ICON0.PNG", SAVE_ROOT);
        if (cellFsOpen(ip, CELL_FS_O_RDONLY, &in, NULL, 0) == CELL_FS_SUCCEEDED) {
            if (cellFsRead(in, buf, sizeof(buf), &n) == CELL_FS_SUCCEEDED && n) {
                if (cellFsOpen(op, CELL_FS_O_WRONLY | CELL_FS_O_CREAT,
                               &out, NULL, 0) == CELL_FS_SUCCEEDED) {
                    uint64_t w; cellFsWrite(out, buf, n, &w); cellFsClose(out);
                }
            }
            cellFsClose(in);
        }
    }

    g_stage = (uint8_t *)memalign(128, HDR_SIZE + SAVE_MAX);
    if (!g_stage) return -1;

    return sys_ppu_thread_create(&g_tid, save_thread, NULL, 2000,
                                256 * 1024, SYS_PPU_THREAD_CREATE_JOINABLE,
                                "oot_save") == 0 ? 0 : -2;
}

int Host_SaveRead(uint32_t slot, void *dst, size_t cap, size_t *out_sz)
{
    char d[256], b[256], t[256];
    const char *cands[2];
    SaveHeader h; CellFsFd fd; uint64_t n = 0;

    slot_paths(slot, d, b, t);
    cands[0] = d; cands[1] = b;   /* si el .bin se corrompió, rescata .bak */

    for (int i = 0; i < 2; i++) {
        if (cellFsOpen(cands[i], CELL_FS_O_RDONLY, &fd, NULL, 0)
            != CELL_FS_SUCCEEDED) continue;
        if (cellFsRead(fd, &h, sizeof(h), &n) != CELL_FS_SUCCEEDED
            || n != sizeof(h) || h.magic != SAVE_MAGIC
            || h.version != SAVE_VERSION || h.slot != slot
            || !h.size || h.size > SAVE_MAX || h.size > cap) {
            cellFsClose(fd); continue;
        }
        if (cellFsRead(fd, dst, h.size, &n) != CELL_FS_SUCCEEDED || n != h.size) {
            cellFsClose(fd); continue;
        }
        cellFsClose(fd);
        if (crc32(dst, h.size) != h.crc32) continue;
        if (out_sz) *out_sz = h.size;
        return 0;
    }
    return -1;    /* partida nueva */
}

int Host_SaveMarkDirty(uint32_t slot, const void *src, size_t sz)
{
    if (!g_stage || !src || !sz || sz > SAVE_MAX) return -1;
    if (slot >= SAVE_SLOTS) slot = 0;

    while (__sync_lock_test_and_set(&g_busy, 1)) ;   /* ~12 µs */
    SaveHeader *h = (SaveHeader *)g_stage;
    memset(h, 0, HDR_SIZE);
    h->magic = SAVE_MAGIC; h->version = SAVE_VERSION; h->slot = slot;
    h->size  = (uint32_t)sz; h->crc32 = crc32(src, sz); h->tick = g_frame;
    memcpy(g_stage + HDR_SIZE, src, sz);
    g_stage_sz = HDR_SIZE + sz;
    g_stage_slot = slot;
    __sync_lock_release(&g_busy);
    __sync_synchronize();

    g_dirty_frames = 0;
    return 0;
}

void Host_SaveTick(void)
{
    g_frame++;
    if (g_dirty_frames < DEBOUNCE) {
        g_dirty_frames++;
        if (g_dirty_frames == DEBOUNCE)
            __sync_lock_test_and_set(&g_flush_req, 1);
    }
}

void Host_SaveFlushSync(void)
{
    __sync_lock_test_and_set(&g_flush_req, 1);
    while (g_flush_req) sys_ppu_thread_yield();   /* ← sólo al salir / SELECT */
}

void Host_SaveShutdown(void)
{
    if (!g_tid) return;
    Host_SaveFlushSync();
    g_run = 0;
    sys_ppu_thread_join(g_tid, NULL);
    g_tid = 0;
    free(g_stage); g_stage = NULL;
}

/* ---------- Aliases NS2 / Hookshot (sin tocar tu host/) ---------- */
int  HostSave_Read (uint32_t s, void *d, size_t c, size_t *o){ return Host_SaveRead(s,d,c,o); }
int  HostSave_Write(uint32_t s, const void *p, size_t n)      { return Host_SaveMarkDirty(s,p,n); }
void Host_SaveCommit(void)       { Host_SaveFlushSync(); }
void nn_fs_CommitSaveData(void)  { Host_SaveFlushSync(); }
int  Host_SaveMount(void)        { return 0; }