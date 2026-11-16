#include "ntp.h"

#include <stdio.h>
#include <string.h>

#include "definitions.h"
#include "main.h"
#include "ethernet.h"
#include "settings.h"

#define NTP_PORT            123U
#define NTP_PACKET_LEN      48U
#define NTP_FIRST_DELAY_MS  10000U
#define NTP_SYNC_INTERVAL   3600000U   /* 1 hour */
#define NTP_RETRY_MS        60000U     /* after a failed exchange */
#define NTP_RX_TIMEOUT_MS   5000U
#define NTP_UNIX_OFFSET     2208988800UL  /* 1900 -> 1970 */

/* Default: time.nist.gov anycast (no DNS available). */
static uint8_t g_server[4] = { 129U, 6U, 15U, 28U };

static int32_t  g_sock       = INVALID_UDP_SOCKET;
static uint32_t g_nextSyncMs;
static uint32_t g_lastSyncMs;
static uint32_t g_reqSentMs;
static uint32_t g_unixTime;
static bool     g_synced     = false;
static uint32_t g_polls;
static uint32_t g_rx;
static uint32_t g_errs;

static void NTP_CloseSocket(void)
{
    if (g_sock != INVALID_UDP_SOCKET)
    {
        (void)TCPIP_UDP_Close(g_sock);
        g_sock = INVALID_UDP_SOCKET;
    }
}

void NTP_Initialize(void)
{
    uint8_t saved[4];

    g_sock       = INVALID_UDP_SOCKET;
    g_nextSyncMs = Main_GetUptimeMs() + NTP_FIRST_DELAY_MS;
    g_lastSyncMs = 0U;
    g_reqSentMs  = 0U;
    g_unixTime   = 0U;
    g_synced     = false;
    g_polls = 0U;
    g_rx    = 0U;
    g_errs  = 0U;

    /* A persisted custom server overrides the compiled default. */
    if (SETTINGS_NtpServerGet(saved))
    {
        g_server[0] = saved[0];
        g_server[1] = saved[1];
        g_server[2] = saved[2];
        g_server[3] = saved[3];
    }
}

bool NTP_IsSynced(void)
{
    return g_synced;
}

uint32_t NTP_GetUnixTime(void)
{
    return g_unixTime;
}

uint32_t NTP_PollCount(void)      { return g_polls; }
uint32_t NTP_RxCount(void)        { return g_rx; }
uint32_t NTP_ErrCount(void)       { return g_errs; }

uint32_t NTP_SecsSinceSync(void)
{
    return (Main_GetUptimeMs() - g_lastSyncMs) / 1000U;
}

uint32_t NTP_SecsToNextSync(void)
{
    uint32_t now = Main_GetUptimeMs();
    if (now >= g_nextSyncMs)
    {
        return 0U;
    }
    return (g_nextSyncMs - now) / 1000U;
}

bool NTP_SetServer(const char *ipStr)
{
    uint8_t  ip[4];
    uint32_t val = 0U;
    uint8_t  part = 0U;
    uint8_t  digits = 0U;
    const char *p = ipStr;

    if (p == NULL)
    {
        return false;
    }
    while (part < 4U)
    {
        if ((*p < '0') || (*p > '9'))
        {
            return false;
        }
        val = 0U;
        digits = 0U;
        while ((*p >= '0') && (*p <= '9') && (digits < 4U))
        {
            val = (val * 10U) + (uint32_t)(*p - '0');
            p++;
            digits++;
        }
        if ((digits == 0U) || (val > 255U))
        {
            return false;
        }
        ip[part++] = (uint8_t)val;
        if (part < 4U)
        {
            if (*p != '.')
            {
                return false;
            }
            p++;
        }
    }
    if (*p != '\0')
    {
        return false;
    }
    g_server[0] = ip[0];
    g_server[1] = ip[1];
    g_server[2] = ip[2];
    g_server[3] = ip[3];
    SETTINGS_NtpServerSet(ip);
    (void)SETTINGS_Save();
    return true;
}

void NTP_GetServer(char *buf, size_t bufSize)
{
    if ((buf == NULL) || (bufSize < 16U))
    {
        return;
    }
    (void)snprintf(buf, bufSize, "%u.%u.%u.%u",
                   (unsigned)g_server[0], (unsigned)g_server[1],
                   (unsigned)g_server[2], (unsigned)g_server[3]);
}

void NTP_RequestSync(void)
{
    g_nextSyncMs = Main_GetUptimeMs();
}

