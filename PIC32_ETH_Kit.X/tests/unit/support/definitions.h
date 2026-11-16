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

/* Network handle helpers (subset of tcpip_manager.h used by app code). */
typedef void *TCPIP_NET_HANDLE;
TCPIP_NET_HANDLE TCPIP_STACK_NetHandleGet(const char *interface);
uint32_t        TCPIP_STACK_NetAddress(TCPIP_NET_HANDLE hNet);
bool      TCPIP_TCP_IsConnected(TCP_SOCKET sock);
bool      TCPIP_TCP_WasReset(TCP_SOCKET sock);
void      TCPIP_TCP_Disconnect(TCP_SOCKET sock);
uint16_t  TCPIP_TCP_GetIsReady(TCP_SOCKET sock);
uint16_t  TCPIP_TCP_PutIsReady(TCP_SOCKET sock);
uint16_t  TCPIP_TCP_ArrayGet(TCP_SOCKET sock, uint8_t *data, uint16_t len);
uint16_t  TCPIP_TCP_ArrayPut(TCP_SOCKET sock, const uint8_t *data, uint16_t len);
void      TCPIP_TCP_Flush(TCP_SOCKET sock);
uint16_t  TCPIP_TCP_OptionsSet(TCP_SOCKET sock, int option, void *optValue);

/* ------------------------------------------------------------------ */
/* DNS client (tcpip/dns.h) — ABI-identical decls for dashboard.c     */
/* ------------------------------------------------------------------ */

typedef union { uint32_t Val; uint16_t w[2]; uint8_t v[4]; } IPV4_ADDR;
typedef union __attribute__((__packed__))
{
    uint8_t  v[16];
    uint16_t w[8];
    uint32_t d32[4];
} IPV6_ADDR;

enum
{
    TCPIP_DNS_RES_OK                  = 0,
    TCPIP_DNS_RES_PENDING             = 1,
    TCPIP_DNS_RES_NAME_IS_IPADDRESS   = 2,
    TCPIP_DNS_RES_NO_NAME_ENTRY       = -1,
    TCPIP_DNS_RES_NO_IP_ENTRY         = -2,
    TCPIP_DNS_RES_NO_IX_ENTRY         = -3,
    TCPIP_DNS_RES_EMPTY_IX_ENTRY      = -4,
    TCPIP_DNS_RES_SERVER_TMO          = -5,
    TCPIP_DNS_RES_NO_SERVICE          = -6,
    TCPIP_DNS_RES_NO_INTERFACE        = -7,
    TCPIP_DNS_RES_CACHE_FULL          = -8,
    TCPIP_DNS_RES_INVALID_HOSTNAME    = -9,
    TCPIP_DNS_RES_SOCKET_ERROR        = -10,
    TCPIP_DNS_RES_INTERNAL_ERROR      = -11
};

enum { TCPIP_DNS_TYPE_A = 1 };

int TCPIP_DNS_Resolve(const char *hostName, int type);
int TCPIP_DNS_IsNameResolved(const char *hostName, IPV4_ADDR *ipv4,
                             IPV6_ADDR *ipv6);

/* ------------------------------------------------------------------ */
/* UDP socket API (tcpip/udp.h subset) — used by ntp.c                */
/* ------------------------------------------------------------------ */

typedef intptr_t UDP_SOCKET;
typedef uint16_t UDP_PORT;
#define INVALID_UDP_SOCKET ((UDP_SOCKET)-1)

typedef union
{
    IPV4_ADDR v4Add;
    IPV6_ADDR v6Add;
} IP_MULTI_ADDRESS;

UDP_SOCKET TCPIP_UDP_ClientOpen(int addrType, UDP_PORT remotePort,
                               IP_MULTI_ADDRESS *remoteAddress);
bool      TCPIP_UDP_Close(UDP_SOCKET hUDP);
uint16_t  TCPIP_UDP_GetIsReady(UDP_SOCKET hUDP);
uint16_t  TCPIP_UDP_ArrayGet(UDP_SOCKET hUDP, uint8_t *data, uint16_t len);
uint16_t  TCPIP_UDP_ArrayPut(UDP_SOCKET hUDP, const uint8_t *data,
                             uint16_t len);

TCP_SOCKET TCPIP_TCP_ClientOpen(int addrType, uint16_t remotePort,
                                IP_MULTI_ADDRESS *remoteAddress);
bool      TCPIP_TCP_Connect(TCP_SOCKET sock);
bool      TCPIP_TCP_Close(TCP_SOCKET sock);

#endif /* DEFINITIONS_H */
