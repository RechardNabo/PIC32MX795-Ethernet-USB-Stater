#include "webhook.h"

#include <stdio.h>
#include <string.h>

#include "definitions.h"
#include "main.h"

/* ------------------------------------------------------------------ */
/* Bounds                                                              */
/* ------------------------------------------------------------------ */
#define WHK_MAX_PATH     63U
#define WHK_MAX_BODY     255U
#define WHK_TIMEOUT_MS   5000UL
#define WHK_DEFAULT_PATH "/"

static TCP_SOCKET g_sock       = INVALID_SOCKET;
static WhkState   g_state      = WHK_IDLE;
static int        g_result     = 0;
static uint32_t   g_deadlineMs = 0U;
static uint32_t   g_sentCnt    = 0U;
static uint32_t   g_failCnt    = 0U;

static char  g_ipStr[16];
static char  g_path[WHK_MAX_PATH + 1U];
static char  g_body[WHK_MAX_BODY + 1U];
static char  g_req[384];      /* full HTTP request, built once */
static size_t g_reqLen        = 0U;
static size_t g_reqPos        = 0U;

void Webhook_Initialize(void)
{
    g_sock    = INVALID_SOCKET;
    g_state   = WHK_IDLE;
    g_result  = 0;
    g_sentCnt = 0U;
    g_failCnt = 0U;
    g_reqLen  = 0U;
    g_reqPos  = 0U;
}

static void WhkFail(int code)
{
    if (g_sock != INVALID_SOCKET)
    {
        (void)TCPIP_TCP_Close(g_sock);
        g_sock = INVALID_SOCKET;
    }
    g_result = code;
    g_state  = WHK_DONE;
    g_failCnt++;
}

static void WhkDone(void)
{
    if (g_sock != INVALID_SOCKET)
    {
        (void)TCPIP_TCP_Close(g_sock);
        g_sock = INVALID_SOCKET;
    }
    g_state  = WHK_DONE;
    g_result = 1;
    g_sentCnt++;
}

