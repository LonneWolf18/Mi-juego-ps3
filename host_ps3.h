#ifndef HOST_PS3_H
#define HOST_PS3_H

#include <stdint.h>
#include <stddef.h>

/* ============ Bitmask que espera el core de Hookshot / OoT ============ */
#define OOT_BTN_A       (1u << 0)
#define OOT_BTN_B       (1u << 1)
#define OOT_BTN_Z       (1u << 2)
#define OOT_BTN_START   (1u << 3)
#define OOT_BTN_L       (1u << 4)
#define OOT_BTN_R       (1u << 5)
#define OOT_BTN_C_UP    (1u << 6)
#define OOT_BTN_C_DOWN  (1u << 7)
#define OOT_BTN_C_LEFT  (1u << 8)
#define OOT_BTN_C_RIGHT (1u << 9)
#define OOT_BTN_D_UP    (1u << 10)
#define OOT_BTN_D_DOWN  (1u << 11)
#define OOT_BTN_D_LEFT  (1u << 12)
#define OOT_BTN_D_RIGHT (1u << 13)
#define OOT_BTN_SELECT  (1u << 14)   /* 🔧 quick-save / menú */

typedef struct {
    uint32_t buttons;     /* OOT_BTN_* */
    int16_t  stick_x;     /* -32768 .. 32767 */
    int16_t  stick_y;
    int16_t  cstick_x;    /* stick derecho = C-buttons analógicos */
    int16_t  cstick_y;
} HostInput;

/* ============ .nup ============ */
typedef struct {
    char     magic[4];    /* "NUP\0" */
    uint32_t version;
    uint32_t asset_count;
    uint64_t data_offset;
    uint64_t data_size;
} NupHeader;

typedef struct {
    NupHeader hdr;
    void     *blob;       /* data_size bytes, alineado a 128 para el RSX */
    size_t    blob_sz;
    const char *path;
} NupImage;

/* ============ API del host (nombres Hookshot/host, implementada en PS3) ============ */
int  Host_Init(int *out_w, int *out_h);
int  Host_LoadNUP(const char *path, NupImage *out);
void Host_FreeNUP(NupImage *img);
void Host_PollInput(HostInput *in);
void Host_BeginFrame(void **cpu_fb, uint32_t *pitch);
void Host_EndFrame(void);
void Host_AudioSubmit(const float *pcm, uint32_t frames);
int  Host_AudioInit(void);
void Host_AudioShutdown(void);
void Host_Shutdown(void);

/* ============ Enlace con el core del remake (tu host/ ya compilado) ============ */
void Hookshot_Init(const NupImage *assets, int w, int h);
void Hookshot_RunFrame(const HostInput *in, void *fb, uint32_t pitch,
                       const NupImage *assets);
void Hookshot_Shutdown(void);
int  Hookshot_SaveSnapshot(void *dst, size_t cap, size_t *sz);  /* core -> buffer */
int  Hookshot_RestoreSave(const void *src, size_t sz);          /* buffer -> core */

/* ============ 🔧 Guardado PS3 ============ */
#define SAVE_SLOTS      3
#define SAVE_MAX        (256 * 1024)

int    Host_SaveInit(const char *title_id);
int    Host_SaveRead(uint32_t slot, void *dst, size_t cap, size_t *out_sz);
int    Host_SaveMarkDirty(uint32_t slot, const void *src, size_t sz);
void   Host_SaveTick(void);          /* 1 llamada por frame, NO bloquea */
void   Host_SaveFlushSync(void);     /* sólo al salir / SELECT */
void   Host_SaveShutdown(void);
size_t Host_SaveAutodetectSize(const NupImage *img);

/* Aliases para las firmas típicas de Hookshot / nn::fs en NS2 */
int    HostSave_Read(uint32_t s, void *d, size_t c, size_t *o);
int    HostSave_Write(uint32_t s, const void *p, size_t n);
void   Host_SaveCommit(void);
void   nn_fs_CommitSaveData(void);
int    Host_SaveMount(void);

#endif /* HOST_PS3_H */