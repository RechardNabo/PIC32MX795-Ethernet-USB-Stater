/*******************************************************************************
  NVM Flash Driver + OTA Staging Helpers - Source

  File Name:
    nvm_flash.c

  Description:
    PIC32MX795F512L flash controller programming (see nvm_flash.h).
    NVM controller facts (PIC32MX DFP / NVM reference manual):
      NVMCON  = 0xBF80F400, NVMKEY = 0xBF80F410,
      NVMADDR = 0xBF80F420, NVMDATA = 0xBF80F430
      NVMOP: 0x1 word program, 0x4 page erase
      NVMCON<15> NVMWR starts the op; <14> NVMWREN gates it;
      <13> NVMERR / <12> LVDERR report failure.
    The unlock sequence (NVMKEY = 0xAA996655 then 0x556699AA) must run with
    interrupts disabled - every public operation here brackets the sequence
    with a CP0 Status save/restore.
*******************************************************************************/

#include "nvm_flash.h"
#include <xc.h>

#ifdef UNIT_TEST_HOST
#include <string.h>
#endif

/* Shared constants (both build flavours) */
#define NVMOP_WORD_PROG   0x0001UL
#define NVMOP_PAGE_ERASE  0x0004UL
#define VIRT2PHYS(a)      ((a) & 0x1FFFFFFFUL)

#ifdef UNIT_TEST_HOST
/* ======================================================================
   Host-test build: no PIC32 NVM controller exists, so the flash map is
   modelled as a flat RAM array covering the staging region and the flag
   page (NVM_STG_BASE .. NVM_STG_BASE + HOST_FLASH_SIZE). Page erase fills
   with 0xFF; word program ANDs the data in (flash cells only clear bits),
   and only succeeds on an erased page - mirroring the real controller.
   ====================================================================== */
#define HOST_FLASH_SIZE   (NVM_STG_LENGTH + 2U * NVM_PAGE_SIZE) /* +settings +flag */
#define HOST_PAGES        (HOST_FLASH_SIZE / NVM_PAGE_SIZE)

static uint8_t  hostFlash[HOST_FLASH_SIZE];
static uint8_t  hostPageState[HOST_PAGES];   /* 0 = never written, 1 = erased */

uint8_t *NVM_TestHostPtr(uint32_t virtAddr)
{
    uint32_t off = virtAddr - NVM_STG_BASE;
    return (off < HOST_FLASH_SIZE) ? (hostFlash + off) : NULL;
}

void NVM_TestHostReset(void)
{
    memset(hostFlash, 0xFF, sizeof(hostFlash));
    memset(hostPageState, 0, sizeof(hostPageState));
}

static bool NvmOp(uint32_t op, uint32_t physAddr, uint32_t data)
{
    /* physAddr is VIRT2PHYS(virt); recover the virtual address. */
    uint32_t virt = physAddr | 0x80000000UL;
    uint32_t off  = virt - NVM_STG_BASE;

    if (off >= HOST_FLASH_SIZE)
    {
        return false;
    }
    {
        uint32_t pageIdx = off / NVM_PAGE_SIZE;
        uint8_t *page    = hostFlash + (off & ~(NVM_PAGE_SIZE - 1U));

        if (op == NVMOP_PAGE_ERASE)
        {
            memset(page, 0xFF, NVM_PAGE_SIZE);
            hostPageState[pageIdx] = 1U;
            return true;
        }
        if (op == NVMOP_WORD_PROG)
        {
            const uint8_t *d = (const uint8_t *)&data;
            uint8_t *p = hostFlash + off;
            if (hostPageState[pageIdx] != 1U)
            {
                return false;   /* real controller requires an erased page */
            }
            for (uint32_t i = 0U; i < NVM_WORD_SIZE; i++)
            {
                p[i] &= d[i];
            }
            return true;
        }
    }
    return false;
}

#else /* !UNIT_TEST_HOST */

/* --------------------------------------------------------------------------
   Controller registers (prefixed: the device header already defines the
   bare NVMCON/NVMKEY/NVMADDR/NVMDATA names as SFR macros/variables).
   -------------------------------------------------------------------------- */
#define NVMREG_CON       (*(volatile uint32_t *)0xBF80F400UL)
#define NVMREG_CONCLR    (*(volatile uint32_t *)0xBF80F404UL)
#define NVMREG_CONSET    (*(volatile uint32_t *)0xBF80F408UL)
#define NVMREG_KEY       (*(volatile uint32_t *)0xBF80F410UL)
#define NVMREG_ADDR      (*(volatile uint32_t *)0xBF80F420UL)
#define NVMREG_DATA      (*(volatile uint32_t *)0xBF80F430UL)

#define NVM_WR        0x8000UL
#define NVM_WREN      0x4000UL
#define NVM_ERRMASK   0x6000UL

/* --------------------------------------------------------------------------
   Raw NVM operation: sets up NVMCON, runs the unlock sequence, starts the
   write and waits for completion. Interrupts are masked for the duration.
   -------------------------------------------------------------------------- */
