#include "modbus.h"
#include "definitions.h"
#include "can.h"
#include "settings.h"
#include "usb_storage.h"
#include "main.h"
#include <string.h>

extern uint32_t RCON_ResetCauseGet(void);

#define MBAP_HEADER_LEN   7U
#define MB_UNIT_OFFSET    6U
#define MB_LEN_OFFSET     4U
#define FC_READ_HOLDING   0x03U
#define FC_READ_INPUT     0x04U
#define FC_WRITE_SINGLE   0x06U
#define FC_WRITE_MULTI    0x10U
#define EXC_ILLEGAL_FC    0x01U
#define EXC_ILLEGAL_ADDR  0x02U
#define EXC_ILLEGAL_VALUE 0x03U

#define REG_MAX_ADDR      249U
#define REG_MAGIC         0x4D42U

static TCP_SOCKET g_sock = INVALID_SOCKET;
static uint8_t    g_rx[MBAP_HEADER_LEN + 254U];
static uint16_t   g_rxLen = 0U;
static uint8_t    g_resp[266U];
static uint16_t   g_respLen = 0U;
static bool       g_respPending = false;
static uint16_t   g_nodeId = 1U;
static uint8_t    g_fwMaj = 0U, g_fwMin = 0U, g_fwPat = 0U;

static void Modbus_ParseVersion(void)
{
    /* FW_VERSION looks like "1.3.8-usbhost" — parse leading digits only
       (avoids pulling the scanf machinery into flash). */
    const char *p = FW_VERSION;
    unsigned vals[3] = {0U, 0U, 0U};
    uint8_t  idx = 0U;
    while ((*p != '\0') && (idx < 3U))
    {
        if ((*p >= '0') && (*p <= '9'))
        {
            vals[idx] = (vals[idx] * 10U) + (unsigned)(*p - '0');
        }
        else if (*p == '.')
        {
            idx++;
        }
        else
        {
            break;
        }
        p++;
    }
    g_fwMaj = (uint8_t)(vals[0] & 0xFFU);
    g_fwMin = (uint8_t)(vals[1] & 0xFFU);
    g_fwPat = (uint8_t)(vals[2] & 0xFFU);
}

void Modbus_Init(void)
{
    uint16_t saved = SETTINGS_NodeIdGet();
    Modbus_ParseVersion();
    g_nodeId = (saved != 0U) ? saved : 1U;
}

void Modbus_TestReset(void)
{
    g_sock = INVALID_SOCKET;
    g_rxLen = 0U;
    g_respLen = 0U;
    g_respPending = false;
}

uint16_t Modbus_NodeIdGet(void)
{
    return g_nodeId;
}

bool Modbus_NodeIdSet(uint16_t id)
{
    if ((id < 1U) || (id > MODBUS_MAX_ADVERTISED))
    {
        return false;
    }
    g_nodeId = id;
    return true;
}

static uint32_t Modbus_UptimeSeconds(void)
{
    return Main_GetUptimeMs() / 1000U;
}

static void Modbus_IpOctets(uint8_t o[4])
{
    uint32_t ip = 0U;
    TCPIP_NET_HANDLE h = TCPIP_STACK_NetHandleGet("eth0");
    IPV4_ADDR a;
    if (h != NULL)
    {
        ip = TCPIP_STACK_NetAddress(h);
    }
    a.Val = ip;
    memcpy(o, a.v, 4U);
}

uint16_t Modbus_ReadRegister(uint16_t addr, bool *ok)
{
    uint8_t o[4];
    uint32_t v32;
    uint32_t txOk, txFail, rxCnt;
    uint8_t  txErr, rxErr;

    *ok = true;
    switch (addr)
    {
        case 0:  return REG_MAGIC;
        case 1:  return (uint16_t)g_fwMaj;
        case 2:  return (uint16_t)g_fwMin;
        case 3:  return (uint16_t)g_fwPat;
        case 4:  v32 = Modbus_UptimeSeconds(); return (uint16_t)(v32 & 0xFFFFU);
        case 5:  v32 = Modbus_UptimeSeconds(); return (uint16_t)(v32 >> 16);
        case 6: case 7: case 8:
            Modbus_IpOctets(o);
            return (uint16_t)o[addr - 6U];
        case 10: return g_nodeId;
        case 12: return (uint16_t)RCON_ResetCauseGet();
        case 20: case 21:
            CAN_StatsGet(&txOk, &txFail, &rxCnt, &txErr, &rxErr);
            return (addr == 20U) ? (uint16_t)(txOk & 0xFFFFU)
                                 : (uint16_t)(txOk >> 16);
        case 22: case 23:
            CAN_StatsGet(&txOk, &txFail, &rxCnt, &txErr, &rxErr);
            return (addr == 22U) ? (uint16_t)(txFail & 0xFFFFU)
                                 : (uint16_t)(txFail >> 16);
        case 24: case 25:
            CAN_StatsGet(&txOk, &txFail, &rxCnt, &txErr, &rxErr);
            return (addr == 24U) ? (uint16_t)(rxCnt & 0xFFFFU)
                                 : (uint16_t)(rxCnt >> 16);
        case 26: return (uint16_t)CAN_StateGet();
        case 27: return (uint16_t)CAN_RxCount();
        case 28:
            CAN_StatsGet(&txOk, &txFail, &rxCnt, &txErr, &rxErr);
            return (uint16_t)txErr;
        case 29:
            CAN_StatsGet(&txOk, &txFail, &rxCnt, &txErr, &rxErr);
            return (uint16_t)rxErr;
        case 30:
            return USBStorage_IsMounted() ? 1U : 0U;
        case 31: case 32:
            if (USBStorage_GetCapacityKB(&v32))
            {
                return (addr == 31U) ? (uint16_t)(v32 & 0xFFFFU)
                                     : (uint16_t)(v32 >> 16);
            }
            return 0U;
        case 33: case 34:
            {
                uint32_t freeKB = 0U, totalKB = 0U;
                if (USBStorage_GetFreeSpaceKB(&freeKB, &totalKB))
                {
                    return (addr == 33U) ? (uint16_t)(freeKB & 0xFFFFU)
                                         : (uint16_t)(freeKB >> 16);
                }
                return 0U;
            }
        case 40: return (uint16_t)Main_GetLoopRate();
        case 41: return (uint16_t)Main_GetCpuLoadPercent();
        default:
            if (addr <= REG_MAX_ADDR) { return 0U; }
            *ok = false;
            return 0U;
    }
}

