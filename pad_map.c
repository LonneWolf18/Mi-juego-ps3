#include "host_ps3.h"
#include <pad/pad.h>
#include <string.h>

static inline int16_t axis(uint8_t v) { return (int16_t)(((int)v - 128) * 257); }

void Host_PollInput(HostInput *in)
{
    CellPadData p;
    memset(in, 0, sizeof(*in));
    if (cellPadGetData(0, &p) != 0 || p.len == 0) return;

    uint32_t b = p.button[CELL_PAD_BTN_OFFSET_DIGITAL];

    /* Cara / gatillos */
    if (b & CELL_PAD_BTN_OFFSET_CROSS)  in->buttons |= OOT_BTN_A;      /* A -> X  */
    if (b & CELL_PAD_BTN_OFFSET_CIRCLE) in->buttons |= OOT_BTN_B;      /* B -> O  */
    if (b & CELL_PAD_BTN_OFFSET_R1)     in->buttons |= OOT_BTN_Z;      /* Z -> R1 */
    if (b & CELL_PAD_BTN_OFFSET_L1)     in->buttons |= OOT_BTN_L;
    if (b & CELL_PAD_BTN_OFFSET_R2)     in->buttons |= OOT_BTN_R;
    if (b & CELL_PAD_BTN_OFFSET_START)  in->buttons |= OOT_BTN_START;

    /* D-Pad */
    if (b & CELL_PAD_BTN_OFFSET_UP)    in->buttons |= OOT_BTN_D_UP;
    if (b & CELL_PAD_BTN_OFFSET_DOWN)  in->buttons |= OOT_BTN_D_DOWN;
    if (b & CELL_PAD_BTN_OFFSET_LEFT)  in->buttons |= OOT_BTN_D_LEFT;
    if (b & CELL_PAD_BTN_OFFSET_RIGHT) in->buttons |= OOT_BTN_D_RIGHT;

    /* 🔧 Única línea nueva: quick-save / menú */
    if (b & CELL_PAD_BTN_OFFSET_SELECT) in->buttons |= OOT_BTN_SELECT;

    /* Stick izq = movimiento / stick der = C-buttons */
    in->stick_x  =  axis(p.button[CELL_PAD_BTN_OFFSET_ANALOG_LX]);
    in->stick_y  = -axis(p.button[CELL_PAD_BTN_OFFSET_ANALOG_LY]);
    in->cstick_x =  axis(p.button[CELL_PAD_BTN_OFFSET_ANALOG_RX]);
    in->cstick_y = -axis(p.button[CELL_PAD_BTN_OFFSET_ANALOG_RY]);

    if (in->cstick_y >  12000) in->buttons |= OOT_BTN_C_UP;
    if (in->cstick_y < -12000) in->buttons |= OOT_BTN_C_DOWN;
    if (in->cstick_x < -12000) in->buttons |= OOT_BTN_C_LEFT;
    if (in->cstick_x >  12000) in->buttons |= OOT_BTN_C_RIGHT;
}

/* cellPadInit(7) / cellPadEnd() se llaman en main.c */