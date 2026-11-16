/* Host-test stub of the Harmony CAN1 PLIB API — mirrors
   src/config/default/peripheral/can/plib_can_common.h + plib_can1.h.
   Implementations live in tests/support/test_harmony_mocks.c. */
#ifndef PLIB_CAN1_H
#define PLIB_CAN1_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum
{
    CAN_ERROR_NONE = 0x0,
    CAN_ERROR_TX_RX_WARNING_STATE = 0x10000,
    CAN_ERROR_RX_WARNING_STATE = 0x20000,
    CAN_ERROR_TX_WARNING_STATE = 0x40000,
    CAN_ERROR_RX_BUS_PASSIVE_STATE = 0x80000,
    CAN_ERROR_TX_BUS_PASSIVE_STATE = 0x100000,
    CAN_ERROR_TX_BUS_OFF_STATE = 0x200000
} CAN_ERROR;

typedef enum
{
    CAN_MSG_TX_DATA_FRAME = 0,
    CAN_MSG_TX_REMOTE_FRAME
} CAN_MSG_TX_ATTRIBUTE;

typedef enum
{
    CAN_MSG_RX_DATA_FRAME = 0,
    CAN_MSG_RX_REMOTE_FRAME
} CAN_MSG_RX_ATTRIBUTE;

typedef void (*CAN_CALLBACK) (uintptr_t contextHandle);

void     CAN1_Initialize(void);
bool     CAN1_MessageTransmit(uint32_t id, uint8_t length, uint8_t* data,
                              uint8_t fifoNum, CAN_MSG_TX_ATTRIBUTE msgAttr);
bool     CAN1_MessageReceive(uint32_t *id, uint8_t *length, uint8_t *data,
                             uint16_t *timestamp, uint8_t fifoNum,
                             CAN_MSG_RX_ATTRIBUTE *msgAttr);
CAN_ERROR CAN1_ErrorGet(void);
void     CAN1_ErrorCountGet(uint8_t *txErrorCount, uint8_t *rxErrorCount);
void     CAN1_CallbackRegister(CAN_CALLBACK callback, uintptr_t contextHandle,
                               uint8_t fifoNum);
void     CAN1_ErrorCallbackRegister(CAN_CALLBACK callback,
                                    uintptr_t contextHandle);
void     CAN1_InterruptHandler(void);

/* Test hooks */
void     Mock_Can1Reset(void);
void     Mock_Can1SetError(CAN_ERROR err);
void     Mock_Can1SetTxFail(bool fail);
uint32_t Mock_Can1TxCount(void);
void     Mock_Can1InjectRx(uint32_t id, uint8_t len, const uint8_t *data);

#endif /* PLIB_CAN1_H */
