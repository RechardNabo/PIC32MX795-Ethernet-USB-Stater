#ifndef NTP_H
#define NTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Minimal SNTP client (UDP/123) — no DNS (client disabled for flash),
   server is an IPv4 literal. Non-blocking FSM pumped from the main loop.
   Provides a Unix-epoch clock for logs, dashboard and Modbus. */

void     NTP_Initialize(void);
void     NTP_Tasks(void);

bool     NTP_IsSynced(void);
uint32_t NTP_GetUnixTime(void);        /* valid only when IsSynced() */
bool     NTP_SetServer(const char *ipStr);  /* "a.b.c.d", 7-15 chars */
void     NTP_GetServer(char *buf, size_t bufSize);
void     NTP_RequestSync(void);        /* force a poll on next task pass */
void     NTP_SetServerDefault(void);   /* restore compiled default + clear saved */

uint32_t NTP_PollCount(void);
uint32_t NTP_RxCount(void);
uint32_t NTP_ErrCount(void);
uint32_t NTP_SecsSinceSync(void);      /* uptime secs since last good reply */
uint32_t NTP_SecsToNextSync(void);

#ifdef UNIT_TEST_HOST
void NTP_TestReset(void);
#endif

#endif /* NTP_H */
