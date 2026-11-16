/*******************************************************************************
  PIC32MX795F512L OTA Bootloader

  Lives in boot flash (crt0/reset/vectors) plus the first 8 KB of program
  flash. On every boot it checks the OTA flag page:

    flag valid + staged image CRC ok  -> copy staging -> app region, verify,
                                         clear flag, jump to the application
    flag invalid / CRC mismatch       -> clear flag (if any), jump to app
    swap/verify failure               -> fast error blink (ICSP recovery)

  It intentionally touches nothing else: no USB, no Ethernet, no timers, no
  interrupts. The application owns all peripherals and re-initializes them
  from scratch via its own (relocated) crt0 at 0x9D002000.

  Flash map (must match p32MX795F512L_app.ld in the application project):
    0x9D000000  bootloader code (8 KB)
    0x9D002000  application     (244 KB)
    0x9D03F000  OTA staging     (252 KB)
    0x9D07E000  settings page   (4 KB)
    0x9D07F000  OTA flag page   (4 KB)
*******************************************************************************/

#include <stdint.h>
#include <stdbool.h>
#include <xc.h>

/* --------------------------------------------------------------------------
   Configuration words - identical to the application's (initialization.c).
   The bootloader is the primary ICSP image, so it owns the config words.
   The FMIIEN pragma is broken in XC32 v5.10 / PIC32MX_DFP 1.6.369 (it only
   controls bit 0 instead of bit 24), so DEVCFG3 is written as a raw word:
   USERID=0xFFFE, FSRSSEL=7, FMIIEN=0 (RMII), FETHIO=0, rest=1 => 0xFCFFFFFE.
   -------------------------------------------------------------------------- */
/*** DEVCFG0 ***/
#pragma config DEBUG =      OFF
#pragma config ICESEL =     ICS_PGx2
#pragma config PWP =        OFF
#pragma config BWP =        OFF
#pragma config CP =         OFF

/*** DEVCFG1 ***/
#pragma config FNOSC =      PRIPLL
#pragma config FPBDIV =     DIV_1
#pragma config FSOSCEN =    ON
#pragma config IESO =       ON
#pragma config POSCMOD =    XT
#pragma config OSCIOFNC =   ON
#pragma config FCKSM =      CSDCMD
#pragma config WDTPS =      PS1048576
#pragma config FWDTEN =     OFF

/*** DEVCFG2 ***/
#pragma config FPLLIDIV =   DIV_2
#pragma config FPLLMUL =    MUL_20
#pragma config FPLLODIV =   DIV_1
#pragma config UPLLEN =     ON
#pragma config UPLLIDIV =   DIV_2

/*** DEVCFG3 ***/
__attribute__((section(".config_BFC02FF0"), used))
const uint32_t __DEVCFG3_manual = 0xFCFFFFFE;

/* --------------------------------------------------------------------------
   Flash map
   -------------------------------------------------------------------------- */
#define BL_BASE       0x9D000000UL
#define BL_LENGTH     0x2000UL      /* 8 KB bootloader code region          */
#define APP_BASE      0x9D002000UL
#define APP_LENGTH    0x3D000UL     /* 244 KB application region            */
#define STG_BASE      0x9D03F000UL
#define STG_LENGTH    0x3F000UL     /* 252 KB staging region                */
#define FLAG_PAGE     0x9D07F000UL

#define OTA_MAGIC     0x4F544131UL  /* "OTA1"                               */

#define FLAG_MAGIC    (*(volatile uint32_t *)(FLAG_PAGE + 0x00UL))
#define FLAG_SIZE     (*(volatile uint32_t *)(FLAG_PAGE + 0x04UL))
#define FLAG_CRC      (*(volatile uint32_t *)(FLAG_PAGE + 0x08UL))

/* --------------------------------------------------------------------------
   PIC32MX NVM controller (per PIC32MX795F512L DFP: NVMCON=0xBF80F400,
   NVMKEY=0xBF80F410, NVMADDR=0xBF80F420, NVMDATA=0xBF80F430).
   Opcodes (NVMOP): 0x1 word program, 0x4 page erase.
   Addresses passed to the controller must be PHYSICAL.
   -------------------------------------------------------------------------- */
#define NVMCON       (*(volatile uint32_t *)0xBF80F400UL)
#define NVMCONCLR    (*(volatile uint32_t *)0xBF80F404UL)
#define NVMCONSET    (*(volatile uint32_t *)0xBF80F408UL)
#define NVMKEY       (*(volatile uint32_t *)0xBF80F410UL)
#define NVMADDR      (*(volatile uint32_t *)0xBF80F420UL)
#define NVMDATA      (*(volatile uint32_t *)0xBF80F430UL)

#define NVM_WR        0x8000UL   /* NVMCON<15>: start operation            */
#define NVM_WREN      0x4000UL   /* NVMCON<14>: write enable               */
#define NVM_ERRMASK   0x6000UL   /* NVMERR(13) | LVDERR(12)                */
#define NVMOP_WORD_PROG   0x0001UL
#define NVMOP_PAGE_ERASE  0x0004UL

#define PAGE_SIZE     4096UL
#define VIRT2PHYS(a)  ((a) & 0x1FFFFFFFUL)

