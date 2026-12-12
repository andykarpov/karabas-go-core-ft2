/* FatFs disk I/O: the SD2 card on the SPI master of the core (kg_sd.c). After diskio.c of the xdemax player core
   (MIT, LICENSE.player-MIT). Writes (Ф2): kg_sd.c checks every block (CRC both ways, status, read back); after a
   failure it stops writing until the next init, and the volume shows as write protected. */
#include <stdint.h>
#include "ff.h"
#include "diskio.h"
#include "kg_sd.h"

static int sd2_ok;
int kg_sd2_rc;                            /* the result of the last sd_init (kg_fs_why) */

static DSTATUS status(void) { return !sd2_ok ? STA_NOINIT : sd_wp() ? STA_PROTECT : 0; }

DSTATUS disk_status(BYTE pdrv)
{
    if (pdrv) return STA_NOINIT;
    return status();
}

DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv) return STA_NOINIT;
    if (!sd2_ok) sd2_ok = (kg_sd2_rc = sd_init()) == 0;
    return status();
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
    if (pdrv) return RES_PARERR;
    if (!sd2_ok) return RES_NOTRDY;
    if (sd_read((uint32_t)sector, buff, count) == 0) return RES_OK;
    /* karabas: a card that starts but cannot be read (a report of 2026-12-12; the player reads it): once more
       started as the player does, without CMD59 (read only) */
    if (sd_plain() || sd_init_plain()) return RES_ERROR;
    return sd_read((uint32_t)sector, buff, count) == 0 ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    if (pdrv) return RES_PARERR;
    if (!sd2_ok) return RES_NOTRDY;
    if (sd_wp()) return RES_WRPRT;
    return sd_write((uint32_t)sector, buff, count) == 0 ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)pdrv; (void)buff;
    return cmd == CTRL_SYNC ? RES_OK : RES_PARERR;   /* the writes are done when disk_write returns */
}
