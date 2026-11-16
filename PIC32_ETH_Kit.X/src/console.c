/*******************************************************************************
  Console Mirror Source File

  File Name:
    console.c

  Summary:
    Rolling in-RAM mirror of console output for the web dashboard.

  Description:
    The USB device port is not used (the board's USB port runs in host mode
    for mass-storage), so there is no USB CDC terminal. This module keeps a
    small rolling buffer of everything printed via Console_Print()/
    Console_Println() so the dashboard's console view and /api/status can
    show the boot log and runtime messages. Read-side APIs are inert stubs
    kept for source compatibility.
 ******************************************************************************/

#include "console.h"

static char g_mirrorBuf[CONSOLE_MIRROR_SIZE];
static uint32_t g_mirrorHead;
static uint32_t g_mirrorCount;

/* Output tap: every byte appended to the mirror is also offered to a
   registered sink (the TCP console on :2323) so live output streams to
   telnet clients. NULL = no sink (host tests, early boot). */
static void (*g_txHook)(char ch) = NULL;
static bool  g_sinkAttached = false;
static bool  g_sinkActive   = false;

/* Input ring fed by the TCP console; drained by Console_Read/GetChar. */
#define CONSOLE_INPUT_SIZE 64U
static char     g_inBuf[CONSOLE_INPUT_SIZE];
static uint16_t g_inHead;
static uint16_t g_inCount;

void Console_SetTxHook(void (*hook)(char ch))
{
    g_txHook = hook;
    g_sinkAttached = (hook != NULL);
    if (hook == NULL)
    {
        g_sinkActive = false;
    }
}

void Console_SinkSetActive(bool active)
{
    g_sinkActive = active && g_sinkAttached;
}

bool Console_InputPush(char ch)
{
    if (g_inCount >= CONSOLE_INPUT_SIZE)
    {
        return false;
    }
    g_inBuf[(uint16_t)((g_inHead + g_inCount) % CONSOLE_INPUT_SIZE)] = ch;
    g_inCount++;
    return true;
}

static void Console_MirrorPut(char ch)
{
    g_mirrorBuf[g_mirrorHead] = ch;
    g_mirrorHead = (g_mirrorHead + 1U) % CONSOLE_MIRROR_SIZE;
    if (g_mirrorCount < CONSOLE_MIRROR_SIZE)
    {
        g_mirrorCount++;
    }
    if (g_txHook != NULL)
    {
        g_txHook(ch);
    }
}

void Console_Initialize(void)
{
    g_mirrorHead = 0U;
    g_mirrorCount = 0U;
    g_inHead = 0U;
    g_inCount = 0U;
}

void Console_Tasks(void)
{
}

bool Console_IsUsbReady(void)
{
    return false;
}

bool Console_IsConnected(void)
{
    /* True only while a live sink client (TCP console) is attached. */
    return g_sinkActive;
}

uint32_t Console_Print(const char *str)
{
    uint32_t len = 0U;

    if (str == NULL)
    {
        return 0U;
    }

    while (str[len] != '\0')
    {
        Console_MirrorPut(str[len]);
        len++;
    }
    return len;
}

uint32_t Console_Println(const char *str)
{
    uint32_t len = Console_Print(str);
    Console_MirrorPut('\r');
    Console_MirrorPut('\n');
    return len + 2U;
}

uint32_t Console_MirrorCopy(char *dest, uint32_t destSize)
{
    uint32_t count;
    uint32_t start;

    if ((dest == NULL) || (destSize == 0U))
    {
        return 0U;
    }

    count = (g_mirrorCount < destSize) ? g_mirrorCount : destSize;
    start = (g_mirrorHead + CONSOLE_MIRROR_SIZE - count) %
            CONSOLE_MIRROR_SIZE;
    for (uint32_t i = 0U; i < count; i++)
    {
        dest[i] = g_mirrorBuf[(start + i) % CONSOLE_MIRROR_SIZE];
    }
    return count;
}

uint32_t Console_Read(char *buf, uint32_t bufSize)
{
    uint32_t n = 0U;

    if ((buf == NULL) || (bufSize == 0U))
    {
        return 0U;
    }
    while ((n < bufSize) && (g_inCount > 0U))
    {
        buf[n++] = g_inBuf[g_inHead];
        g_inHead = (uint16_t)((g_inHead + 1U) % CONSOLE_INPUT_SIZE);
        g_inCount--;
    }
    return n;
}

bool Console_HasData(void)
{
    return (g_inCount > 0U);
}

int32_t Console_GetChar(void)
{
    char ch;
    if (g_inCount == 0U)
    {
        return -1;
    }
    ch = g_inBuf[g_inHead];
    g_inHead = (uint16_t)((g_inHead + 1U) % CONSOLE_INPUT_SIZE);
    g_inCount--;
    return (int32_t)(uint8_t)ch;
}

#ifdef UNIT_TEST_HOST
void Console_TestReset(void)
{
    g_mirrorHead = 0U;
    g_mirrorCount = 0U;
    g_txHook = NULL;
    g_sinkAttached = false;
    g_sinkActive = false;
    g_inHead = 0U;
    g_inCount = 0U;
}
#endif