/* LEDs: LED1=RD0, LED2=RD1, LED3=RD2 (per bsp.h) */
#define LEDS_TRIS_CLR()  (TRISDCLR = 0x7UL)
#define LEDS_OFF()       (LATDCLR  = 0x7UL)
#define LEDS_ON()        (LATDSET  = 0x7UL)
#define LED1_TOGGLE()    (LATDINV  = 0x1UL)

static void DelayMs(uint32_t ms)
{
    /* ~5 cycles per iteration at 80 MHz -> 16 iterations/us */
    volatile uint32_t n = ms * 16000UL;
    while (n-- > 0U) { }
}

static bool NvmOp(uint32_t op, uint32_t physAddr, uint32_t data)
{
    bool ok;

    NVMCON = NVM_WREN | op;
    NVMADDR = physAddr;
    if (op == NVMOP_WORD_PROG)
    {
        NVMDATA = data;
    }
    NVMKEY = 0xAA996655UL;
    NVMKEY = 0x556699AAUL;
    NVMCONSET = NVM_WR;
    while ((NVMCON & NVM_WR) != 0U) { }   /* CPU stalls on flash fetch anyway */
    NVMCONCLR = NVM_WREN;

    ok = ((NVMCON & NVM_ERRMASK) == 0U);
    NVMCONCLR = NVM_ERRMASK;
    return ok;
}

static bool NvmPageErase(uint32_t virtAddr)
{
    return NvmOp(NVMOP_PAGE_ERASE, VIRT2PHYS(virtAddr & ~(PAGE_SIZE - 1U)), 0U);
}

static bool NvmWordProgram(uint32_t virtAddr, uint32_t data)
{
    return NvmOp(NVMOP_WORD_PROG, VIRT2PHYS(virtAddr), data);
}

/* Reflected CRC32 (poly 0xEDB88320), identical implementation in the app. */
static uint32_t Crc32(const uint8_t *d, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFUL;
    while (n-- > 0U)
    {
        c ^= (uint32_t)*d++;
        for (uint32_t k = 0U; k < 8U; k++)
        {
            c = (c >> 1U) ^ ((c & 1UL) != 0UL ? 0xEDB88320UL : 0UL);
        }
    }
    return ~c;
}

/* Erase the flag page -> magic reads back 0xFFFFFFFF (invalid). */
static void FlagClear(void)
{
    (void)NvmPageErase(FLAG_PAGE);
}

/* Copy the staged image into the application region, verifying CRC at
   every stage. The staging CRC is checked BEFORE the app region is touched,
   so a bad upload never destroys the running application. */
static bool SwapApp(void)
{
    uint32_t size = FLAG_SIZE;
    uint32_t crc  = FLAG_CRC;

    if ((size == 0U) || (size > STG_LENGTH) || ((size & 3UL) != 0U))
    {
        return false;
    }
    if (Crc32((const uint8_t *)STG_BASE, size) != crc)
    {
        return false;
    }

    uint32_t pages = (size + PAGE_SIZE - 1U) / PAGE_SIZE;
    for (uint32_t p = 0U; p < pages; p++)
    {
        if (!NvmPageErase(APP_BASE + (p * PAGE_SIZE)))
        {
            return false;
        }
    }

    const uint32_t *src = (const uint32_t *)STG_BASE;
    uint32_t words = size / 4U;
    for (uint32_t w = 0U; w < words; w++)
    {
        if (!NvmWordProgram(APP_BASE + (w * 4U), src[w]))
        {
            return false;
        }
        if ((w & 0x3FFUL) == 0UL)   /* blink LED1 while programming */
        {
            LED1_TOGGLE();
        }
    }

    return (Crc32((const uint8_t *)APP_BASE, size) == crc);
}

static void JumpToApp(void)
{
    __builtin_disable_interrupts();
    ((void (*)(void))APP_BASE)();
}

int main(void)
{
    LEDS_TRIS_CLR();

    /* Brief all-LED marker so a bootloader boot is visible from the bench */
    LEDS_ON();
    DelayMs(120);
    LEDS_OFF();

    if (FLAG_MAGIC == OTA_MAGIC)
    {
        /* Validate the staged image BEFORE SwapApp touches the app region.
           A bad upload must fall back to the existing application, not
           brick the board. */
        uint32_t vSize = FLAG_SIZE;
        uint32_t vCrc  = FLAG_CRC;
        bool valid = ((vSize != 0U) && (vSize <= STG_LENGTH) &&
                      ((vSize & 3UL) == 0U) &&
                      (Crc32((const uint8_t *)STG_BASE, vSize) == vCrc));
        if (!valid)
        {
            FlagClear();
            JumpToApp();
        }
        if (SwapApp())
        {
            FlagClear();            /* consume the request */
            JumpToApp();
        }
        /* Swap failed AFTER the app region was erased/programmed - the app
           is gone; blink all LEDs forever. Recovery = ICSP reflash. */
        LEDS_ON();
        while (true)
        {
            LEDS_OFF();
            DelayMs(80);
            LEDS_ON();
            DelayMs(80);
        }
    }

    if (FLAG_MAGIC != 0xFFFFFFFFUL)
    {
        FlagClear();                /* stale/garbage flag - clean up */
    }

    JumpToApp();
    while (true) { }                /* unreachable */
}