static bool NvmOp(uint32_t op, uint32_t physAddr, uint32_t data)
{
    bool ok;
    uint32_t cp0Status = _CP0_GET_STATUS();

    (void)__builtin_disable_interrupts();

    NVMREG_CON = NVM_WREN | op;
    NVMREG_ADDR = physAddr;
    if (op == NVMOP_WORD_PROG)
    {
        NVMREG_DATA = data;
    }
    NVMREG_KEY = 0xAA996655UL;
    NVMREG_KEY = 0x556699AAUL;
    NVMREG_CONSET = NVM_WR;
    while ((NVMREG_CON & NVM_WR) != 0U) { }   /* CPU stalls on flash fetch anyway */
    NVMREG_CONCLR = NVM_WREN;

    ok = ((NVMREG_CON & NVM_ERRMASK) == 0U);
    NVMREG_CONCLR = NVM_ERRMASK;

    _CP0_SET_STATUS(cp0Status);
    return ok;
}

#endif /* UNIT_TEST_HOST */

/* --------------------------------------------------------------------------
   CRC32 (reflected, poly 0xEDB88320) - identical to the bootloader's
   implementation so both sides agree on the staged-image checksum.
   -------------------------------------------------------------------------- */
uint32_t NVM_Crc32(const uint8_t *data, uint32_t len)
{
    uint32_t c = 0xFFFFFFFFUL;

    while (len-- > 0U)
    {
        c ^= (uint32_t)*data++;
        for (uint32_t k = 0U; k < 8U; k++)
        {
            c = (c >> 1U) ^ (((c & 1UL) != 0UL) ? 0xEDB88320UL : 0UL);
        }
    }
    return ~c;
}

bool NVM_PageErase(uint32_t virtAddr)
{
    return NvmOp(NVMOP_PAGE_ERASE, VIRT2PHYS(virtAddr & ~(NVM_PAGE_SIZE - 1U)), 0U);
}

bool NVM_WordProgram(uint32_t virtAddr, uint32_t data)
{
    return NvmOp(NVMOP_WORD_PROG, VIRT2PHYS(virtAddr), data);
}

/* --------------------------------------------------------------------------
   Streamed staging write
   -------------------------------------------------------------------------- */
void NVM_StagingBegin(NVM_STREAM *s)
{
    s->offset = 0U;
    s->wordBuf = 0U;
    s->wordBufLen = 0U;
    s->lastErasedPage = 0U;
    s->pageErased = false;
    s->failed = false;
}

/* Ensure the 4 KB page containing the staging offset is erased exactly
   once before any of its words are programmed. */
static bool StagingEnsurePageErased(NVM_STREAM *s, uint32_t byteOffset)
{
    uint32_t page = NVM_STG_BASE + (byteOffset & ~(NVM_PAGE_SIZE - 1U));

    if (s->pageErased && (page == s->lastErasedPage))
    {
        return true;
    }
    if (!NVM_PageErase(page))
    {
        s->failed = true;
        return false;
    }
    s->lastErasedPage = page;
    s->pageErased = true;
    return true;
}

bool NVM_StagingAppend(NVM_STREAM *s, const uint8_t *data, uint32_t len)
{
    if (s->failed)
    {
        return false;
    }

    while (len-- > 0U)
    {
        /* Accumulate 4 bytes into a word (little-endian). */
        s->wordBuf |= ((uint32_t)*data++) << (8U * s->wordBufLen);
        s->wordBufLen++;

        if (s->wordBufLen == NVM_WORD_SIZE)
        {
            if (!StagingEnsurePageErased(s, s->offset))
            {
                return false;
            }
            if (!NVM_WordProgram(NVM_STG_BASE + s->offset, s->wordBuf))
            {
                s->failed = true;
                return false;
            }
            s->offset += NVM_WORD_SIZE;
            s->wordBuf = 0U;
            s->wordBufLen = 0U;
        }
    }
    return true;
}

bool NVM_StagingFinish(NVM_STREAM *s)
{
    if (s->failed)
    {
        return false;
    }
    if (s->wordBufLen == 0U)
    {
        return true;
    }
    /* Zero-pad the trailing partial word. */
    while (s->wordBufLen < NVM_WORD_SIZE)
    {
        s->wordBuf |= 0x00UL << (8U * s->wordBufLen);
        s->wordBufLen++;
    }
    if (!StagingEnsurePageErased(s, s->offset))
    {
        return false;
    }
    if (!NVM_WordProgram(NVM_STG_BASE + s->offset, s->wordBuf))
    {
        s->failed = true;
        return false;
    }
    s->offset += NVM_WORD_SIZE;
    s->wordBufLen = 0U;
    return true;
}

/* --------------------------------------------------------------------------
   OTA flag page
   -------------------------------------------------------------------------- */
bool NVM_FlagWrite(uint32_t size, uint32_t crc)
{
    if (!NVM_PageErase(NVM_FLAG_PAGE))
    {
        return false;
    }
    if (!NVM_WordProgram(NVM_FLAG_PAGE + 0x00UL, NVM_OTA_MAGIC) ||
        !NVM_WordProgram(NVM_FLAG_PAGE + 0x04UL, size) ||
        !NVM_WordProgram(NVM_FLAG_PAGE + 0x08UL, crc))
    {
        return false;
    }
    return true;
}

bool NVM_FlagClear(void)
{
    return NVM_PageErase(NVM_FLAG_PAGE);
}
