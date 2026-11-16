/*******************************************************************************
  CAN Bus Interface — implementation

  Wraps the Harmony CAN1 PLIB and implements the CAN_bus.h extended-ID
  protocol: every app message carries priority/source/destination/type in
  the 29-bit ID (IDs > 0x7FF are automatically sent as extended frames by
  the PLIB). RX frames land in a small ring buffer filled via the PLIB
  RX callback; the dashboard reads them via /api/can*.

  CAN runs in polling mode: the generated vector table has no CAN1
  dispatch, so the peripheral interrupt stays disabled and CAN_Tasks()
  drains FIFO0 each main-loop pass.
 ******************************************************************************/

#include "can.h"
#include "main.h"
#include <string.h>

#include "peripheral/can/plib_can1.h"

#define CAN_SID_MAX 0x7FFU           /* IDs above this are extended (EID) */

static CAN_RxFrame g_rxRing[CAN_RX_RING_SIZE];
static volatile uint8_t  g_rxHead;
static volatile uint8_t  g_rxTail;
static volatile uint8_t  g_rxCount;

static uint32_t g_txOk;
static uint32_t g_txFail;
static uint32_t g_rxTotal;
static uint8_t  g_txErrLast;
static uint8_t  g_rxErrLast;

/* ------------------------------------------------------------------------ */
/* RX path — invoked from CAN_Tasks() polling context                        */
/* ------------------------------------------------------------------------ */

static void CAN_RxPush(uint32_t id, uint8_t len, const uint8_t *data)
{
    uint8_t next = (uint8_t)((g_rxHead + 1U) % CAN_RX_RING_SIZE);
    if (next == g_rxTail)
    {
        return;                     /* ring full: drop newest */
    }
    CAN_RxFrame *f = &g_rxRing[g_rxHead];
    f->id        = id;
    f->dlc       = (len > CAN_MAX_DATA) ? CAN_MAX_DATA : len;
    memcpy(f->data, data, f->dlc);
    f->timestamp = Main_GetUptimeMs();
    f->extended  = (id > CAN_SID_MAX);
    g_rxHead     = next;
    g_rxCount++;
    g_rxTotal++;
}

#ifdef UNIT_TEST_HOST
/* Host-test build: the mock PLIB still offers the callback API and invokes
   it synchronously from Mock_Can1InjectRx, so RX frames reach the ring
   without a CAN_Tasks() call. */
static void CAN_PlibRxCallback(uintptr_t ctx)
{
    (void)ctx;
    uint32_t id = 0U;
    uint8_t  len = 0U;
    uint8_t  data[CAN_MAX_DATA];
    uint16_t ts  = 0U;
    CAN_MSG_RX_ATTRIBUTE attr;

    while (CAN1_MessageReceive(&id, &len, data, &ts, 0U, &attr) == true)
    {
        (void)ts;
        (void)attr;
        CAN_RxPush(id, len, data);
    }
}
#endif

/* ------------------------------------------------------------------------ */
/* Public API                                                                */
/* ------------------------------------------------------------------------ */

void CAN_Initialize(void)
{
    g_rxHead = g_rxTail = g_rxCount = 0U;
    g_txOk = g_txFail = g_rxTotal = 0U;
    g_txErrLast = g_rxErrLast = 0U;

#ifndef UNIT_TEST_HOST
    /* RF7 = C1RX (input), RF8 = C1TX (output) — dedicated CAN pins, FCANIO=1 */
    TRISFSET = (1U << 7);            /* RX input  */
    TRISFCLR = (1U << 8);            /* TX output */
#endif

    CAN1_Initialize();               /* 500 kbit/s, accept-all filter */

#ifdef UNIT_TEST_HOST
    CAN1_CallbackRegister(CAN_PlibRxCallback, 0U, 0U);
#else
    /* Polling mode: the generated vector table has no CAN1 dispatch, so
       keep the peripheral interrupt disabled and drain FIFO0 from
       CAN_Tasks() via CAN1_MessageReceive(). */
    IEC1CLR = _IEC1_CAN1IE_MASK;
#endif
}

