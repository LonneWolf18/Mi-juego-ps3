#include "host_ps3.h"
#include <fs/fs.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Ruta dentro de tu PKG ya creado */
#define NUP_DEFAULT "/dev_hdd0/game/TLZOTREMK/USRDIR/oot_remake.nup"

int Host_LoadNUP(const char *path, NupImage *out)
{
    CellFsFd fd;
    uint64_t n = 0;
    const char *p = path ? path : NUP_DEFAULT;

    memset(out, 0, sizeof(*out));
    out->path = p;

    if (cellFsOpen(p, CELL_FS_O_RDONLY, &fd, NULL, 0) != CELL_FS_SUCCEEDED)
        return -1;

    if (cellFsRead(fd, &out->hdr, sizeof(NupHeader), &n) != CELL_FS_SUCCEEDED
        || n != sizeof(NupHeader) || memcmp(out->hdr.magic, "NUP\0", 4)) {
        cellFsClose(fd); return -2;          /* magic inválido */
    }

    uint64_t sz = out->hdr.data_size;
    if (!sz || sz > (256ULL * 1024 * 1024)) { cellFsClose(fd); return -3; }

    out->blob = memalign(128, (size_t)sz);  /* alineado para subir a RSX */
    if (!out->blob) { cellFsClose(fd); return -4; }

    cellFsLseek(fd, (s64)out->hdr.data_offset, CELL_FS_SEEK_SET, &n);
    if (cellFsRead(fd, out->blob, sz, &n) != CELL_FS_SUCCEEDED || n != sz) {
        free(out->blob); out->blob = NULL; cellFsClose(fd); return -5;
    }

    out->blob_sz = (size_t)sz;
    cellFsClose(fd);
    return 0;
}

void Host_FreeNUP(NupImage *img)
{
    if (img && img->blob) { free(img->blob); img->blob = NULL; img->blob_sz = 0; }
}