int Modbus_WriteRegister(uint16_t addr, uint16_t value)
{
    if (addr == 10U)
    {
        if (!Modbus_NodeIdSet(value))
        {
            return EXC_ILLEGAL_VALUE;
        }
        (void)SETTINGS_NodeIdSet(value);
        (void)SETTINGS_Save();
        return 0;
    }
    return EXC_ILLEGAL_ADDR;
}

static uint16_t Modbus_GetU16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void Modbus_PutU16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFU);
}

static size_t Modbus_Exception(uint8_t *resp, const uint8_t *frame,
                               uint8_t excCode)
{
    /* Echo txid/proto/len with unit + exception PDU. */
    memcpy(resp, frame, MBAP_HEADER_LEN);
    resp[MB_LEN_OFFSET]      = 0U;
    resp[MB_LEN_OFFSET + 1U] = 3U;              /* unit + fc + exc */
    resp[7U] = (uint8_t)(frame[7U] | 0x80U);
    resp[8U] = excCode;
    return 9U;
}

size_t Modbus_ProcessFrame(const uint8_t *frame, size_t frameLen,
                           uint8_t *resp, size_t respCap)
{
    uint16_t addr, qty, i;
    uint8_t  fc;
    size_t   need;

    if ((frameLen < 8U) || (respCap < 9U))
    {
        return 0U;
    }
    /* Protocol ID must be 0; MBAP length must cover unit+PDU and match TCP. */
    if (Modbus_GetU16(&frame[2]) != 0U)
    {
        return 0U;
    }
    need = (size_t)6U + (size_t)Modbus_GetU16(&frame[MB_LEN_OFFSET]);
    if ((need < 8U) || (need > frameLen) || (need > sizeof(g_rx)))
    {
        return 0U;
    }
    fc = frame[7U];

    if ((fc == FC_READ_HOLDING) || (fc == FC_READ_INPUT))
    {
        if (need < 12U)
        {
            return Modbus_Exception(resp, frame, EXC_ILLEGAL_ADDR);
        }
        addr = Modbus_GetU16(&frame[8]);
        qty  = Modbus_GetU16(&frame[10]);
        if ((qty == 0U) || (qty > 125U) ||
            ((uint32_t)addr + (uint32_t)qty) > ((uint32_t)REG_MAX_ADDR + 1U))
        {
            return Modbus_Exception(resp, frame, EXC_ILLEGAL_ADDR);
        }
        if ((size_t)(11U + (2U * qty)) > respCap)
        {
            return 0U;
        }
        memcpy(resp, frame, MBAP_HEADER_LEN);
        resp[7U]  = fc;
        resp[8U]  = (uint8_t)(2U * qty);
        Modbus_PutU16(&resp[MB_LEN_OFFSET], (uint16_t)(3U + 2U * qty));
        for (i = 0U; i < qty; i++)
        {
            bool ok;
            uint16_t r = Modbus_ReadRegister((uint16_t)(addr + i), &ok);
            if (!ok)
            {
                return Modbus_Exception(resp, frame, EXC_ILLEGAL_ADDR);
            }
            Modbus_PutU16(&resp[9U + (2U * i)], r);
        }
        return (size_t)9U + (2U * qty);
    }

    if (fc == FC_WRITE_SINGLE)
    {
        uint16_t waddr, wval;
        int      rc;
        if (need < 12U)
        {
            return Modbus_Exception(resp, frame, EXC_ILLEGAL_ADDR);
        }
        waddr = Modbus_GetU16(&frame[8]);
        wval  = Modbus_GetU16(&frame[10]);
        rc = Modbus_WriteRegister(waddr, wval);
        if (rc != 0)
        {
            return Modbus_Exception(resp, frame, (uint8_t)rc);
        }
        if (respCap < 12U)
        {
            return 0U;
        }
        memcpy(resp, frame, MBAP_HEADER_LEN);
        Modbus_PutU16(&resp[MB_LEN_OFFSET], 6U);
        memcpy(&resp[7], &frame[7], 5U);       /* fc + addr + value echo */
        return 12U;
    }

    if (fc == FC_WRITE_MULTI)
    {
        uint8_t  byteCount;
        if (need < 13U)
        {
            return Modbus_Exception(resp, frame, EXC_ILLEGAL_ADDR);
        }
        addr      = Modbus_GetU16(&frame[8]);
        qty       = Modbus_GetU16(&frame[10]);
        byteCount = frame[12];
        if ((qty == 0U) || (qty > 123U) || (byteCount != (uint8_t)(2U * qty))
            || (need < (size_t)(13U + byteCount))
            || ((uint32_t)addr + (uint32_t)qty) > ((uint32_t)REG_MAX_ADDR + 1U))
        {
            return Modbus_Exception(resp, frame, EXC_ILLEGAL_ADDR);
        }
        for (i = 0U; i < qty; i++)
        {
            int rc = Modbus_WriteRegister((uint16_t)(addr + i),
                                          Modbus_GetU16(&frame[13U + 2U * i]));
            if (rc != 0)
            {
                return Modbus_Exception(resp, frame, (uint8_t)rc);
            }
        }
        if (respCap < 12U)
        {
            return 0U;
        }
        memcpy(resp, frame, MBAP_HEADER_LEN);
        Modbus_PutU16(&resp[MB_LEN_OFFSET], 6U);
        resp[7] = FC_WRITE_MULTI;
        Modbus_PutU16(&resp[8], addr);
        Modbus_PutU16(&resp[10], qty);
        return 12U;
    }

    return Modbus_Exception(resp, frame, EXC_ILLEGAL_FC);
}

