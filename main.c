#include "host_ps3.h"
#include <sysutil/sysutil.h>
#include <pad/pad.h>
#include <stdio.h>
#include <stdlib.h>

int  Host_AudioInit(void);
void Host_AudioShutdown(void);

static volatile int g_running = 1;

static void sys_cb(uint64_t status, uint64_t param, void *userdata)
{
    (void)param; (void)userdata;
    if (status == SYSUTIL_EXIT_GAME || status == SYSUTIL_MENU_OPEN)
        g_running = 0;
}

int main(void)
{
    int w = 0, h = 0;
    NupImage nup;
    HostInput in;

    sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, sys_cb, NULL);
    cellPadInit(7);                 /* 7 puertos, suficiente y barato */
    Host_AudioInit();

    if (Host_Init(&w, &h) != 0) goto cleanup;

    if (Host_LoadNUP(NULL, &nup) != 0) {
        /* Sin .nup: arranca igual pero avisa por stderr del homebrew */
        fprintf(stderr, "[OoT-PS3] No se encontro USRDIR/oot_remake.nup\n");
        goto cleanup;
    }

    Hookshot_Init(&nup, w, h);      /* <- tu host/ de Hookshot ya compilado */

    while (g_running) {
        sysUtilCheckCallback();

        void *fb; uint32_t pitch;
        Host_PollInput(&in);
        Host_BeginFrame(&fb, &pitch);

        Hookshot_RunFrame(&in, fb, pitch, &nup);   /* 1 frame @ 60 Hz */

        /* Si el core genera audio, lo mete aqui; si no, silencio sin bloqueo */
        /* Host_AudioSubmit(core_pcm, 256); */

        Host_EndFrame();            /* flip asíncrono = max FPS */
    }

    Hookshot_Shutdown();
    Host_FreeNUP(&nup);

cleanup:
    Host_AudioShutdown();
    cellPadEnd();
    Host_Shutdown();
    sysUtilUnregisterCallback(SYSUTIL_EVENT_SLOT0);
    return 0;
}