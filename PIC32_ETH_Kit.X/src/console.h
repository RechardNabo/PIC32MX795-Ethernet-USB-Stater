/*******************************************************************************
  Console Mirror Header File

  File Name:
    console.h

  Summary:
    Rolling in-RAM mirror of console output for the web dashboard.

  Description:
    The board's USB port runs in host mode (mass-storage), so there is no
    USB CDC virtual COM port. This module keeps a small rolling buffer of
    everything printed via Console_Print()/Console_Println() so the
    dashboard console view and /api/status can display the boot log and
    runtime messages. Read-side APIs are inert stubs.
 ******************************************************************************/

#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "definitions.h"

/* Size of the rolling mirror of the most recent console output, kept so
   the web dashboard can display a tail of boot log lines and runtime
   messages. */
#define CONSOLE_MIRROR_SIZE      224U

/* Initialize the console mirror. Call once after SYS_Initialize(). */
void Console_Initialize(void);

/* Call periodically from the main loop. Currently a no-op. */
void Console_Tasks(void);

/* Always false: there is no USB CDC terminal attached. */
bool Console_IsConnected(void);

/* Always false: retained for source compatibility. */
bool Console_IsUsbReady(void);

/* Copies the most recent bytes of console output (oldest to newest) into
   dest, up to destSize bytes. Returns the number of bytes copied. Used by
   the web dashboard to mirror console output. */
uint32_t Console_MirrorCopy(char *dest, uint32_t destSize);

/* Append a null-terminated string to the mirror. Returns length. */
uint32_t Console_Print(const char *str);

/* Append a string followed by CRLF. Returns bytes appended. */
uint32_t Console_Println(const char *str);

/* Registers a sink that receives every byte appended to the mirror
   (used by the TCP console on :2323 to stream live output). NULL
   unregisters. */
void Console_SetTxHook(void (*hook)(char ch));

/* Marks the sink as having a live client attached (called by the TCP
   console on connect/disconnect). Drives Console_IsConnected(). */
void Console_SinkSetActive(bool active);

/* Push one received byte into the console input ring (TCP console RX).
   Returns false when the 64-byte ring is full (byte dropped). */
bool Console_InputPush(char ch);

/* Non-blocking read from the input ring. Returns bytes copied. */
uint32_t Console_Read(char *buf, uint32_t bufSize);

/* True while unread input bytes are queued. */
bool Console_HasData(void);

/* Pop one input byte, or -1 when the ring is empty. */
int32_t Console_GetChar(void);

#endif /* CONSOLE_H */

#ifdef UNIT_TEST_HOST
void Console_TestReset(void);
#endif
