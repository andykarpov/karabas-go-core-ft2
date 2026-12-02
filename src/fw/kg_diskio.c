/* FatFs disk I/O: the SD2 card on the SPI master of the core (kg_sd.c). After diskio.c of the xdemax player core
   (MIT, LICENSE.player-MIT). Ф1: read only (disk_write = write protected): the block writes of kg_sd.c get a check on a
   scratch card first (Ф2, Disk Op saves). */
#include <stdint.h>
#include "ff.h"
#include "diskio.h"
#include "kg_sd.h"

static int sd2_ok;

DSTATUS disk_status(BYTE pdrv)
{
    if (pdrv) return STA_NOINIT;
    return sd2_ok ? STA_PROTECT : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv) return STA_NOINIT;
    if (!sd2_ok) sd2_ok = sd_init() == 0;
    return sd2_ok ? STA_PROTECT : STA_NOINIT;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    if (pdrv) return RES_PARERR;
    if (!sd2_ok) return RES_NOTRDY;
    return sd_read((uint32_t)sector, buff, count) == 0 ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    (void)pdrv; (void)buff; (void)sector; (void)count;
    return RES_WRPRT;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)pdrv; (void)buff;
    return cmd == CTRL_SYNC ? RES_OK : RES_PARERR;
}
