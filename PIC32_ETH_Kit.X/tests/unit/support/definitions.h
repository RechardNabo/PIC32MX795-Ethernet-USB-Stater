/*
 * Host-test stub for Harmony's definitions.h.
 *
 * The real definitions.h pulls in the entire Harmony/PIC32 header tree
 * (xc.h, plib_*, sys/, tcpip/, usb/) which cannot compile on a PC.
 * This shim provides ONLY what the modules under test reference:
 *
 *   - sysObj / SYS_MODULE_OBJ_INVALID      (usb_storage.c)
 *   - TCPIP_TCP_* socket API               (dashboard.c)
 *   - SWITCH1/2/3_Get() + PORTD             (dashboard.c, via bsp.h)
 *
 * Everything is declared, never defined here — implementations live in
 * tests/support/test_harmony_mocks.c so tests can script behaviour.
 */
#ifndef DEFINITIONS_H
#define DEFINITIONS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "bsp.h"

/* PIC32 ETH SFR read macros used as frame counters by dashboard.c.
   Backed by mock variables defined in test_harmony_mocks.c. */
extern volatile uint32_t MOCK_ETH_FRMRXOK;
extern volatile uint32_t MOCK_ETH_FRMTXOK;
#define ETHFRMRXOK MOCK_ETH_FRMRXOK
#define ETHFRMTXOK MOCK_ETH_FRMTXOK

/* ------------------------------------------------------------------ */
/* SYS object / module handles (usb_storage.c)                         */
/* ------------------------------------------------------------------ */

typedef uintptr_t SYS_MODULE_OBJ;
#define SYS_MODULE_OBJ_INVALID ((SYS_MODULE_OBJ)0U)

typedef struct
{
    SYS_MODULE_OBJ usbHostObject0;
    SYS_MODULE_OBJ drvUSBFSObject;
    /* other members unused by the code under test */
    SYS_MODULE_OBJ reserved[8];
} SYS_OBJ;

extern SYS_OBJ sysObj;

/* ------------------------------------------------------------------ */
/* TCP/IP socket API used by dashboard.c                               */
/* ------------------------------------------------------------------ */

typedef intptr_t TCP_SOCKET;
#define INVALID_SOCKET ((TCP_SOCKET)-1)

#define IP_ADDRESS_TYPE_IPV4 0

/* Option selectors for TCPIP_TCP_OptionsSet (values match Harmony). */
#define TCP_OPTION_TX_BUFF 0
#define TCP_OPTION_RX_BUFF 1

enum
{
    TCPIP_TCP_RES_OK = 0,
    TCPIP_TCP_RES_PENDING
};

TCP_SOCKET TCPIP_TCP_ServerOpen(int addrType, uint16_t port, const void *localIp);
bool      TCPIP_TCP_IsConnected(TCP_SOCKET sock);
bool      TCPIP_TCP_WasReset(TCP_SOCKET sock);
void      TCPIP_TCP_Disconnect(TCP_SOCKET sock);
uint16_t  TCPIP_TCP_GetIsReady(TCP_SOCKET sock);
uint16_t  TCPIP_TCP_PutIsReady(TCP_SOCKET sock);
uint16_t  TCPIP_TCP_ArrayGet(TCP_SOCKET sock, uint8_t *data, uint16_t len);
uint16_t  TCPIP_TCP_ArrayPut(TCP_SOCKET sock, const uint8_t *data, uint16_t len);
void      TCPIP_TCP_Flush(TCP_SOCKET sock);
uint16_t  TCPIP_TCP_OptionsSet(TCP_SOCKET sock, int option, void *optValue);

#endif /* DEFINITIONS_H */
