/*******************************************************************************
  Persistent Settings Store

  File Name:
    settings.h

  Summary:
    Small read-modify-write record kept in the reserved flash page at
    0x9D07E000 (between the 256 KB OTA staging region and the OTA flag
    page). Holds the Modbus node ID, HTTP-auth flag, and a custom NTP
    server so they survive reboots and OTA updates.

  Remarks:
    - The page is only touched by SETTINGS_Save(); OTA staging writes are
      capped at NVM_STG_LENGTH (0x40000) and cannot reach it.
    - SETTINGS_Save() erases a 4 KB page: call it only on explicit changes.
*******************************************************************************/

#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdint.h>
#include <stdbool.h>

/* Load the record from flash into RAM. Returns true when a valid record
   was found; on failure the compiled defaults are kept. */
bool SETTINGS_Load(void);

/* Persist the current RAM copy to flash. */
bool SETTINGS_Save(void);

/* Modbus node ID: 0 means "use compiled default (1)". */
uint16_t SETTINGS_NodeIdGet(void);
bool     SETTINGS_NodeIdSet(uint16_t id);          /* validates 1..250 */

/* HTTP basic-auth gate for /api and /cmd (default off). */
bool SETTINGS_AuthEnabledGet(void);
void  SETTINGS_AuthEnabledSet(bool en);

/* Custom NTP server (IPv4 literal). hasServer=false -> firmware default. */
bool SETTINGS_NtpServerGet(uint8_t ip[4]);
void  SETTINGS_NtpServerSet(const uint8_t ip[4]);  /* NULL clears */

#endif /* SETTINGS_H */