static void Modbus_TrySend(void)
{
    if (!g_respPending)
    {
        return;
    }
    if (TCPIP_TCP_PutIsReady(g_sock) < g_respLen)
    {
        return;
    }
    (void)TCPIP_TCP_ArrayPut(g_sock, g_resp, g_respLen);
    (void)TCPIP_TCP_Flush(g_sock);
    g_respPending = false;
}

void Modbus_Tasks(void)
{
    if (g_sock == INVALID_SOCKET)
    {
        g_sock = TCPIP_TCP_ServerOpen(IP_ADDRESS_TYPE_IPV4, MODBUS_PORT, NULL);
        if (g_sock == INVALID_SOCKET)
        {
            return;
        }
        {
            uint16_t sz = 512U;
            (void)TCPIP_TCP_OptionsSet(g_sock, TCP_OPTION_RX_BUFF, &sz);
        }
        g_rxLen = 0U;
        g_respPending = false;
        return;
    }

    (void)TCPIP_TCP_WasReset(g_sock);
    if (!TCPIP_TCP_IsConnected(g_sock))
    {
        g_sock = INVALID_SOCKET;
        g_rxLen = 0U;
        g_respPending = false;
        return;
    }

    Modbus_TrySend();

    /* Pull whatever the client sent. */
    for (;;)
    {
        uint16_t ready = TCPIP_TCP_GetIsReady(g_sock);
        uint16_t space = (uint16_t)(sizeof(g_rx) - g_rxLen);
        uint16_t chunk;
        if ((ready == 0U) || (space == 0U))
        {
            break;
        }
        chunk = (ready < space) ? ready : space;
        (void)TCPIP_TCP_ArrayGet(g_sock, &g_rx[g_rxLen], chunk);
        g_rxLen = (uint16_t)(g_rxLen + chunk);
    }

    /* Frame complete? MBAP len field tells the total TCP frame size. */
    if (g_rxLen >= MBAP_HEADER_LEN)
    {
        uint16_t frameLen = (uint16_t)(6U + Modbus_GetU16(&g_rx[MB_LEN_OFFSET]));
        if ((frameLen >= 8U) && (g_rxLen >= frameLen) && !g_respPending)
        {
            size_t n = Modbus_ProcessFrame(g_rx, (size_t)frameLen,
                                           g_resp, sizeof(g_resp));
            if (n > 0U)
            {
                g_respLen = (uint16_t)n;
                g_respPending = true;
                Modbus_TrySend();
            }
            /* Consume the frame regardless of response validity. */
            memmove(g_rx, &g_rx[frameLen], (size_t)(g_rxLen - frameLen));
            g_rxLen = (uint16_t)(g_rxLen - frameLen);
        }
        else if (frameLen > sizeof(g_rx))
        {
            /* Oversized frame — drop it. */
            g_rxLen = 0U;
        }
    }
}
