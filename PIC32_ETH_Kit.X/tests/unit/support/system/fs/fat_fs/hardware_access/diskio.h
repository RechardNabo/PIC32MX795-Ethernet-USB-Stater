/*
 * Host-test stub for FatFs diskio.h — mirrors the real API used by
 * usb_storage.c (disk_read / disk_ioctl / GET_SECTOR_COUNT / RES_*).
 */
#ifndef DISKIO_H
#define DISKIO_H

#include <stdint.h>

typedef uint8_t DSTATUS;

typedef enum
{
    RES_OK = 0,
    RES_ERROR,
    RES_WRPRT,
    RES_NOTRDY,
    RES_PARERR
} DRESULT;

DRESULT disk_read (uint8_t pdrv, uint8_t *buff, uint32_t sector, uint32_t count);
DRESULT disk_ioctl(uint8_t pdrv, uint8_t cmd, void *buff);

#define GET_SECTOR_COUNT 1

#endif /* DISKIO_H */