void NTP_SetServerDefault(void)
{
    g_server[0] = 129U; g_server[1] = 6U; g_server[2] = 15U; g_server[3] = 28U;
    SETTINGS_NtpServerSet(NULL);
    (void)SETTINGS_Save();
}

/* Parse a 48-byte SNTP server reply; returns unix seconds or 0. */
static uint32_t NTP_ParseReply(const uint8_t *pkt, uint16_t len)
{
    uint32_t secs;
    if ((pkt == NULL) || (len < NTP_PACKET_LEN))
    {
        return 0U;
    }
    /* Mode field (bits 0-2) must be server(4) or broadcast(5). */
    if (((pkt[0] & 0x07U) != 4U) && ((pkt[0] & 0x07U) != 5U))
    {
        return 0U;
    }
    /* Stratum 0 is "unspecified" — reject. */
    if (pkt[1] == 0U)
    {
        return 0U;
    }
    secs = ((uint32_t)pkt[40] << 24) | ((uint32_t)pkt[41] << 16) |
           ((uint32_t)pkt[42] << 8)  |  (uint32_t)pkt[43];
    if (secs <= NTP_UNIX_OFFSET)
    {
        return 0U;
    }
    return secs - NTP_UNIX_OFFSET;
}

static void NTP_SendRequest(void)
{
    IP_MULTI_ADDRESS remote;
    uint8_t         pkt[NTP_PACKET_LEN];

    remote.v4Add.v[0] = g_server[0];
    remote.v4Add.v[1] = g_server[1];
    remote.v4Add.v[2] = g_server[2];
    remote.v4Add.v[3] = g_server[3];

    g_sock = TCPIP_UDP_ClientOpen(IP_ADDRESS_TYPE_IPV4,
                                  (UDP_PORT)NTP_PORT, &remote);
    if (g_sock == INVALID_UDP_SOCKET)
    {
        g_errs++;
        g_nextSyncMs = Main_GetUptimeMs() + NTP_RETRY_MS;
        return;
    }

    (void)memset(pkt, 0, sizeof(pkt));
    pkt[0] = 0x1BU;   /* LI=0, VN=3, Mode=3 (client) */
    if (TCPIP_UDP_ArrayPut(g_sock, pkt, NTP_PACKET_LEN) == 0U)
    {
        NTP_CloseSocket();
        g_errs++;
        g_nextSyncMs = Main_GetUptimeMs() + NTP_RETRY_MS;
        return;
    }
    g_reqSentMs = Main_GetUptimeMs();
    g_polls++;
}

static void NTP_PumpRx(void)
{
    uint8_t  pkt[NTP_PACKET_LEN];
    uint16_t ready = TCPIP_UDP_GetIsReady(g_sock);
    uint16_t n;
    uint32_t unix;

    if (ready == 0U)
    {
        if ((Main_GetUptimeMs() - g_reqSentMs) >= NTP_RX_TIMEOUT_MS)
        {
            NTP_CloseSocket();
            g_errs++;
            g_nextSyncMs = Main_GetUptimeMs() + NTP_RETRY_MS;
        }
        return;
    }
    if (ready > (uint16_t)sizeof(pkt))
    {
        ready = (uint16_t)sizeof(pkt);
    }
    n = TCPIP_UDP_ArrayGet(g_sock, pkt, ready);
    unix = NTP_ParseReply(pkt, n);
    if (unix != 0U)
    {
        g_unixTime = unix;
        g_synced    = true;
        g_lastSyncMs = Main_GetUptimeMs();
        g_nextSyncMs = g_lastSyncMs + NTP_SYNC_INTERVAL;
        g_rx++;
    }
    else
    {
        g_errs++;
        g_nextSyncMs = Main_GetUptimeMs() + NTP_RETRY_MS;
    }
    NTP_CloseSocket();
}

void NTP_Tasks(void)
{
    uint32_t now = Main_GetUptimeMs();

    if (g_sock != INVALID_UDP_SOCKET)
    {
        NTP_PumpRx();
        return;
    }
    if (!Ethernet_IsLinkUp() || (now < g_nextSyncMs))
    {
        return;
    }
    NTP_SendRequest();
}

#ifdef UNIT_TEST_HOST
void NTP_TestReset(void)
{
    NTP_Initialize();
    g_server[0] = 129U; g_server[1] = 6U; g_server[2] = 15U; g_server[3] = 28U;
}
#endif
