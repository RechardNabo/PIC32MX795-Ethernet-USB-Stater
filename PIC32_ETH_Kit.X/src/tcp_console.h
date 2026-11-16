#ifndef TCP_CONSOLE_H
#define TCP_CONSOLE_H

#include <stdbool.h>
#include <stdint.h>

/* Telnet-style console server on TCP port 2323.
   - On connect: banner + the recent console mirror tail.
   - While connected: every Console_Print()/Println() byte streams live.
   - RX bytes are echoed and pushed into the console input ring
     (Console_Read/GetChar), replacing the removed USB CDC input path. */

void TcpConsole_Initialize(void);
void TcpConsole_Tasks(void);
bool TcpConsole_IsConnected(void);

#ifdef UNIT_TEST_HOST
void TcpConsole_TestReset(void);
#endif

#endif /* TCP_CONSOLE_H */