void CAN_Tasks(void)
{
#ifndef UNIT_TEST_HOST
    uint32_t id = 0U;
    uint8_t  len = 0U;
    uint8_t  data[CAN_MAX_DATA];
    uint16_t ts  = 0U;
    CAN_MSG_RX_ATTRIBUTE attr;

    /* Refresh error counters (cheap register reads) */
    CAN1_ErrorCountGet(&g_txErrLast, &g_rxErrLast);

    /* Drain RX FIFO0 into the ring buffer */
    while (CAN1_MessageReceive(&id, &len, data, &ts, 0U, &attr) == true)
    {
        (void)ts;
        (void)attr;
        CAN_RxPush(id, len, data);
    }
#endif
}

bool CAN_Send(uint32_t id, const uint8_t *data, uint8_t len, bool extended)
{
    if ((data == NULL) || (len == 0U) || (len > CAN_MAX_DATA))
    {
        return false;
    }
    /* Extended frames are implied by id > 0x7FF; `extended` only guards
       callers from accidentally sending a short ID expecting EID. */
    if (extended && (id <= CAN_SID_MAX))
    {
        return false;
    }
    if (CAN1_MessageTransmit(id, len, (uint8_t *)data, 0U,
                             CAN_MSG_TX_DATA_FRAME) == true)
    {
        g_txOk++;
        return true;
    }
    g_txFail++;
    return false;
}

bool CAN_SendProtocol(uint8_t msgType, const uint8_t *data, uint8_t len)
{
    uint32_t id = CAN_MAKE_ID(CAN_PRIORITY_SENSOR, CAN_NODE_ID,
                              CAN_BROADCAST, msgType);
    return CAN_Send(id, data, len, true);
}

uint8_t CAN_RxCount(void)
{
    return g_rxCount;
}

bool CAN_RxRead(CAN_RxFrame *frame)
{
    if ((frame == NULL) || (g_rxCount == 0U))
    {
        return false;
    }
    *frame = g_rxRing[g_rxTail];
    g_rxTail = (uint8_t)((g_rxTail + 1U) % CAN_RX_RING_SIZE);
    g_rxCount--;
    return true;
}

void CAN_RxFlush(void)
{
    g_rxTail = g_rxHead;
    g_rxCount = 0U;
}

CAN_State CAN_StateGet(void)
{
    CAN_ERROR err = CAN1_ErrorGet();
    if ((err & CAN_ERROR_TX_BUS_OFF_STATE) != 0)
    {
        return CAN_STATE_BUS_OFF;
    }
    if (((err & CAN_ERROR_TX_BUS_PASSIVE_STATE) != 0) ||
        ((err & CAN_ERROR_RX_BUS_PASSIVE_STATE) != 0))
    {
        return CAN_STATE_BUS_PASSIVE;
    }
    if (((err & CAN_ERROR_TX_WARNING_STATE) != 0) ||
        ((err & CAN_ERROR_RX_WARNING_STATE) != 0) ||
        ((err & CAN_ERROR_TX_RX_WARNING_STATE) != 0))
    {
        return CAN_STATE_BUS_WARNING;
    }
    return CAN_STATE_OK;
}

void CAN_StatsGet(uint32_t *txOk, uint32_t *txFail, uint32_t *rxCount,
                  uint8_t *txErr, uint8_t *rxErr)
{
    if (txOk)    { *txOk    = g_txOk;    }
    if (txFail)  { *txFail  = g_txFail;  }
    if (rxCount) { *rxCount = g_rxTotal; }
    if (txErr)   { *txErr   = g_txErrLast; }
    if (rxErr)   { *rxErr   = g_rxErrLast; }
}

const char *CAN_StateString(void)
{
    switch (CAN_StateGet())
    {
        case CAN_STATE_OFF:          return "off";
        case CAN_STATE_OK:           return "ok";
        case CAN_STATE_BUS_WARNING:  return "warning";
        case CAN_STATE_BUS_PASSIVE:  return "passive";
        case CAN_STATE_BUS_OFF:      return "bus-off";
        default:                     return "unknown";
    }
}

void CAN_TestReset(void)
{
    g_rxHead = g_rxTail = g_rxCount = 0U;
    g_txOk = g_txFail = g_rxTotal = 0U;
    g_txErrLast = g_rxErrLast = 0U;
}
