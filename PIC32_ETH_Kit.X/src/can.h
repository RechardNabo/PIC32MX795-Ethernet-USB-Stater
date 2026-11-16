/*******************************************************************************
  CAN Bus Interface

  CAN1/CAN2 driver wrapper + CAN_bus.h extended-ID protocol layer.
  CAN1 pins: C1RX=RF7, C1TX=RF8 (FCANIO enabled in DEVCFG3).
  Host-testable: under UNIT_TEST_HOST the plib calls are replaced by the
  test mocks.
 ******************************************************************************/

#ifndef CAN_H
#define CAN_H

#include <stdint.h>
#include <stdbool.h>
#include "definitions.h"
#include "peripheral/can/plib_can1.h"

/* ------------------------------------------------------------------------ */
/* CAN_bus.h protocol subset (extended 29-bit IDs)                          */
/* ------------------------------------------------------------------------ */

#define CAN_ID_PRIORITY(id)   (((id) >> 24) & 0x1FU)
#define CAN_ID_SOURCE(id)     (((id) >> 16) & 0xFFU)
#define CAN_ID_DEST(id)       (((id) >> 8)  & 0xFFU)
#define CAN_ID_MSGTYPE(id)    ((id) & 0xFFU)

#define CAN_MAKE_ID(pri, src, dst, type) \
    ((((uint32_t)(pri) & 0x1FU) << 24) | (((uint32_t)(src) & 0xFFU) << 16) | \
     (((uint32_t)(dst) & 0xFFU) << 8) | ((uint32_t)(type) & 0xFFU))

#define CAN_PRIORITY_EMERGENCY 0U
#define CAN_PRIORITY_CRITICAL  1U
#define CAN_PRIORITY_SENSOR    8U
#define CAN_PRIORITY_STATUS    9U
#define CAN_PRIORITY_RESPONSE  10U

#define CAN_MSG_NODE_DISCOVERY   0x00U
#define CAN_MSG_FIRMWARE_VERSION 0x04U
#define CAN_MSG_NODE_NAME        0x08U
#define CAN_MSG_TEMP_AMBIENT     0x20U
#define CAN_MSG_START_STOP       0x10U
#define CAN_MSG_ESTOP            0x18U
#define CAN_MSG_TIME_SYNC        0x1AU
#define CAN_MSG_FW_UPDATE_INIT   0x15U

#define CAN_NODE_ID          1U        /* this node's ID on the bus */
#define CAN_BROADCAST        0xFFU
#define CAN_DEST_GROUP       0xFEU

#define CAN_RX_RING_SIZE     16U
#define CAN_MAX_DATA         8U

typedef struct
{
    uint32_t id;                 /* full 29-bit extended ID */
    uint8_t  dlc;
    uint8_t  data[CAN_MAX_DATA];
    uint32_t timestamp;          /* SYS_TIME tick or 0 */
    bool     extended;           /* IDE bit */
} CAN_RxFrame;

typedef enum
{
    CAN_STATE_OFF = 0,
    CAN_STATE_OK,
    CAN_STATE_BUS_WARNING,
    CAN_STATE_BUS_PASSIVE,
    CAN_STATE_BUS_OFF
} CAN_State;

void     CAN_Initialize(void);
void     CAN_Tasks(void);                 /* call from main loop; drains RX */
bool     CAN_Send(uint32_t id, const uint8_t *data, uint8_t len, bool extended);
bool     CAN_SendProtocol(uint8_t msgType, const uint8_t *data, uint8_t len);
uint8_t  CAN_RxCount(void);
bool     CAN_RxRead(CAN_RxFrame *frame);
void     CAN_RxFlush(void);
CAN_State CAN_StateGet(void);
void     CAN_StatsGet(uint32_t *txOk, uint32_t *txFail, uint32_t *rxCount,
                      uint8_t *txErr, uint8_t *rxErr);
const char *CAN_StateString(void);

/* Test hooks (no-op on target) */
void CAN_TestReset(void);

#endif /* CAN_H */
