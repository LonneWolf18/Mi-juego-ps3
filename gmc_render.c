#include "host_ps3.h"
#include <stdlib.h>
#include <string.h>
#include <gcm/gcm.h>
#include <sysutil/video.h>
#include <ppu/lv2.h>

#define CMD_SIZE   (0x10000)        /* 64 KB command buffer */
#define IO_SIZE    (1024 * 1024)    /* 1 MB IO mapping       */

/* Compat con las 2 variantes de PSL1GHT: contexto global o dentro de CellGcmConfig.
   weak = si el símbolo no existe en tu toolchain, no rompe el link. */
extern CellGcmContext *gCmContext __attribute__((weak));

static void           *g_host_io = NULL;
static CellGcmContext *g_ctx     = NULL;
static void           *g_fb[2]   = { NULL, NULL };
static uint32_t        g_off[2]  = { 0, 0 };
static uint32_t        g_pitch   = 0;
static int             g_w = 0, g_h = 0, g_cur = 0;

static inline void rsx_flush(void) { cellGcmFlush(g_ctx); }

int Host_Init(int *out_w, int *out_h)
{
    CellVideoOutState st;
    CellVideoOutResolution res;
    CellVideoOutConfiguration cfg;
    CellGcmConfig gcmcfg;

    /* ---- VideoOut a 60 Hz (máximo real de la consola) ---- */
    cellVideoOutGetState(0, 0, &st);
    cellVideoOutGetResolution(st.displayMode.resolution, &res);
    g_w = res.width;
    g_h = res.height;
    g_pitch = (uint32_t)g_w * 4;   /* X8R8G8B8 */

    memset(&cfg, 0, sizeof(cfg));
    cfg.resolutionId = st.displayMode.resolution;
    cfg.format       = CELL_VIDEO_OUT_BUFFER_COLOR_FORMAT_X8R8G8B8;
    cfg.aspect       = CELL_VIDEO_OUT_ASPECT_AUTO;
    cfg.pitch        = g_pitch;
    cellVideoOutConfigure(0, &cfg, NULL, 0);

    /* ---- RSX crudo: sin PSGL, sin SDL, sin Vulkan ---- */
    g_host_io = memalign(1024 * 1024, IO_SIZE);
    if (!g_host_io) return -1;
    cellGcmInit(CMD_SIZE, IO_SIZE, g_host_io);

    memset(&gcmcfg, 0, sizeof(gcmcfg));
    cellGcmGetConfiguration(&gcmcfg);
    g_ctx = (CellGcmContext *)(uintptr_t)gcmcfg.context;
    if (!g_ctx && gCmContext) g_ctx = gCmContext;   /* PSL1GHT clásico */
    if (!g_ctx) return -2;

    /* Color buffers en main memory mapeados al RSX (128 B aligned) */
    size_t fb_sz = (size_t)g_pitch * g_h;
    for (int i = 0; i < 2; i++) {
        g_fb[i] = memalign(128, fb_sz);
        if (!g_fb[i]) return -3;
        memset(g_fb[i], 0, fb_sz);
        cellGcmMapMainMemory(g_fb[i], fb_sz, &g_off[i]);
        cellGcmSetDisplayBuffer(i, g_off[i], g_pitch, g_w, g_h);
    }

    cellGcmSetFlipMode(CELL_GCM_DISPLAY_FLIP_MODE_VSYNC); /* 60 Hz estable */
    rsx_flush();

    *out_w = g_w; *out_h = g_h;
    return 0;
}

void Host_BeginFrame(void **cpu_fb, uint32_t *pitch)
{
    /* NO esperamos al flip anterior: el PPU va siempre un frame por delante */
    *cpu_fb = g_fb[g_cur];
    *pitch  = g_pitch;
}

void Host_EndFrame(void)
{
    cellGcmSetFlip(g_ctx, g_cur);
    rsx_flush();                 /* encola, NO bloquea -> max FPS */
    g_cur ^= 1;
}

void Host_Shutdown(void)
{
    for (int i = 0; i < 2; i++) if (g_fb[i]) { free(g_fb[i]); g_fb[i] = NULL; }
    if (g_host_io) { free(g_host_io); g_host_io = NULL; }
    cellGcmFinish();   /* 📌 si tus headers piden cellGcmFinish(g_ctx), cambia esta única línea */
}