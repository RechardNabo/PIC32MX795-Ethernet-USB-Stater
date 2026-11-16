#ifndef MODBUS_H
#define MODBUS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Modbus TCP server (port 502).
   Register map — 16-bit holding/input registers (FC03/FC04 share the map):
     0       magic 0x4D42 ("MB")
     1-3     firmware version major.minor.patch
     4-5     uptime seconds (u32 lo,hi)
     6-8     IPv4 address octets
     10      node ID            (writable, 1-250, default 1)
     12      reset cause bits (RCON)
     20-21   CAN TX ok          (u32 lo,hi)
     22-23   CAN TX fail        (u32 lo,hi)
     24-25   CAN RX total       (u32 lo,hi)
     26      CAN state          (0=off 1=ok 2=warn 3=passive 4=bus-off)
     27      CAN RX pending
     28-29   CAN TX/RX error counters
     30      USB mounted        (0/1)
     31-32   USB total KB       (u32 lo,hi)
     33-34   USB free KB        (u32 lo,hi)
     40      main-loop rate (loops/sec)
     41      CPU load estimate (%)
*/

#define MODBUS_PORT            502U
#define MODBUS_MAX_ADVERTISED  250U

void Modbus_Init(void);
void Modbus_Tasks(void);              /* call from main loop; single client */

/* Pure register access — unit-testable without sockets. */
uint16_t Modbus_ReadRegister(uint16_t addr, bool *ok);
/* returns 0 = ok, 2 = illegal address, 3 = illegal value */
int      Modbus_WriteRegister(uint16_t addr, uint16_t value);
uint16_t Modbus_NodeIdGet(void);
/* Runtime-only node ID update (no persistence). Returns false if invalid. */
bool     Modbus_NodeIdSet(uint16_t id);

/* MBAP/PDU processing — returns response length (0 = none, e.g. broadcast
   unit 0 with exception suppressed is NOT implemented; we always respond). */
size_t   Modbus_ProcessFrame(const uint8_t *frame, size_t frameLen,
                             uint8_t *resp, size_t respCap);

/* Test hook: drops socket state between unit tests. */
void     Modbus_TestReset(void);

#endif /* MODBUS_H */
