/*******************************************************************************
  NVM Flash Driver + OTA Staging Helpers

  File Name:
    nvm_flash.h

  Summary:
    PIC32MX795F512L flash programming for the OTA firmware updater: page
    erase, word program, CRC32, and the OTA flag-page metadata used by the
    bootloader (PIC32_Eth_Bootloader project).

  Remarks:
    - All NVM operations disable interrupts for their duration (the unlock
      sequence must not be interrupted, and the Ethernet/USB ISRs must not
      run while the flash controller is busy).
    - Addresses are VIRTUAL (0x9D...); they are converted to physical
      (0x1D...) before touching the controller.
*******************************************************************************/

#ifndef NVM_FLASH_H
#define NVM_FLASH_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Flash map - must match bootloader.ld (PIC32MX_Bootloader.X) */
#define NVM_BL_BASE        0x9D000000UL   /* bootloader code, 8 KB    */
#define NVM_BL_LENGTH      0x2000UL
#define NVM_APP_BASE       0x9D002000UL   /* application, 244 KB      */
#define NVM_APP_LENGTH     0x3D000UL
#define NVM_STG_BASE       0x9D03F000UL   /* OTA staging, 252 KB      */
#define NVM_STG_LENGTH     0x3F000UL       /* ends 0x9D07DFFF            */
/* 0x9D07E000: reserved settings page (settings.c) — outside staging.  */
#define NVM_FLAG_PAGE      0x9D07F000UL   /* OTA flag page, 4 KB      */

#define NVM_PAGE_SIZE      4096UL
#define NVM_WORD_SIZE      4UL

/* OTA flag-page metadata layout (little-endian words at page start) */
#ifdef UNIT_TEST_HOST
/* Host builds: the flag page lives in the RAM flash model inside
   nvm_flash.c (see NVM_TestHostPtr). */
uint8_t *NVM_TestHostPtr(uint32_t virtAddr);
void     NVM_TestHostReset(void);
#define NVM_FLAG_MAGIC     (*(volatile uint32_t *)NVM_TestHostPtr(NVM_FLAG_PAGE + 0x00UL))
#define NVM_FLAG_SIZE      (*(volatile uint32_t *)NVM_TestHostPtr(NVM_FLAG_PAGE + 0x04UL))
#define NVM_FLAG_CRC       (*(volatile uint32_t *)NVM_TestHostPtr(NVM_FLAG_PAGE + 0x08UL))
#else
#define NVM_FLAG_MAGIC     (*(volatile uint32_t *)(NVM_FLAG_PAGE + 0x00UL))
#define NVM_FLAG_SIZE      (*(volatile uint32_t *)(NVM_FLAG_PAGE + 0x04UL))
#define NVM_FLAG_CRC       (*(volatile uint32_t *)(NVM_FLAG_PAGE + 0x08UL))
#endif
#define NVM_OTA_MAGIC      0x4F544131UL   /* "OTA1" */

/* Streamed-write context: one per firmware upload. */
typedef struct
{
    uint32_t  offset;        /* bytes handed to flash so far               */
    uint32_t  wordBuf;       /* accumulator for unaligned tails            */
    uint32_t  wordBufLen;    /* 0..3 bytes pending in wordBuf              */
    uint32_t  lastErasedPage;/* page base of the most recently erased page */
    bool      pageErased;    /* lastErasedPage has been erased             */
    bool      failed;        /* sticky error                               */
} NVM_STREAM;

/* Reflected CRC32 (poly 0xEDB88320) - identical to the bootloader's. */
uint32_t NVM_Crc32(const uint8_t *data, uint32_t len);

/* Erase one 4 KB page containing virtAddr. */
bool NVM_PageErase(uint32_t virtAddr);

/* Program one 32-bit word at virtAddr (page must be erased). */
bool NVM_WordProgram(uint32_t virtAddr, uint32_t data);

/* Begin a streamed staging write (resets the context). */
void NVM_StagingBegin(NVM_STREAM *s);

/* Append len bytes to the staging region at the running offset.
   Bytes are buffered into words; each word is programmed on completion,
   erasing the target page on first touch. Returns false on NVM error. */
bool NVM_StagingAppend(NVM_STREAM *s, const uint8_t *data, uint32_t len);

/* Flush any pending partial word (zero-padded). Call before CRC. */
bool NVM_StagingFinish(NVM_STREAM *s);

/* Write the OTA flag page: magic + size + CRC of the staged image.
   Erases the flag page first. */
bool NVM_FlagWrite(uint32_t size, uint32_t crc);

/* Erase the flag page (invalidates any pending OTA request). */
bool NVM_FlagClear(void);

#endif /* NVM_FLASH_H */
