#include "host_ps3.h"
#include <audio/audio.h>
#include <string.h>

#define AUDIO_FRAMES 256
static uint32_t g_port = 0;
static float   *g_ring = NULL;
static uint64_t g_tag  = 0;

int Host_AudioInit(void)
{
    CellAudioPortParam prm;
    CellAudioPortConfig cfg;

    cellAudioInit();
    memset(&prm, 0, sizeof(prm));
    prm.numChannels = 2;
    prm.numSamples  = AUDIO_FRAMES;   /* 48000/256 = 5.33 ms */
    if (cellAudioPortOpen(&prm, &g_port) != 0) return -1;
    cellAudioPortGetConfig(g_port, &cfg);
    g_ring = (float *)(uintptr_t)cfg.addr;   /* escritura directa, sin copia extra */
    cellAudioPortStart(g_port);
    return 0;
}

void Host_AudioSubmit(const float *pcm, uint32_t frames)
{
    if (!g_ring || !pcm) return;
    CellAudioPortInfo info;
    cellAudioPortGetInfo(g_port, &info);

    uint32_t n = frames < AUDIO_FRAMES ? frames : AUDIO_FRAMES;
    /* 2 buffers internos de libaudio -> índice por writeTag */
    float *dst = g_ring + (size_t)(info.writeTag % 2) * AUDIO_FRAMES * 2;
    memcpy(dst, pcm, (size_t)n * 2 * sizeof(float));
    if (n < AUDIO_FRAMES)
        memset(dst + n * 2, 0, (AUDIO_FRAMES - n) * 2 * sizeof(float));
}

void Host_AudioShutdown(void)
{
    if (g_port) { cellAudioPortStop(g_port); cellAudioPortClose(g_port); }
    cellAudioQuit();
}