static bool WhkParseIpv4(const char *s, IP_MULTI_ADDRESS *ip)
{
    unsigned o[4];
    int n = 0;
    const char *p = s;

    if ((s == NULL) || (strlen(s) < 7U) || (strlen(s) > 15U))
    {
        return false;
    }
    while (n < 4)
    {
        unsigned v = 0U;
        int digits = 0;
        while ((*p >= '0') && (*p <= '9') && (digits < 3))
        {
            v = v * 10U + (unsigned)(*p - '0');
            p++;
            digits++;
        }
        if ((digits == 0) || (v > 255U))
        {
            return false;
        }
        o[n++] = v;
        if (n < 4)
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
    ip->v4Add.v[0] = (uint8_t)o[0];
    ip->v4Add.v[1] = (uint8_t)o[1];
    ip->v4Add.v[2] = (uint8_t)o[2];
    ip->v4Add.v[3] = (uint8_t)o[3];
    return true;
}

bool Webhook_Send(const char *ipStr, uint16_t port,
                  const char *path, const char *body)
{
    IP_MULTI_ADDRESS remote;
    size_t pathLen;
    size_t bodyLen;

    if (g_state != WHK_IDLE)
    {
        return false;                       /* one in flight at a time */
    }
    if (!WhkParseIpv4(ipStr, &remote))
    {
        g_result = -4;
        g_failCnt++;
        return false;
    }
    if (port == 0U)
    {
        return false;
    }
    if (path == NULL)
    {
        path = WHK_DEFAULT_PATH;
    }
    pathLen = strlen(path);
    if ((pathLen == 0U) || (pathLen > WHK_MAX_PATH) || (path[0] != '/')
        || (strchr(path, ' ') != NULL))
    {
        g_result = -4;
        g_failCnt++;
        return false;
    }
    if (body == NULL)
    {
        body = "{\"src\":\"pic32\",\"evt\":\"webhook\"}";
    }
    bodyLen = strlen(body);
    if (bodyLen > WHK_MAX_BODY)
    {
        g_result = -4;
        g_failCnt++;
        return false;
    }

    (void)strncpy(g_ipStr, ipStr, sizeof(g_ipStr) - 1U);
    g_ipStr[sizeof(g_ipStr) - 1U] = '\0';
    (void)strncpy(g_path, path, sizeof(g_path) - 1U);
    g_path[sizeof(g_path) - 1U] = '\0';
    (void)strncpy(g_body, body, sizeof(g_body) - 1U);
    g_body[sizeof(g_body) - 1U] = '\0';

    /* Build the full request once; streamed out in WHK_SEND. */
    {
        int n = snprintf(g_req, sizeof(g_req),
            "POST %s HTTP/1.0\r\n"
            "Host: %s\r\n"
            "Content-Type: application/json\r\n"
            "Content-Length: %u\r\n"
            "Connection: close\r\n"
            "\r\n"
            "%s",
            g_path, g_ipStr, (unsigned)bodyLen, g_body);
        if ((n <= 0) || ((size_t)n >= sizeof(g_req)))
        {
            g_result = -4;
            g_failCnt++;
            return false;
        }
        g_reqLen = (size_t)n;
    }
    g_reqPos = 0U;
    g_result = 0;

    g_sock = TCPIP_TCP_ClientOpen(IP_ADDRESS_TYPE_IPV4, port, &remote);
    if (g_sock == INVALID_SOCKET)
    {
        WhkFail(-1);
        return false;
    }
    g_state      = WHK_CONNECT;
    g_deadlineMs = Main_GetUptimeMs() + WHK_TIMEOUT_MS;
    return true;
}

void Webhook_Tasks(void)
{
    uint32_t now;

    switch (g_state)
    {
        case WHK_CONNECT:
            if (!TCPIP_TCP_IsConnected(g_sock))
            {
                if (!TCPIP_TCP_Connect(g_sock))
                {
                    WhkFail(-1);
                    return;
                }
            }
            else
            {
                g_state = WHK_SEND;
            }
            break;

        case WHK_SEND:
            while (g_reqPos < g_reqLen)
            {
                uint16_t chunk = (uint16_t)(g_reqLen - g_reqPos);
                uint16_t room  = TCPIP_TCP_PutIsReady(g_sock);
                if (room == 0U)
                {
                    break;
                }
                if (chunk > room)
                {
                    chunk = room;
                }
                (void)TCPIP_TCP_ArrayPut(g_sock,
                                         (const uint8_t *)g_req + g_reqPos, chunk);
                g_reqPos += chunk;
            }
            if (g_reqPos >= g_reqLen)
            {
                (void)TCPIP_TCP_Flush(g_sock);
                g_state      = WHK_DRAIN;
                g_deadlineMs = Main_GetUptimeMs() + WHK_TIMEOUT_MS;
            }
            break;

        case WHK_DRAIN:
            /* Peer closes after responding (Connection: close). Drain any
               remaining RX briefly, then declare success — we only care
               that the request was fully handed to the stack. */
            {
                uint8_t drain[64];
                uint16_t ready = TCPIP_TCP_GetIsReady(g_sock);
                if (ready > 0U)
                {
                    uint16_t c = ready > (uint16_t)sizeof(drain)
                                 ? (uint16_t)sizeof(drain) : ready;
                    (void)TCPIP_TCP_ArrayGet(g_sock, drain, c);
                }
            }
            if (!TCPIP_TCP_IsConnected(g_sock))
            {
                WhkDone();
            }
            break;

        default:
            break;
    }

    now = Main_GetUptimeMs();
    if (((g_state == WHK_CONNECT) || (g_state == WHK_SEND)
         || (g_state == WHK_DRAIN)) && ((int32_t)(now - g_deadlineMs) > 0))
    {
        WhkFail(-3);
    }
}

WhkState Webhook_GetState(void)   { return g_state; }
int      Webhook_GetResult(void)  { return g_result; }
uint32_t Webhook_GetSentCount(void) { return g_sentCnt; }
uint32_t Webhook_GetFailCount(void) { return g_failCnt; }

#ifdef UNIT_TEST_HOST
void Webhook_TestReset(void)
{
    if (g_sock != INVALID_SOCKET)
    {
        (void)TCPIP_TCP_Close(g_sock);
    }
    g_sock = INVALID_SOCKET;
    g_state = WHK_IDLE;
    g_result = 0;
    g_sentCnt = 0U;
    g_failCnt = 0U;
    g_reqLen = g_reqPos = 0U;
}
#endif
