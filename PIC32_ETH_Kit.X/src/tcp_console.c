#include "tcp_console.h"

#include "console.h"
#include "definitions.h"

#define TCP_CONSOLE_PORT      2323U
#define TCP_CONSOLE_FIFO_SIZE 512U
#define TCP_CONSOLE_RX_CHUNK  64U

static TCP_SOCKET g_sock = INVALID_SOCKET;

/* TX fifo: Console_Print runs in arbitrary call contexts (drivers,
   HTTP handlers) and must never block on TCP window space, so output is
   queued here and drained by TcpConsole_Tasks(). */
static uint8_t  g_fifo[TCP_CONSOLE_FIFO_SIZE];
static uint16_t g_fifoHead;
static uint16_t g_fifoCount;

static bool g_greeted = false;

static void TcpConsole_FifoPut(uint8_t b)
{
    if (g_fifoCount >= TCP_CONSOLE_FIFO_SIZE)
    {
        return;   /* drop: console output is best-effort */
    }
    g_fifo[(uint16_t)((g_fifoHead + g_fifoCount) % TCP_CONSOLE_FIFO_SIZE)] = b;
    g_fifoCount++;
}

/* TX hook registered with console.c — called once per mirrored byte. */
static void TcpConsole_CharOut(char ch)
{
    TcpConsole_FifoPut((uint8_t)ch);
}

void TcpConsole_Initialize(void)
{
    g_sock     = INVALID_SOCKET;
    g_fifoHead = 0U;
    g_fifoCount = 0U;
    g_greeted  = false;
    Console_SetTxHook(TcpConsole_CharOut);
}

bool TcpConsole_IsConnected(void)
{
    return (g_sock != INVALID_SOCKET) && TCPIP_TCP_IsConnected(g_sock);
}

static void TcpConsole_Greet(void)
{
    static const char banner[] =
        "\r\nPIC32MX795 console - telnet :2323\r\n"
        "type 'help' for commands, Ctrl-] to quit\r\n> ";
    char tail[CONSOLE_MIRROR_SIZE];
    uint32_t n;
    uint32_t i;

    for (i = 0U; i < sizeof(banner) - 1U; i++)
    {
        TcpConsole_FifoPut((uint8_t)banner[i]);
    }

    n = Console_MirrorCopy(tail, sizeof(tail));
    for (i = 0U; i < n; i++)
    {
        TcpConsole_FifoPut((uint8_t)tail[i]);
    }
    g_greeted = true;
}

static void TcpConsole_ServiceRx(void)
{
    uint8_t  buf[TCP_CONSOLE_RX_CHUNK];
    uint16_t ready = TCPIP_TCP_GetIsReady(g_sock);
    uint16_t n;
    uint16_t i;

    if (ready == 0U)
    {
        return;
    }
    if (ready > (uint16_t)sizeof(buf))
    {
        ready = (uint16_t)sizeof(buf);
    }
    n = TCPIP_TCP_ArrayGet(g_sock, buf, ready);

    for (i = 0U; i < n; i++)
    {
        uint8_t b = buf[i];
        if (b == '\r')
        {
            continue;                    /* swallow CR; LF drives the line */
        }
        if (b == '\n')
        {
            (void)Console_InputPush('\n');
            TcpConsole_FifoPut('\r');
            TcpConsole_FifoPut('\n');
            continue;
        }
        if (b == 0xFFU)                  /* telnet IAC: swallow negotiation */
        {
            /* IAC + verb; WILL/DO/WONT/DONT carry a third option byte. */
            if ((i + 1U) < n)
            {
                uint8_t verb = buf[i + 1U];
                i++;
                if (((verb >= 251U) && (verb <= 254U)) && ((i + 1U) < n))
                {
                    i++;
                }
            }
            continue;
        }
        (void)Console_InputPush((char)b);
        TcpConsole_FifoPut(b);          /* local echo */
    }
}

static void TcpConsole_DrainTx(void)
{
    while (g_fifoCount > 0U)
    {
        uint16_t room = TCPIP_TCP_PutIsReady(g_sock);
        uint16_t n;
        uint16_t written;
        if (room == 0U)
        {
            return;
        }
        n = (g_fifoCount < room) ? g_fifoCount : room;
        written = TCPIP_TCP_ArrayPut(
            g_sock,
            &g_fifo[g_fifoHead],
            n);
        if (written == 0U)
        {
            return;
        }
        g_fifoHead = (uint16_t)((g_fifoHead + written) % TCP_CONSOLE_FIFO_SIZE);
        g_fifoCount = (uint16_t)(g_fifoCount - written);
    }
}

void TcpConsole_Tasks(void)
{
    if (g_sock == INVALID_SOCKET)
    {
        g_sock = TCPIP_TCP_ServerOpen(IP_ADDRESS_TYPE_IPV4,
                                      (uint16_t)TCP_CONSOLE_PORT, NULL);
        if (g_sock == INVALID_SOCKET)
        {
            return;
        }
        {
            uint16_t sz = 512U;
            (void)TCPIP_TCP_OptionsSet(g_sock, TCP_OPTION_RX_BUFF, &sz);
        }
        g_fifoHead  = 0U;
        g_fifoCount = 0U;
        g_greeted   = false;
        return;
    }

    (void)TCPIP_TCP_WasReset(g_sock);
    if (!TCPIP_TCP_IsConnected(g_sock))
    {
        g_sock     = INVALID_SOCKET;
        g_fifoHead = 0U;
        g_fifoCount = 0U;
        g_greeted  = false;
        Console_SinkSetActive(false);
        return;
    }

    if (!g_greeted)
    {
        Console_SinkSetActive(true);
        TcpConsole_Greet();
    }

    TcpConsole_ServiceRx();
    TcpConsole_DrainTx();
    (void)TCPIP_TCP_Flush(g_sock);
}

#ifdef UNIT_TEST_HOST
void TcpConsole_TestReset(void)
{
    g_sock      = INVALID_SOCKET;
    g_fifoHead  = 0U;
    g_fifoCount = 0U;
    g_greeted   = false;
    Console_SinkSetActive(false);
}
#endif
