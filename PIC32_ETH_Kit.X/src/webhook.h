#ifndef WEBHOOK_H
#define WEBHOOK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Minimal outbound HTTP POST client (feature #10). One shot at a time,
   fully non-blocking: Webhook_Send() validates + queues the request and
   Webhook_Tasks() drives the connect/send/drain/close FSM from the main
   loop. Destination must be an IPv4 literal (no DNS client in this
   firmware). The payload is a small fixed status JSON. */

typedef enum
{
    WHK_IDLE = 0,   /* nothing in flight                          */
    WHK_CONNECT,    /* socket open, waiting for TCP connect        */
    WHK_SEND,       /* request bytes being written                */
    WHK_DRAIN,      /* waiting for the peer's response/close       */
    WHK_DONE        /* terminal: result latched in WhkGetResult   */
} WhkState;

void     Webhook_Initialize(void);
void     Webhook_Tasks(void);

/* Queue a POST. ipStr "a.b.c.d", path must start with '/' and be
   <= 63 chars, body may be NULL (sends a small status JSON instead).
   Returns false on validation failure or a request already in flight. */
bool Webhook_Send(const char *ipStr, uint16_t port,
                  const char *path, const char *body);

WhkState Webhook_GetState(void);
/* 0 = none/idle, 1 = sent+closed ok, <0 = error (-1 connect, -2 send,
   -3 timeout, -4 dns/parse — reserved) */
int      Webhook_GetResult(void);
uint32_t Webhook_GetSentCount(void);
uint32_t Webhook_GetFailCount(void);

#ifdef UNIT_TEST_HOST
void Webhook_TestReset(void);
#endif

#endif /* WEBHOOK_H */
