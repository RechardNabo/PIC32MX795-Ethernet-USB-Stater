/*******************************************************************************
  Web IoT Dashboard Module Source File

  File Name:
    dashboard.c

  Summary:
  Lightweight embedded HTTP dashboard for the PIC32 Ethernet Starter Kit.

  Description:
  A small single-page app served over HTTP/1.0, with three routes:

    GET /            -> the SPA shell: left-hand tab nav (Overview, MCU
                         Resources, Console, Config) plus the CSS and JS
                         that drive it. Entirely a compile-time constant
                         string (flash/.rodata) — no RAM cost, and it
                         doesn't change at runtime, so there's no reason
                         to render it.
    GET /api/status  -> a small JSON object with everything that DOES
                         change at runtime: link/IP/uptime/frame counters,
                         switch/LED state, RAM/heap/stack/CPU estimates,
                         and a tail of the system log mirror.
                         The page's JS polls this every ~1.5s and updates
                         the DOM in place — no full reloads.
    GET /cmd?cmd=... -> applies a LED control command (same "?cmd="
                         convention as before) and returns a tiny ack;
                         the page's JS re-polls /api/status right after.

  Sending is spread across multiple Dashboard_Tasks() calls: the TCP TX
  window can fill up before a whole segment is queued, so each segment
  tracks how much of itself has been queued so far and keeps retrying on
  subsequent calls until it's all been handed to the stack. Disconnecting
  before that point would silently drop the rest of the segment, which is
  what caused an earlier revision of this page to arrive truncated.

  RAM budget note: this target's RAM is already heavily committed to the
  TCP/IP stack, USB, and crypto buffers, leaving very little headroom for
  the C call stack. The SPA shell and the JSON's fixed scaffolding are
  therefore kept as flash-resident string literals wherever possible;
  only the actual dynamic values (a few hundred bytes at most) are ever
  rendered into a RAM buffer, and that buffer is reused (never held
  concurrently) across the JSON body and the console-tail copy.
******************************************************************************/

#include "dashboard.h"
#include "definitions.h"
#include "ethernet.h"
#include "console.h"
#include "main.h"
#include "nvm_flash.h"
#include "usb_storage.h"
#include "can.h"
#include "modbus.h"
#include "ntp.h"
#include "settings.h"
#include "webhook.h"
#include "system/fs/sys_fs.h"
#include <stdio.h>
#include <string.h>

/* --------------------------------------------------------------------------
   Host-agnostic bindings for peripherals whose Harmony headers would pull
   in the whole tcpip tree. The declarations below are ABI-identical to
   tcpip/dns.h and peripheral/rcon/plib_rcon.h; the host-test mocks in
   tests/support/test_harmony_mocks.c provide the implementations.
   -------------------------------------------------------------------------- */

/* DNS client + reset-cause bindings.
   On firmware these come from definitions.h -> tcpip.h -> dns.h and
   peripheral/rcon/plib_rcon.h; the host-test stub definitions.h provides
   ABI-identical declarations (see tests/unit/support/definitions.h). */
extern uint32_t RCON_ResetCauseGet(void);

/* RCON cause bits (p32mx795f512l.h _RCON_*_MASK values). */
#define RST_POR   0x00000001u
#define RST_BOR   0x00000002u
#define RST_IDLE  0x00000004u
#define RST_SLEEP 0x00000008u
#define RST_WDTO  0x00000010u
#define RST_SWR   0x00000040u
#define RST_EXTR  0x00000080u
#define RST_VREGS 0x00000100u
#define RST_CMR   0x00000200u

/* --------------------------------------------------------------------------
   Static content (flash/.rodata — no RAM cost)
   -------------------------------------------------------------------------- */

/* The whole single-page app: HTML + CSS + JS. Nothing in here changes at
   runtime, so it's sent byte-for-byte from flash; only /api/status
   carries live data. */
/* The SPA shell is served gzip-compressed: dashboard.html is the editable
   source, tools/embed_dash.py regenerates dash_shell_gz.h. Saves ~20 KB of
   flash vs storing the markup uncompressed. */
#include "dash_shell_gz.h"

static const char DASH_HDR_SHELL[] =
    "HTTP/1.0 200 OK\r\n"
    "Content-Type: text/html\r\n"
    "Content-Encoding: gzip\r\n"
    "Connection: close\r\n"
    "\r\n";

/* Static JSON response header (content-type differs from the shell's). */
static const char DASH_JSON_HEAD[] =
    "HTTP/1.0 200 OK\r\n"
    "Content-Type: application/json\r\n"
    "Connection: close\r\n"
    "\r\n";

/* Closes the JSON object opened by Dashboard_BuildJsonBody()'s trailing
   "console":" — the console value itself is streamed separately. */
static const char DASH_JSON_FOOT[] = "\"}";

/* Tiny static ack for /cmd — the page doesn't need HTML back, just
   something to resolve the fetch() promise before it re-polls status. */
static const char DASH_CMD_ACK[] =
    "HTTP/1.0 204 No Content\r\n"
    "Connection: close\r\n"
    "\r\n";

/* 401 for gated API routes when SETTINGS auth is enabled. Pass
   ?key=DASH_AUTH_KEY on the request to get through. */
#define DASH_AUTH_KEY "pic32"
static const char DASH_AUTH_RESP[] =
    "HTTP/1.0 401 Unauthorized\r\n"
    "Content-Type: application/json\r\n"
    "Connection: close\r\n"
    "\r\n"
    "{\"ok\":false,\"err\":\"auth\"}";

/* --------------------------------------------------------------------------
   Internal state
   -------------------------------------------------------------------------- */
static TCP_SOCKET g_dashSocket = INVALID_SOCKET;

typedef enum
{
    DASH_SEG_NONE = 0,
    DASH_SEG_SHELL_HDR,   /* GET /            -> DASH_HDR_SHELL (flash)     */
    DASH_SEG_SHELL,       /*                     DASH_SHELL_GZ  (flash)     */
    DASH_SEG_JSON_HEAD,    /* GET /api/...     -> DASH_JSON_HEAD (flash)     */
    DASH_SEG_JSON_BODY,    /*                     dynamic fields (RAM)      */
    DASH_SEG_JSON_CONSOLE, /*                     escaped console tail      */
    DASH_SEG_JSON_FOOT,    /*                     DASH_JSON_FOOT (flash)    */
    DASH_SEG_CMD_ACK,      /* GET /cmd?cmd=... -> DASH_CMD_ACK (flash)       */
    DASH_SEG_AUTH          /* gated route, bad/missing key -> 401           */
} DashSegment;

/* Function pointer for building the dynamic JSON body into g_scratch.
   Set at route time, called when DASH_SEG_JSON_BODY starts. */
typedef size_t (*JsonBodyBuilder)(void);
static JsonBodyBuilder g_jsonBodyBuilder  = NULL;
static bool            g_jsonHasConsole   = false;

static DashSegment  g_dashSeg     = DASH_SEG_NONE;

/* Generic flat-buffer segment cursor, used by every segment except
   DASH_SEG_JSON_CONSOLE (which streams with on-the-fly JSON escaping and
   so can't track progress as a simple byte count of the source). */
static const char  *g_dashSegData = NULL;
static size_t       g_dashSegLen  = 0U;
static size_t       g_dashSegSent = 0U;

/* Request buffer — only need the request line, headers are discarded. */
#define DASH_REQ_BUFFER_SIZE     160U

/* Scratch buffer shared (never concurrently) between:
     - rendering the dynamic JSON fields (DASH_SEG_JSON_BODY), and
     - holding the raw console-mirror copy just before streaming it out
       with escaping (DASH_SEG_JSON_CONSOLE).
   Worst case for the JSON fields is ~380 bytes (see dashboard.c commit
   history for the sizing math); sized with margin. Also comfortably
   covers a full CONSOLE_MIRROR_SIZE (512 byte) copy and a bounded
   USB directory listing (~16 entries). */
#define DASH_SCRATCH_BUFFER_SIZE 1024U
static char g_scratch[DASH_SCRATCH_BUFFER_SIZE];

/* Requested TX buffer size for the socket (default is only 512 bytes). */
#define DASH_TX_BUFFER_SIZE      1024U

/* Raw (unescaped) console tail + read cursor for DASH_SEG_JSON_CONSOLE. */
static size_t g_consoleRawLen = 0U;
static size_t g_consoleRawPos = 0U;

/* --------------------------------------------------------------------------
   OTA firmware upload (POST /api/firmware/<size>).

   The client streams the raw application binary (flat image, offset 0 =
   NVM_APP_BASE) as the POST body. Headers are skipped by scanning for the
   "\r\n\r\n" terminator, then every received byte is appended to the OTA
   staging flash region (page-erased on first touch, word-programmed).
   When the declared size has been received: CRC32 the staged image, write
   the bootloader flag page, answer, and request a board reset - the
   bootloader then copies staging -> application and jumps.
   -------------------------------------------------------------------------- */
typedef enum
{
    DASH_FW_IDLE = 0,
    DASH_FW_HEADERS,     /* consuming request headers                      */
    DASH_FW_BODY         /* streaming body bytes into the staging region   */
} DashFwState;

static DashFwState g_fwState      = DASH_FW_IDLE;
static NVM_STREAM  g_fwStream;
static uint32_t    g_fwSize       = 0U;   /* expected body size (from URL) */
static uint32_t    g_fwReceived   = 0U;   /* body bytes appended so far    */
static uint32_t    g_fwHdrMatch   = 0U;   /* rolling "\r\n\r\n" match len  */
static uint32_t    g_fwAckSize    = 0U;   /* staged size for the ack JSON  */
static uint32_t    g_fwAckCrc     = 0U;   /* staged CRC32 for the ack JSON */

/* Requested RX buffer size for the dashboard socket (default 512 is tight
   while the uploader stalls on page erases; TCP flow control would still
   cope, but the extra 512 B of stack heap removes the stalls entirely). */
#define DASH_RX_BUFFER_SIZE      1024U

/* --------------------------------------------------------------------------
   Build the dynamic JSON fields (everything except the console tail) into
   g_scratch. Ends with the opening of the "console" string value so the
   escaped tail can be streamed directly after it. Returns the length.
   -------------------------------------------------------------------------- */
static size_t Dashboard_BuildJsonBody(void)
{
    char ipBuf[16];
    (void)Ethernet_GetIpString(ipBuf, sizeof(ipBuf));

    bool     linkUp    = Ethernet_IsLinkUp();
    uint32_t uptimeSec = Main_GetUptimeMs() / 1000U;

    uint32_t ramUsed    = Main_GetStaticRamUsedBytes();
    uint32_t ramTotal   = Main_GetRamTotalBytes();
    uint32_t ramPct     = (ramTotal > 0U) ? ((ramUsed * 100U) / ramTotal) : 0U;

    /* Flash usage isn't runtime-computable without a linker-exported
       "end of .text/.rodata" symbol (this linker script doesn't provide
       one) — reported as of the last build instead. Keep in sync with
       the map file if buffer sizes change meaningfully. */
    const uint32_t flashUsed  = 239883U;
    const uint32_t flashTotal = 532480U;
    uint32_t flashPct = (flashUsed * 100U) / flashTotal;

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"link\":%d,\"ip\":\"%s\",\"uptime\":%lu,\"rx\":%u,\"tx\":%u,"
        "\"fw\":\"" FW_VERSION "\","
        "\"sw1\":%d,\"sw2\":%d,\"sw3\":%d,"
        "\"ledMode\":\"%s\",\"speed\":%lu,\"allLeds\":%d,"
        "\"ramUsed\":%lu,\"ramTotal\":%lu,\"ramPct\":%lu,\"heapReserved\":%lu,"
        "\"flashUsed\":%lu,\"flashTotal\":%lu,\"flashPct\":%lu,"
        "\"stackUsed\":%lu,\"loopRate\":%lu,\"cpuLoad\":%lu,"
        "\"usbStorage\":\"%s\",\"stage\":%lu,\"tcpcon\":%d,"
        "\"console\":\"",
        linkUp ? 1 : 0,
        ipBuf,
        (unsigned long)uptimeSec,
        (unsigned)ETHFRMRXOK,
        (unsigned)ETHFRMTXOK,
        (SWITCH1_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (SWITCH2_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (SWITCH3_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        Main_GetLedModeName(),
        (unsigned long)Main_GetSpeedMs(),
        Main_GetAllLedsOn() ? 1 : 0,
        (unsigned long)ramUsed, (unsigned long)ramTotal, (unsigned long)ramPct,
        (unsigned long)Main_GetHeapReservedBytes(),
        (unsigned long)flashUsed, (unsigned long)flashTotal, (unsigned long)flashPct,
        (unsigned long)Main_GetApproxStackUsedBytes(),
        (unsigned long)Main_GetLoopRate(),
        (unsigned long)Main_GetCpuLoadPercent(),
        USBStorage_StatusString(),
        (unsigned long)g_loopStage,
        Console_IsConnected() ? 1 : 0);
    #pragma GCC diagnostic pop

    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }

    return (size_t)len;
}

/* --------------------------------------------------------------------------
   RESTful API JSON body builders — one per resource-oriented endpoint.
   Each writes into g_scratch and returns the length. These are set as
   g_jsonBodyBuilder at route time.
   -------------------------------------------------------------------------- */

/* GET /api/leds — LED state and control */
static size_t Dashboard_BuildLedsJson(void)
{
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"mode\":\"%s\",\"speed\":%lu,\"allOn\":%d}",
        Main_GetLedModeName(),
        (unsigned long)Main_GetSpeedMs(),
        Main_GetAllLedsOn() ? 1 : 0);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/switches — switch state + reset hold progress */
static size_t Dashboard_BuildSwitchesJson(void)
{
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"sw1\":%d,\"sw2\":%d,\"sw3\":%d,"
        "\"resetHoldMs\":%lu,\"resetThresholdMs\":%lu}",
        (SWITCH1_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (SWITCH2_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (SWITCH3_Get() == SWITCH1_STATE_PRESSED) ? 1 : 0,
        (unsigned long)Main_GetResetSwitchHoldMs(),
        (unsigned long)Main_GetResetHoldThresholdMs());
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/resources — MCU resource metrics */
static size_t Dashboard_BuildResourcesJson(void)
{
    uint32_t ramUsed    = Main_GetStaticRamUsedBytes();
    uint32_t ramTotal   = Main_GetRamTotalBytes();
    uint32_t ramPct     = (ramTotal > 0U) ? ((ramUsed * 100U) / ramTotal) : 0U;
    const uint32_t flashUsed  = 239883U;
    const uint32_t flashTotal = 532480U;
    uint32_t flashPct = (flashUsed * 100U) / flashTotal;

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ramUsed\":%lu,\"ramTotal\":%lu,\"ramPct\":%lu,"
        "\"heapReserved\":%lu,"
        "\"flashUsed\":%lu,\"flashTotal\":%lu,\"flashPct\":%lu,"
        "\"stackUsed\":%lu,\"loopRate\":%lu,\"cpuLoad\":%lu}",
        (unsigned long)ramUsed, (unsigned long)ramTotal, (unsigned long)ramPct,
        (unsigned long)Main_GetHeapReservedBytes(),
        (unsigned long)flashUsed, (unsigned long)flashTotal, (unsigned long)flashPct,
        (unsigned long)Main_GetApproxStackUsedBytes(),
        (unsigned long)Main_GetLoopRate(),
        (unsigned long)Main_GetCpuLoadPercent());
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/network — network status */
static size_t Dashboard_BuildNetworkJson(void)
{
    char ipBuf[16];
    (void)Ethernet_GetIpString(ipBuf, sizeof(ipBuf));

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"link\":%d,\"ip\":\"%s\",\"uptime\":%lu,\"rx\":%u,\"tx\":%u}",
        Ethernet_IsLinkUp() ? 1 : 0,
        ipBuf,
        (unsigned long)(Main_GetUptimeMs() / 1000U),
        (unsigned)ETHFRMRXOK,
        (unsigned)ETHFRMTXOK);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/reset — ack before the delayed reset fires */
static size_t Dashboard_BuildResetJson(void)
{
    const char body[] = "{\"reset\":true}";
    memcpy(g_scratch, body, sizeof(body) - 1);
    return sizeof(body) - 1;
}

static uint8_t g_usbFileBuf[128];
static char    g_usbFilePath[USB_STORAGE_PATH_MAX + 1U];

static size_t  Dashboard_AppendJsonStr(char *dst, size_t dstSize, size_t pos,
                                       const char *src);

static size_t Dashboard_AppendHex(char *dst, size_t dstSize, size_t pos, uint8_t byte)
{
    static const char hex[] = "0123456789abcdef";

    if (pos + 2U >= dstSize)
    {
        return pos;
    }
    dst[pos++] = hex[(byte >> 4) & 0x0FU];
    dst[pos++] = hex[byte & 0x0FU];
    dst[pos]   = '\0';
    return pos;
}

/* GET /api/usbfile?path=<relative> — bounded read from the mounted USB
   volume root, returned as hex so binary files are safe in JSON. */
static size_t Dashboard_BuildUsbFileJson(void)
{
    size_t bytesRead = 0U;
    bool   ok        = false;
    size_t pos;

    if (g_usbFilePath[0] != '\0')
    {
        ok = USBStorage_ReadFile(g_usbFilePath, g_usbFileBuf,
                                 sizeof(g_usbFileBuf), &bytesRead);
    }

    if (!ok)
    {
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wformat-truncation"
        int len = snprintf(g_scratch, sizeof(g_scratch),
            "{\"ok\":false,\"status\":\"%s\",\"fsErr\":%d,\"bytes\":0}",
            USBStorage_StatusString(), USBStorage_LastFileError());
        #pragma GCC diagnostic pop
        if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
        {
            len = (int)sizeof(g_scratch) - 1;
        }
        return (size_t)len;
    }

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"status\":\"%s\",\"bytes\":%lu,\"hex\":\"",
        USBStorage_StatusString(), (unsigned long)bytesRead);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }

    pos = (size_t)len;
    for (size_t i = 0U; i < bytesRead; i++)
    {
        pos = Dashboard_AppendHex(g_scratch, sizeof(g_scratch), pos, g_usbFileBuf[i]);
    }

    if (pos + 2U < sizeof(g_scratch))
    {
        g_scratch[pos++] = '"';
        g_scratch[pos++] = '}';
        g_scratch[pos]   = '\0';
    }
    return pos;
}

/* GET /api/usbstatus — drive state + capacity for the USB Host tab. */
static size_t Dashboard_BuildUsbStatusJson(void)
{
    uint32_t capacityKB = 0U;
    uint32_t freeKB     = 0U;
    uint32_t fsTotalKB  = 0U;
    bool     haveCap    = USBStorage_GetCapacityKB(&capacityKB);
    bool     haveFree   = USBStorage_GetFreeSpaceKB(&freeKB, &fsTotalKB);
    /* 64-bit math: freeKB*100 overflows uint32 on multi-GB volumes. */
    unsigned freePct    = (haveFree && (fsTotalKB != 0U))
                        ? (unsigned)(((uint64_t)freeKB * 100ULL) / fsTotalKB)
                        : 0U;

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"status\":\"%s\",\"mounted\":%s,"
        "\"capacityKB\":%lu,\"freeKB\":%lu,\"freePct\":%u,"
        "\"fs\":\"FAT\",\"path\":\"" USB_STORAGE_MOUNT_PATH "\"}",
        USBStorage_StatusString(),
        USBStorage_IsMounted() ? "true" : "false",
        haveCap ? (unsigned long)capacityKB : 0UL,
        haveFree ? (unsigned long)freeKB : 0UL,
        freePct);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/usbfiles?path=<dir> — bounded directory listing as JSON.
   The path is parsed at route time into g_usbFilePath ("" = root). */
static size_t Dashboard_BuildUsbFilesJson(void)
{
    static USB_STORAGE_DIR_ENTRY dirEntries[16U];
    size_t count;
    size_t pos;
    size_t i;

    count = USBStorage_ListDir(g_usbFilePath, dirEntries,
                               (sizeof(dirEntries) / sizeof(dirEntries[0])));

    if (count == (size_t)-1)
    {
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wformat-truncation"
        int len = snprintf(g_scratch, sizeof(g_scratch),
            "{\"ok\":false,\"status\":\"%s\",\"fsErr\":%d,\"count\":0,\"files\":[]}",
            USBStorage_StatusString(), (int)SYS_FS_Error());
        #pragma GCC diagnostic pop
        if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
        {
            len = (int)sizeof(g_scratch) - 1;
        }
        return (size_t)len;
    }

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"status\":\"%s\",\"fsErr\":%d,\"count\":%lu,\"files\":[",
        USBStorage_StatusString(), USBStorage_LastDirError(),
        (unsigned long)count);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }

    pos = (size_t)len;
    for (i = 0U; i < count; i++)
    {
        size_t wrote;
        if (pos + 2U >= sizeof(g_scratch))
        {
            break;  /* scratch full — serve what fits */
        }
        wrote = (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
            "%s{\"n\":", (i > 0U) ? "," : "");
        pos = (wrote < (sizeof(g_scratch) - pos)) ? pos + wrote
                                                : sizeof(g_scratch);
        pos = Dashboard_AppendJsonStr(g_scratch, sizeof(g_scratch), pos,
                                      dirEntries[i].name);
        if (pos >= sizeof(g_scratch))
        {
            break;
        }
        wrote = (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
            ",\"s\":%lu,\"d\":%s}",
            (unsigned long)dirEntries[i].size,
            dirEntries[i].isDir ? "true" : "false");
        pos = (wrote < (sizeof(g_scratch) - pos)) ? pos + wrote
                                                : sizeof(g_scratch);
    }

    if (pos + 2U < sizeof(g_scratch))
    {
        g_scratch[pos++] = ']';
        g_scratch[pos++] = '}';
        g_scratch[pos]   = '\0';
    }
    return pos;
}

/* POST /api/firmware/<size> — final ack after the image is staged and the
   bootloader flag written; the board resets ~500 ms later. */
/* ---- CAN endpoints ---------------------------------------------------- */

/* GET /api/canstatus — CAN1 state machine + protocol counters */
static size_t Dashboard_BuildCanStatusJson(void)
{
    uint32_t txOk, txFail, rxTotal;
    uint8_t  txErr, rxErr;
    CAN_StatsGet(&txOk, &txFail, &rxTotal, &txErr, &rxErr);

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"state\":\"%s\",\"node\":%u,\"baud\":500000,"
        "\"txOk\":%lu,\"txFail\":%lu,\"rxTotal\":%lu,"
        "\"pending\":%u,\"txErr\":%u,\"rxErr\":%u,"
        "\"pins\":\"RF7/RF8\",\"mode\":\"poll\"}",
        CAN_StateString(), (unsigned)CAN_NODE_ID,
        (unsigned long)txOk, (unsigned long)txFail,
        (unsigned long)rxTotal, (unsigned)CAN_RxCount(),
        (unsigned)txErr, (unsigned)rxErr);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/canrx — drain up to 8 pending RX frames as JSON */
static size_t Dashboard_BuildCanRxJson(void)
{
    size_t pos = 0U;
    int    count = 0;

    pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
                            "{\"frames\":[");
    while ((count < 8) && (pos + 96U < sizeof(g_scratch)))
    {
        CAN_RxFrame f;
        if (!CAN_RxRead(&f))
        {
            break;
        }
        if (count > 0)
        {
            g_scratch[pos++] = ',';
            g_scratch[pos]   = '\0';
        }
        pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
            "{\"id\":\"0x%08lX\",\"dlc\":%u,\"ext\":%d,\"ts\":%lu,\"data\":\"",
            (unsigned long)f.id, (unsigned)f.dlc, f.extended ? 1 : 0,
            (unsigned long)f.timestamp);
        for (uint8_t i = 0; i < f.dlc; i++)
        {
            pos = Dashboard_AppendHex(g_scratch, sizeof(g_scratch), pos,
                                      f.data[i]);
        }
        pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos, "\"}");
        count++;
    }
    pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
                            "],\"count\":%d}", count);
    return pos;
}

/* GET /api/modbus?addr=N&qty=M — read M holding registers via the same
   map the Modbus TCP server exposes (FC03). */
static uint16_t g_mbAddr = 0U;
static uint16_t g_mbQty  = 1U;

static uint16_t Dashboard_ParseU16Param(const char *reqLine, const char *key)
{
    const char *p = strstr(reqLine, key);
    uint32_t v = 0U;
    uint8_t  digits = 0U;
    if (p == NULL) { return 0xFFFFU; }
    p += strlen(key);
    while ((*p >= '0') && (*p <= '9') && (digits < 5U))
    {
        v = (v * 10U) + (uint32_t)(*p - '0');
        p++;
        digits++;
    }
    if ((digits == 0U) || (v > 0xFFFFU)) { return 0xFFFFU; }
    return (uint16_t)v;
}

static void Dashboard_ParseModbus(const char *reqLine)
{
    uint16_t a = Dashboard_ParseU16Param(reqLine, "addr=");
    uint16_t q = Dashboard_ParseU16Param(reqLine, "qty=");
    g_mbAddr = (a == 0xFFFFU) ? 0U : a;
    g_mbQty  = ((q == 0xFFFFU) || (q == 0U) || (q > 32U)) ? 1U : q;
    if (((uint32_t)g_mbAddr + g_mbQty) > 250U)
    {
        g_mbQty = (uint16_t)(250U - g_mbAddr);
    }
}

static size_t Dashboard_BuildModbusJson(void)
{
    size_t pos = 0U;
    uint16_t i;

    pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
                            "{\"ok\":true,\"port\":%u,\"addr\":%u,\"regs\":[",
                            (unsigned)MODBUS_PORT, (unsigned)g_mbAddr);
    for (i = 0U; i < g_mbQty; i++)
    {
        bool ok;
        uint16_t r = Modbus_ReadRegister((uint16_t)(g_mbAddr + i), &ok);
        if (i > 0U)
        {
            g_scratch[pos++] = ',';
            g_scratch[pos]   = '\0';
        }
        pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
                                "%u", (unsigned)(ok ? r : 0xFFFFU));
    }
    pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos, "]}");
    return pos;
}

static void Dashboard_StartSegment(DashSegment seg);   /* defined below */

/* --------------------------------------------------------------------------
   USB file upload (POST /api/usbupload/<size>?path=<relative>).

   Same streaming shape as the OTA upload: headers are skipped via the
   "\r\n\r\n" terminator, then body bytes stream into a FAT file through
   USBStorage_WriteBegin/Append/End. Bounded by USB_STORAGE_UPLOAD_MAX.
   -------------------------------------------------------------------------- */
typedef enum
{
    DASH_USBUP_IDLE = 0,
    DASH_USBUP_HEADERS,
    DASH_USBUP_BODY
} DashUsbUpState;

static DashUsbUpState g_usbUpState    = DASH_USBUP_IDLE;
static uint32_t       g_usbUpSize     = 0U;
static uint32_t       g_usbUpReceived = 0U;
static uint32_t       g_usbUpHdrMatch = 0U;
static bool           g_usbUpOpened   = false;
static uint32_t       g_usbUpAckSize  = 0U;

static void Dashboard_UsbUpAbort(void)
{
    if (g_usbUpOpened)
    {
        /* Close the partial file, then remove it so a cancelled upload
           doesn't leave a truncated file behind on the stick. */
        (void)USBStorage_WriteEnd();
        (void)USBStorage_DeleteFile(g_usbFilePath);
    }
    g_usbUpState    = DASH_USBUP_IDLE;
    g_usbUpSize     = 0U;
    g_usbUpReceived = 0U;
    g_usbUpHdrMatch = 0U;
    g_usbUpOpened   = false;
}

static size_t Dashboard_BuildUsbUpJson(void)
{
    size_t pos = (size_t)snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"path\":");
    pos = Dashboard_AppendJsonStr(g_scratch, sizeof(g_scratch), pos,
                                  g_usbFilePath);
    pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
        ",\"size\":%lu}", (unsigned long)g_usbUpAckSize);
    return pos;
}

static size_t Dashboard_BuildUsbUpErrJson(void)
{
    size_t pos = (size_t)snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":false,\"path\":");
    pos = Dashboard_AppendJsonStr(g_scratch, sizeof(g_scratch), pos,
                                  g_usbFilePath);
    pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
        ",\"err\":%d}", USBStorage_LastFileError());
    return pos;
}

/* GET /api/usbdelete?path=<relative> — delete one file on the stick. */
static size_t Dashboard_BuildUsbDelJson(void)
{
    bool   ok  = (g_usbFilePath[0] != '\0') &&
                 USBStorage_DeleteFile(g_usbFilePath);
    size_t pos = (size_t)snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":%s,\"path\":", ok ? "true" : "false");
    pos = Dashboard_AppendJsonStr(g_scratch, sizeof(g_scratch), pos,
                                  g_usbFilePath);
    pos += (size_t)snprintf(g_scratch + pos, sizeof(g_scratch) - pos,
        ",\"err\":%d}", USBStorage_LastFileError());
    return pos;
}

static void Dashboard_UsbUpFinalize(void)
{
    bool ok = g_usbUpOpened && USBStorage_WriteEnd();

    if (ok)
    {
        g_usbUpAckSize       = g_usbUpReceived;
        g_jsonBodyBuilder    = Dashboard_BuildUsbUpJson;
        g_jsonHasConsole     = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else
    {
        g_jsonBodyBuilder = Dashboard_BuildUsbUpErrJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    g_usbUpState    = DASH_USBUP_IDLE;
    g_usbUpSize     = 0U;
    g_usbUpReceived = 0U;
    g_usbUpHdrMatch = 0U;
    g_usbUpOpened   = false;
}

static void Dashboard_UsbUpPump(TCP_SOCKET s)
{
    uint8_t  chunk[128];
    uint16_t n;

    while ((n = TCPIP_TCP_GetIsReady(s)) > 0U)
    {
        if (n > (uint16_t)sizeof(chunk))
        {
            n = (uint16_t)sizeof(chunk);
        }
        n = TCPIP_TCP_ArrayGet(s, chunk, n);
        if (n == 0U)
        {
            break;
        }

        if (g_usbUpState == DASH_USBUP_HEADERS)
        {
            static const uint8_t term[4] = {'\r', '\n', '\r', '\n'};
            for (uint16_t i = 0U; i < n; i++)
            {
                if (chunk[i] == term[g_usbUpHdrMatch])
                {
                    g_usbUpHdrMatch++;
                    if (g_usbUpHdrMatch == 4U)
                    {
                        g_usbUpHdrMatch = 0U;
                        g_usbUpState    = DASH_USBUP_BODY;
                        uint16_t bodyLen = (uint16_t)(n - (i + 1U));
                        if ((bodyLen > 0U) && g_usbUpOpened)
                        {
                            if (USBStorage_WriteAppend(&chunk[i + 1U], bodyLen))
                            {
                                g_usbUpReceived += bodyLen;
                            }
                            else
                            {
                                Dashboard_UsbUpFinalize();
                                return;
                            }
                        }
                        break;
                    }
                }
                else
                {
                    g_usbUpHdrMatch = (chunk[i] == '\r') ? 1U : 0U;
                }
            }
        }
        else if (g_usbUpState == DASH_USBUP_BODY)
        {
            if ((g_usbUpReceived + n) > g_usbUpSize)
            {
                n = (uint16_t)(g_usbUpSize - g_usbUpReceived);
            }
            if ((n > 0U) && g_usbUpOpened)
            {
                if (USBStorage_WriteAppend(chunk, n))
                {
                    g_usbUpReceived += n;
                }
                else
                {
                    Dashboard_UsbUpFinalize();
                    return;
                }
            }
        }

        if ((g_usbUpState == DASH_USBUP_BODY) && (g_usbUpReceived >= g_usbUpSize))
        {
            Dashboard_UsbUpFinalize();
            return;
        }
    }

    if ((g_usbUpState == DASH_USBUP_BODY) && (g_usbUpReceived >= g_usbUpSize))
    {
        Dashboard_UsbUpFinalize();
    }
}

/* Parsed /api/cantx parameters */
static uint32_t g_canTxId;
static uint8_t  g_canTxData[CAN_MAX_DATA];
static uint8_t  g_canTxLen;
static bool     g_canTxExt;

static int Dashboard_HexVal(char c)
{
    if ((c >= '0') && (c <= '9')) { return c - '0'; }
    if ((c >= 'A') && (c <= 'F')) { return c - 'A' + 10; }
    if ((c >= 'a') && (c <= 'f')) { return c - 'a' + 10; }
    return -1;
}

/* GET /api/cantx?id=0x...&data=HEX&ext=0|1 — queue one CAN frame */
static void Dashboard_ParseCanTx(const char *reqLine)
{
    const char *p;
    g_canTxId = 0U; g_canTxLen = 0U; g_canTxExt = false;

    p = strstr(reqLine, "id=");
    if (p != NULL)
    {
        /* Parse 0x-prefixed hex or decimal manually — avoids pulling in
           strtoul/stdlib for a handful of bytes of flash. */
        p += 3;
        bool isHex = false;
        if ((p[0] == '0') && ((p[1] == 'x') || (p[1] == 'X')))
        {
            isHex = true;
            p += 2;
        }
        uint32_t v = 0U;
        if (isHex)
        {
            while (Dashboard_HexVal(*p) >= 0)
            {
                v = (v << 4) | (uint32_t)Dashboard_HexVal(*p);
                p++;
            }
        }
        else
        {
            while ((*p >= '0') && (*p <= '9'))
            {
                v = v * 10U + (uint32_t)(*p - '0');
                p++;
            }
        }
        g_canTxId = v;
    }
    p = strstr(reqLine, "data=");
    if (p != NULL)
    {
        p += 5;
        while (((g_canTxLen * 2U) < CAN_MAX_DATA * 2U) &&
               (Dashboard_HexVal(p[0]) >= 0) && (Dashboard_HexVal(p[1]) >= 0))
        {
            g_canTxData[g_canTxLen++] =
                (uint8_t)((Dashboard_HexVal(p[0]) << 4) |
                          Dashboard_HexVal(p[1]));
            p += 2;
        }
    }
    p = strstr(reqLine, "ext=");
    if ((p != NULL) && (p[4] == '1'))
    {
        g_canTxExt = true;
    }
}

static size_t Dashboard_BuildCanTxJson(void)
{
    bool ok = CAN_Send(g_canTxId, g_canTxData, g_canTxLen, g_canTxExt);
    int len = snprintf(g_scratch, sizeof(g_scratch),
                       "{\"ok\":%s,\"id\":\"0x%08lX\",\"len\":%u}",
                       ok ? "true" : "false",
                       (unsigned long)g_canTxId, (unsigned)g_canTxLen);
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* GET /api/canflush — drop all pending RX frames */
static size_t Dashboard_BuildCanFlushJson(void)
{
    CAN_RxFlush();
    return (size_t)snprintf(g_scratch, sizeof(g_scratch), "{\"ok\":true}");
}

/* ------------------------------------------------------------------ */
/* /api/version — firmware identity + latched reset cause             */
/* ------------------------------------------------------------------ */

static uint32_t g_resetCause    = 0xFFFFFFFFu;
static bool     g_resetCauseRd  = false;

static uint32_t Dashboard_ResetCauseGet(void)
{
    if (!g_resetCauseRd)
    {
        g_resetCause   = RCON_ResetCauseGet();
        g_resetCauseRd = true;
    }
    return g_resetCause;
}

static const char *Dashboard_ResetReason(uint32_t cause)
{
    if (cause == 0xFFFFFFFFu)
    {
        return "unread";
    }
    if ((cause & RST_WDTO) != 0u)  { return "watchdog"; }
    if ((cause & RST_SWR)  != 0u)  { return "software"; }
    if ((cause & RST_POR)  != 0u)  { return "power-on"; }
    if ((cause & RST_BOR)  != 0u)  { return "brownout"; }
    if ((cause & RST_EXTR) != 0u)  { return "external"; }
    if ((cause & RST_VREGS)!= 0u)  { return "vreg"; }
    if ((cause & RST_CMR)  != 0u)  { return "cmr"; }
    if ((cause & RST_IDLE) != 0u)  { return "idle"; }
    if ((cause & RST_SLEEP)!= 0u)  { return "sleep"; }
    return "none";
}

static size_t Dashboard_BuildVersionJson(void)
{
    uint32_t cause = Dashboard_ResetCauseGet();

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"fw\":\"" FW_VERSION "\",\"mcu\":\"PIC32MX795F512L\","
        "\"build\":\"" __DATE__ " " __TIME__ "\","
        "\"reset\":\"0x%08lX\",\"reason\":\"%s\"}",
        (unsigned long)cause, Dashboard_ResetReason(cause));
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* ------------------------------------------------------------------ */
/* /api/dns?name=<host> — async DNS lookup via the Harmony DNS client */
/* ------------------------------------------------------------------ */

static char g_dnsQuery[64];

static void Dashboard_ParseDnsName(const char *reqLine)
{
    const char *p = strstr(reqLine, "name=");
    size_t i = 0U;

    g_dnsQuery[0] = '\0';
    if (p == NULL)
    {
        return;
    }
    p += 5U;
    while ((i < (sizeof(g_dnsQuery) - 1U)) && (p[i] != '\0')
           && (p[i] != ' ') && (p[i] != '\r') && (p[i] != '\n'))
    {
        char c = p[i];
        bool ok = ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z'))
               || ((c >= '0') && (c <= '9')) || (c == '.') || (c == '-');
        if (!ok)
        {
            g_dnsQuery[0] = '\0';
            return;
        }
        g_dnsQuery[i] = c;
        i++;
    }
    g_dnsQuery[i] = '\0';
}

static size_t Dashboard_BuildDnsJson(void)
{
    /* DNS client module is disabled for flash budget — endpoint stays as a
       validated placeholder until UDP/DNS client headroom is available. */
    if (g_dnsQuery[0] == '\0')
    {
        return (size_t)snprintf(g_scratch, sizeof(g_scratch),
                                "{\"ok\":false,\"err\":\"bad-name\"}");
    }
    return (size_t)snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":false,\"name\":\"%s\",\"state\":\"unavailable\"}", g_dnsQuery);
}

/* ------------------------------------------------------------------ */
/* /api/ntp — SNTP client status + controls                           */
/*   GET /api/ntp                 -> status JSON                        */
/*   GET /api/ntp?server=a.b.c.d  -> set NTP server (IPv4 literal)      */
/*   GET /api/ntp?sync=1          -> force an immediate poll            */
/* ------------------------------------------------------------------ */

static char  g_ntpServerArg[20];
static bool  g_ntpServerSet    = false;
static bool  g_ntpSyncRequested = false;

static void Dashboard_ParseNtp(const char *reqLine)
{
    const char *p;
    size_t i = 0U;

    g_ntpServerArg[0]   = '\0';
    g_ntpServerSet      = false;
    g_ntpSyncRequested  = false;

    p = strstr(reqLine, "server=");
    if (p != NULL)
    {
        p += 7U;
        while ((i < (sizeof(g_ntpServerArg) - 1U)) && (p[i] != '\0')
               && (p[i] != ' ') && (p[i] != '\r') && (p[i] != '\n')
               && (p[i] != '&'))
        {
            g_ntpServerArg[i] = p[i];
            i++;
        }
        g_ntpServerArg[i] = '\0';
        g_ntpServerSet = true;
    }
    if (strstr(reqLine, "sync=1") != NULL)
    {
        g_ntpSyncRequested = true;
    }
}

/* Build the /api/ntp status JSON into g_scratch; returns body length. */
static size_t Dashboard_BuildNtpJson(void)
{
    char srv[20];
    int len;
    bool serverSet = g_ntpServerSet;
    bool syncReq   = g_ntpSyncRequested;

    if (serverSet)
    {
        (void)NTP_SetServer(g_ntpServerArg);
        g_ntpServerSet = false;
    }
    if (syncReq)
    {
        NTP_RequestSync();
        g_ntpSyncRequested = false;
    }

    /* unix seconds only — the browser formats local time from `unix`. */
    NTP_GetServer(srv, sizeof(srv));
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":true,\"synced\":%d,\"unix\":%lu,"
        "\"server\":\"%s\",\"serverSet\":%s,\"syncRequested\":%s,"
        "\"lastSyncAge\":%lu,\"nextSyncIn\":%lu,\"polls\":%lu,\"rx\":%lu,\"errs\":%lu}",
        NTP_IsSynced() ? 1 : 0,
        (unsigned long)(NTP_IsSynced() ? NTP_GetUnixTime() : 0U),
        srv,
        serverSet ? "true" : "false",
        syncReq ? "true" : "false",
        (unsigned long)NTP_SecsSinceSync(),
        (unsigned long)NTP_SecsToNextSync(),
        (unsigned long)NTP_PollCount(),
        (unsigned long)NTP_RxCount(),
        (unsigned long)NTP_ErrCount());
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* ------------------------------------------------------------------ */
/* /api/settings — persisted device settings                          */
/*   GET /api/settings                 -> status JSON                  */
/*   ?node=N (1-250)  ?auth=0|1  ?ntp=a.b.c.d|default                  */
/* Mutations are applied and saved to flash immediately.               */
/* ------------------------------------------------------------------ */

static bool     g_setNodePending = false;
static uint16_t g_setNodeVal     = 0U;
static bool     g_setAuthPending = false;
static bool     g_setAuthVal     = false;
static bool     g_setNtpPending  = false;
static bool     g_setNtpDefault  = false;
static char     g_setNtpArg[20];

static void Dashboard_ParseSettings(const char *reqLine)
{
    const char *p;
    uint32_t v = 0U;
    int digits = 0;

    g_setNodePending = false;
    g_setAuthPending = false;
    g_setNtpPending  = false;
    g_setNtpDefault  = false;

    p = strstr(reqLine, "node=");
    if (p != NULL)
    {
        p += 5U;
        while ((*p >= '0') && (*p <= '9') && (digits < 4))
        {
            v = v * 10U + (uint32_t)(*p - '0');
            p++;
            digits++;
        }
        if (digits > 0)
        {
            g_setNodeVal     = (uint16_t)v;
            g_setNodePending = true;
        }
    }
    p = strstr(reqLine, "auth=");
    if (p != NULL)
    {
        p += 5U;
        g_setAuthVal     = (*p == '1');
        g_setAuthPending = true;
    }
    p = strstr(reqLine, "ntp=");
    if (p != NULL)
    {
        p += 4U;
        if (strncmp(p, "default", 7) == 0)
        {
            g_setNtpDefault = true;
        }
        else
        {
            size_t i = 0U;
            while ((i < (sizeof(g_setNtpArg) - 1U)) && (p[i] != '\0')
                   && (p[i] != ' ') && (p[i] != '\r') && (p[i] != '\n')
                   && (p[i] != '&'))
            {
                g_setNtpArg[i] = p[i];
                i++;
            }
            g_setNtpArg[i] = '\0';
        }
        g_setNtpPending = true;
    }
}

static size_t Dashboard_BuildSettingsJson(void)
{
    char ntpBuf[20];
    uint8_t ntpIp[4];
    int len;
    bool saved = true;
    bool nodeOk = true;

    if (g_setNodePending)
    {
        nodeOk = SETTINGS_NodeIdSet(g_setNodeVal) && Modbus_NodeIdSet(g_setNodeVal);
        if (nodeOk)
        {
            saved = SETTINGS_Save();
        }
    }
    if (g_setAuthPending)
    {
        SETTINGS_AuthEnabledSet(g_setAuthVal);
        saved = SETTINGS_Save() && saved;
    }
    if (g_setNtpPending)
    {
        if (g_setNtpDefault)
        {
            NTP_SetServerDefault();
        }
        else if (!NTP_SetServer(g_setNtpArg))
        {
            saved = false;
        }
    }

    if (SETTINGS_NtpServerGet(ntpIp))
    {
        (void)snprintf(ntpBuf, sizeof(ntpBuf), "%u.%u.%u.%u",
                       (unsigned)ntpIp[0], (unsigned)ntpIp[1],
                       (unsigned)ntpIp[2], (unsigned)ntpIp[3]);
    }
    else
    {
        NTP_GetServer(ntpBuf, sizeof(ntpBuf));
    }

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":%s,\"node\":%u,\"auth\":%s,\"ntp\":\"%s\",\"saved\":%s}",
        (nodeOk && saved) ? "true" : "false",
        (unsigned)Modbus_NodeIdGet(),
        SETTINGS_AuthEnabledGet() ? "true" : "false",
        ntpBuf,
        saved ? "true" : "false");
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* ------------------------------------------------------------------ */
/* /api/webhook — outbound HTTP POST client (#10)                      */
/*   GET /api/webhook                        -> status JSON             */
/*   GET /api/webhook?ip=a.b.c.d&port=N&path=/x[&body=...] -> queue POST */
/* ------------------------------------------------------------------ */

#define DASH_WH_PATH_MAX 64U
#define DASH_WH_BODY_MAX 128U
static char  g_whIp[20];
static char  g_whPath[DASH_WH_PATH_MAX];
static char  g_whBody[DASH_WH_BODY_MAX];
static bool  g_whHasIp   = false;
static bool  g_whHasPort = false;
static bool  g_whHasPath = false;
static bool  g_whSend    = false;
static uint16_t g_whPort = 80U;
static bool  g_whSendResult = false;

static void Dashboard_WhArg(char *dst, size_t dstSize, const char *reqLine,
                            const char *key)
{
    const char *p = strstr(reqLine, key);
    size_t i = 0U;
    dst[0] = '\0';
    if (p == NULL)
    {
        return;
    }
    p += strlen(key);
    while ((i < dstSize - 1U) && (*p != '\0') && (*p != ' ')
           && (*p != '\r') && (*p != '\n') && (*p != '&'))
    {
        dst[i++] = *p++;
    }
    dst[i] = '\0';
}

static void Dashboard_ParseWebhook(const char *reqLine)
{
    unsigned v = 0U;
    int digits = 0;
    const char *p;

    g_whHasIp = g_whHasPort = g_whHasPath = g_whSend = false;
    g_whPort  = 80U;
    g_whSendResult = false;

    Dashboard_WhArg(g_whIp, sizeof(g_whIp), reqLine, "ip=");
    Dashboard_WhArg(g_whPath, sizeof(g_whPath), reqLine, "path=");
    Dashboard_WhArg(g_whBody, sizeof(g_whBody), reqLine, "body=");
    g_whHasIp = (g_whIp[0] != '\0');
    g_whHasPath = (g_whPath[0] != '\0');

    p = strstr(reqLine, "port=");
    if (p != NULL)
    {
        p += 5U;
        while ((*p >= '0') && (*p <= '9') && (digits < 5))
        {
            v = v * 10U + (unsigned)(*p - '0');
            p++;
            digits++;
        }
        if ((digits > 0) && (v > 0U) && (v <= 65535U))
        {
            g_whPort     = (uint16_t)v;
            g_whHasPort  = true;
        }
    }
    if (g_whHasIp)
    {
        g_whSend = true;
    }
}

static size_t Dashboard_BuildWebhookJson(void)
{
    static const char *const stateNames[] =
        { "idle", "connect", "send", "drain", "done" };
    int len;
    WhkState st;

    if (g_whSend)
    {
        g_whSendResult = Webhook_Send(g_whIp, g_whPort,
                                      g_whHasPath ? g_whPath : NULL,
                                      g_whBody[0] != '\0' ? g_whBody : NULL);
    }
    st = Webhook_GetState();

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"ok\":%s,\"state\":\"%s\",\"result\":%d,"
        "\"sent\":%lu,\"fail\":%lu}",
        g_whSend ? (g_whSendResult ? "true" : "false") : "true",
        (st <= WHK_DONE) ? stateNames[st] : "?",
        Webhook_GetResult(),
        (unsigned long)Webhook_GetSentCount(),
        (unsigned long)Webhook_GetFailCount());
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

static size_t Dashboard_BuildFwJson(void)
{
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wformat-truncation"
    int len = snprintf(g_scratch, sizeof(g_scratch),
        "{\"staged\":true,\"size\":%lu,\"crc\":%lu,\"applying\":true}",
        (unsigned long)g_fwAckSize,
        (unsigned long)g_fwAckCrc);
    #pragma GCC diagnostic pop
    if ((len < 0) || ((size_t)len >= sizeof(g_scratch)))
    {
        len = (int)sizeof(g_scratch) - 1;
    }
    return (size_t)len;
}

/* Upload failed ack (NVM error or size violation); connection stays up so
   the client can read the reason. */
static size_t Dashboard_BuildFwErrJson(void)
{
    const char body[] = "{\"staged\":false,\"err\":\"flash\"}";
    memcpy(g_scratch, body, sizeof(body) - 1);
    return sizeof(body) - 1;
}

static void Dashboard_StartSegment(DashSegment seg);   /* defined below */

/* --------------------------------------------------------------------------
   OTA upload state machine. Called from Dashboard_Tasks() while the
   firmware-upload connection is open. Returns true once the upload is
   finished (acked and queued for send) or aborted.
   -------------------------------------------------------------------------- */
static void Dashboard_FwAbort(void)
{
    g_fwState    = DASH_FW_IDLE;
    g_fwSize     = 0U;
    g_fwReceived = 0U;
    g_fwHdrMatch = 0U;
}

static void Dashboard_FwFinalize(void)
{
    bool ok = NVM_StagingFinish(&g_fwStream);
    uint32_t crc = 0U;

    if (ok && (g_fwReceived > 0U) && (g_fwReceived <= NVM_STG_LENGTH))
    {
#ifdef UNIT_TEST_HOST
        /* Host builds cannot dereference the flash-mapped staging region;
           read the staged bytes back through the RAM flash model. */
        crc = NVM_Crc32(NVM_TestHostPtr(NVM_STG_BASE), g_fwReceived);
#else
        crc = NVM_Crc32((const uint8_t *)NVM_STG_BASE, g_fwReceived);
#endif
        ok = NVM_FlagWrite(g_fwReceived, crc);
    }

    if (ok)
    {
        g_fwAckSize = g_fwReceived;
        g_fwAckCrc  = crc;
        g_jsonBodyBuilder = Dashboard_BuildFwJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
        Main_RequestReset();    /* delayed: response flushes first */
    }
    else
    {
        (void)NVM_FlagClear();
        g_jsonBodyBuilder = Dashboard_BuildFwErrJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    Dashboard_FwAbort();
}

static void Dashboard_FwPump(TCP_SOCKET s)
{
    uint8_t  chunk[128];
    uint16_t n;

    while ((n = TCPIP_TCP_GetIsReady(s)) > 0U)
    {
        if (n > (uint16_t)sizeof(chunk))
        {
            n = (uint16_t)sizeof(chunk);
        }
        n = TCPIP_TCP_ArrayGet(s, chunk, n);
        if (n == 0U)
        {
            break;
        }

        if (g_fwState == DASH_FW_HEADERS)
        {
            /* Scan for the "\r\n\r\n" header terminator byte-by-byte. */
            static const uint8_t term[4] = {'\r', '\n', '\r', '\n'};
            for (uint16_t i = 0U; i < n; i++)
            {
                if (chunk[i] == term[g_fwHdrMatch])
                {
                    g_fwHdrMatch++;
                    if (g_fwHdrMatch == 4U)
                    {
                        g_fwHdrMatch = 0U;
                        g_fwState    = DASH_FW_BODY;
                        /* remainder of this chunk is body */
                        uint16_t bodyLen = (uint16_t)(n - (i + 1U));
                        if (bodyLen > 0U)
                        {
                            (void)NVM_StagingAppend(&g_fwStream, &chunk[i + 1U], bodyLen);
                            g_fwReceived += bodyLen;
                        }
                        break;
                    }
                }
                else
                {
                    g_fwHdrMatch = (chunk[i] == '\r') ? 1U : 0U;
                }
            }
        }
        else if (g_fwState == DASH_FW_BODY)
        {
            if ((g_fwReceived + n) > g_fwSize)
            {
                n = (uint16_t)(g_fwSize - g_fwReceived);   /* clamp overrun */
            }
            if (n > 0U)
            {
                (void)NVM_StagingAppend(&g_fwStream, chunk, n);
                g_fwReceived += n;
            }
        }

        if ((g_fwState == DASH_FW_BODY) && (g_fwReceived >= g_fwSize))
        {
            Dashboard_FwFinalize();
            return;
        }
    }

    /* The whole body can already be complete when it arrived inside the
       initial request read (route-time fast path) — the while loop above
       never runs on an empty RX queue, so check once more here or the
       session would stall in DASH_FW_BODY forever. */
    if ((g_fwState == DASH_FW_BODY) && (g_fwReceived >= g_fwSize))
    {
        Dashboard_FwFinalize();
    }
}

/* Longest suffix of buf (len bytes) that is a proper prefix of "\r\n\r\n"
   — used to seed the rolling header-terminator match when the terminator
   straddles the request-line read. Returns 0..3. */
static uint32_t Dashboard_FwSeedMatch(const char *buf, size_t len)
{
    static const char term[4] = {'\r', '\n', '\r', '\n'};

    for (uint32_t k = 3U; k >= 1U; k--)
    {
        if (len < k)
        {
            continue;
        }
        bool m = true;
        for (uint32_t i = 0U; i < k; i++)
        {
            if ((uint8_t)buf[len - k + i] != (uint8_t)term[i])
            {
                m = false;
                break;
            }
        }
        if (m)
        {
            return k;
        }
    }
    return 0U;
}

/* --------------------------------------------------------------------------
   Apply a simple "?cmd=" action parsed from the request line, if present.
   -------------------------------------------------------------------------- */
static void Dashboard_ApplyCommand(const char *reqLine)
{
    if (strstr(reqLine, "cmd=toggle") != NULL)
    {
        Main_ToggleAllLeds();
    }
    else if (strstr(reqLine, "cmd=mode") != NULL)
    {
        Main_CycleLedMode();
    }
    else if (strstr(reqLine, "cmd=speed") != NULL)
    {
        Main_CycleSpeed();
    }
}

static void Dashboard_ParseUsbFilePath(const char *reqLine)
{
    const char *pathParam;
    size_t src = 0U;
    size_t dst = 0U;

    g_usbFilePath[0] = '\0';

    /* Matches /api/usbfile?path=... and /api/usbfiles?path=... alike. */
    pathParam = strstr(reqLine, "path=");
    if (pathParam == NULL)
    {
        return;
    }
    pathParam += 5U;

    while ((pathParam[src] != '\0') && (pathParam[src] != ' ') &&
           (pathParam[src] != '&') && (dst < USB_STORAGE_PATH_MAX))
    {
        char ch = pathParam[src];

        /* Percent-decode %XX so names with spaces/symbols round-trip. */
        if ((ch == '%') && (pathParam[src + 1U] != '\0') &&
            (pathParam[src + 2U] != '\0') &&
            (pathParam[src + 1U] != ' ') && (pathParam[src + 2U] != ' '))
        {
            char h = pathParam[src + 1U];
            char l = pathParam[src + 2U];
            unsigned int hv = (h >= '0' && h <= '9') ? (unsigned int)(h - '0') :
                 (h >= 'A' && h <= 'F') ? (unsigned int)(h - 'A' + 10) :
                 (h >= 'a' && h <= 'f') ? (unsigned int)(h - 'a' + 10) : 0xFFU;
            unsigned int lv = (l >= '0' && l <= '9') ? (unsigned int)(l - '0') :
                 (l >= 'A' && l <= 'F') ? (unsigned int)(l - 'A' + 10) :
                 (l >= 'a' && l <= 'f') ? (unsigned int)(l - 'a' + 10) : 0xFFU;

            if ((hv <= 0x0FU) && (lv <= 0x0FU))
            {
                ch = (char)((hv << 4) | lv);
                src += 2U;
            }
        }

        g_usbFilePath[dst] = ch;
        dst++;
        src++;
    }
    g_usbFilePath[dst] = '\0';
}


/* Appends a JSON string literal (with surrounding quotes) for a raw name.
   Escapes '"', '\\' and control chars so FAT/LFN names cannot break JSON. */
static size_t Dashboard_AppendJsonStr(char *dst, size_t dstSize, size_t pos,
                                      const char *src)
{
    size_t i = 0U;

    if (pos + 2U >= dstSize)
    {
        return pos;
    }
    dst[pos++] = '"';
    while ((src[i] != '\0') && (pos + 6U < dstSize))
    {
        unsigned char c = (unsigned char)src[i];
        if ((c == '"') || (c == '\\'))
        {
            dst[pos++] = '\\';
            dst[pos++] = (char)c;
        }
        else if (c < 0x20U)
        {
            pos += (size_t)snprintf(dst + pos, dstSize - pos, "\\u%04x", c);
        }
        else
        {
            dst[pos++] = (char)c;
        }
        i++;
    }
    if (pos + 2U < dstSize)
    {
        dst[pos++] = '"';
    }
    dst[pos] = '\0';
    return pos;
}

/* --------------------------------------------------------------------------
   Point the segment cursor at the start of the given flat-buffer segment.
   Does not handle DASH_SEG_JSON_CONSOLE — see Dashboard_StartConsoleSeg().
   -------------------------------------------------------------------------- */
static void Dashboard_StartSegment(DashSegment seg)
{
    g_dashSeg     = seg;
    g_dashSegSent = 0U;

    switch (seg)
    {
        case DASH_SEG_SHELL_HDR:
            g_dashSegData = DASH_HDR_SHELL;
            g_dashSegLen  = sizeof(DASH_HDR_SHELL) - 1U;
            break;

        case DASH_SEG_SHELL:
            g_dashSegData = (const char *)DASH_SHELL_GZ;
            g_dashSegLen  = DASH_SHELL_GZ_LEN;
            break;

        case DASH_SEG_JSON_HEAD:
            g_dashSegData = DASH_JSON_HEAD;
            g_dashSegLen  = sizeof(DASH_JSON_HEAD) - 1U;
            break;

        case DASH_SEG_JSON_BODY:
            g_dashSegLen  = g_jsonBodyBuilder();
            g_dashSegData = g_scratch;
            break;

        case DASH_SEG_JSON_FOOT:
            g_dashSegData = DASH_JSON_FOOT;
            g_dashSegLen  = sizeof(DASH_JSON_FOOT) - 1U;
            break;

        case DASH_SEG_CMD_ACK:
            g_dashSegData = DASH_CMD_ACK;
            g_dashSegLen  = sizeof(DASH_CMD_ACK) - 1U;
            break;

        case DASH_SEG_AUTH:
            g_dashSegData = DASH_AUTH_RESP;
            g_dashSegLen  = sizeof(DASH_AUTH_RESP) - 1U;
            break;

        default:
            g_dashSegData = NULL;
            g_dashSegLen  = 0U;
            break;
    }
}

/* Copies the console mirror tail into g_scratch (safe: the JSON_BODY
   segment that also uses g_scratch has already been fully queued to the
   stack by the time this runs) and resets the escaped-streaming cursor. */
static void Dashboard_StartConsoleSeg(void)
{
    g_dashSeg       = DASH_SEG_JSON_CONSOLE;
    g_consoleRawLen = (size_t)Console_MirrorCopy(g_scratch, sizeof(g_scratch));
    g_consoleRawPos = 0U;
}

/* --------------------------------------------------------------------------
   Queue as much of the current flat-buffer segment as the TX window
   currently allows, advancing g_dashSegSent. Safe to call repeatedly
   across main loop iterations. Returns true once fully queued.
   -------------------------------------------------------------------------- */
static bool Dashboard_SendSegment(TCP_SOCKET s)
{
    while (g_dashSegSent < g_dashSegLen)
    {
        uint16_t txReady = TCPIP_TCP_PutIsReady(s);
        if (txReady == 0U)
        {
            break;  /* TX window full — resume on a later call */
        }
        size_t chunk = g_dashSegLen - g_dashSegSent;
        if (chunk > (size_t)txReady)
        {
            chunk = (size_t)txReady;
        }
        uint16_t written = TCPIP_TCP_ArrayPut(s, (const uint8_t *)&g_dashSegData[g_dashSegSent], (uint16_t)chunk);
        if (written == 0U)
        {
            break;
        }
        g_dashSegSent += written;
    }
    (void)TCPIP_TCP_Flush(s);

    return (g_dashSegSent >= g_dashSegLen);
}

/* --------------------------------------------------------------------------
   Stream the raw console tail (g_scratch[0..g_consoleRawLen)) out as a
   JSON string body, escaping as required, one source byte at a time so
   an escape pair is never split across TCP writes. Returns true once the
   whole raw tail has been consumed.
   -------------------------------------------------------------------------- */
static bool Dashboard_SendConsoleEscaped(TCP_SOCKET s)
{
    while (g_consoleRawPos < g_consoleRawLen)
    {
        char c = g_scratch[g_consoleRawPos];

        /* Control characters we don't bother escaping to \uXXXX — drop
           CR (LF alone is enough for the <pre> to show a line break) and
           anything else below 0x20 (rare: null bytes, stray control
           codes from a misbehaving terminal input). NOTE: '\n' must be
           handled BEFORE this drop — it is itself < 0x20 and would
           otherwise be silently discarded instead of escaped to "\n". */
        if (c == '\r')
        {
            g_consoleRawPos++;
            continue;
        }
        if ((c != '\n') && ((unsigned char)c < 0x20))
        {
            g_consoleRawPos++;
            continue;
        }

        char     escaped[2];
        uint16_t escLen;
        if ((c == '"') || (c == '\\'))
        {
            escaped[0] = '\\';
            escaped[1] = c;
            escLen     = 2U;
        }
        else if (c == '\n')
        {
            escaped[0] = '\\';
            escaped[1] = 'n';
            escLen     = 2U;
        }
        else
        {
            escaped[0] = c;
            escLen     = 1U;
        }

        uint16_t txReady = TCPIP_TCP_PutIsReady(s);
        if (txReady < escLen)
        {
            break;  /* not enough room for this (possibly 2-byte) escape — resume later */
        }
        uint16_t written = TCPIP_TCP_ArrayPut(s, (const uint8_t *)escaped, escLen);
        if (written < escLen)
        {
            break;  /* shouldn't happen given the txReady check, but be safe */
        }
        g_consoleRawPos++;
    }
    (void)TCPIP_TCP_Flush(s);

    return (g_consoleRawPos >= g_consoleRawLen);
}

/* --------------------------------------------------------------------------
   Initialize the dashboard module
   -------------------------------------------------------------------------- */
void Dashboard_Initialize(void)
{
    g_dashSocket = INVALID_SOCKET;
    g_dashSeg    = DASH_SEG_NONE;
}

/* --------------------------------------------------------------------------
   Main task — call every iteration from the main loop
   -------------------------------------------------------------------------- */
void Dashboard_Tasks(void)
{
    if (g_dashSocket == INVALID_SOCKET)
    {
        g_dashSocket = TCPIP_TCP_ServerOpen(IP_ADDRESS_TYPE_IPV4, DASHBOARD_PORT, NULL);
        if (g_dashSocket != INVALID_SOCKET)
        {
            uint16_t txSize = DASH_TX_BUFFER_SIZE;
            uint16_t rxSize = DASH_RX_BUFFER_SIZE;
            (void)TCPIP_TCP_OptionsSet(g_dashSocket, TCP_OPTION_TX_BUFF, &txSize);
            (void)TCPIP_TCP_OptionsSet(g_dashSocket, TCP_OPTION_RX_BUFF, &rxSize);
        }
        return;
    }

    /* Self-clearing reset semaphore; nothing to do, socket returns to
       listening state automatically for server sockets. */
    (void)TCPIP_TCP_WasReset(g_dashSocket);

    if (!TCPIP_TCP_IsConnected(g_dashSocket))
    {
        /* Connection gone (client closed, reset, or we haven't accepted
           one yet) — clear any in-progress send state so a stale
           in-flight send doesn't bleed into the next connection. */
        g_dashSeg = DASH_SEG_NONE;
        Dashboard_FwAbort();
        Dashboard_UsbUpAbort();
        return;
    }

    /* If we're mid-response to the current connection, keep queuing
       whatever fits in the TX window this iteration, then move on to the
       next segment once the current one is fully queued. Don't
       disconnect until the final segment is done — disconnecting early
       is what silently truncated responses before. */
    if (g_dashSeg != DASH_SEG_NONE)
    {
        bool segDone;
        if (g_dashSeg == DASH_SEG_JSON_CONSOLE)
        {
            segDone = Dashboard_SendConsoleEscaped(g_dashSocket);
        }
        else
        {
            segDone = Dashboard_SendSegment(g_dashSocket);
        }

        if (segDone)
        {
            switch (g_dashSeg)
            {
                case DASH_SEG_JSON_HEAD:
                    Dashboard_StartSegment(DASH_SEG_JSON_BODY);
                    break;

                case DASH_SEG_JSON_BODY:
                    if (g_jsonHasConsole)
                    {
                        Dashboard_StartConsoleSeg();
                    }
                    else
                    {
                        /* Non-console builders emit a complete JSON object;
                           DASH_JSON_FOOT exists only to close the open
                           "console":" string on /api/status. Sending it here
                           appended a stray "} and broke JSON.parse. */
                        g_dashSeg = DASH_SEG_NONE;
                        (void)TCPIP_TCP_Disconnect(g_dashSocket);
                    }
                    break;

                case DASH_SEG_JSON_CONSOLE:
                    Dashboard_StartSegment(DASH_SEG_JSON_FOOT);
                    break;

                case DASH_SEG_SHELL_HDR:
                    Dashboard_StartSegment(DASH_SEG_SHELL);
                    break;

                case DASH_SEG_SHELL:
                case DASH_SEG_JSON_FOOT:
                case DASH_SEG_CMD_ACK:
                default:
                    g_dashSeg = DASH_SEG_NONE;
                    (void)TCPIP_TCP_Disconnect(g_dashSocket);
                    break;
            }
        }
        return;
    }

    /* OTA firmware upload in progress: stream body bytes into the staging
       region. Takes precedence over new request parsing. */
    if (g_fwState != DASH_FW_IDLE)
    {
        Dashboard_FwPump(g_dashSocket);
        return;
    }

    /* USB file upload in progress: stream body bytes into the FAT file. */
    if (g_usbUpState != DASH_USBUP_IDLE)
    {
        Dashboard_UsbUpPump(g_dashSocket);
        return;
    }

    uint16_t rxReady = TCPIP_TCP_GetIsReady(g_dashSocket);
    if (rxReady == 0U)
    {
        return;  /* connected, but the request hasn't arrived yet */
    }

    static char reqBuf[DASH_REQ_BUFFER_SIZE];
    uint16_t toRead = rxReady;
    if (toRead > (uint16_t)(sizeof(reqBuf) - 1U))
    {
        toRead = (uint16_t)(sizeof(reqBuf) - 1U);
    }
    uint16_t n = TCPIP_TCP_ArrayGet(g_dashSocket, (uint8_t *)reqBuf, toRead);
    reqBuf[n] = '\0';

    /* OTA firmware upload route: POST /api/firmware/<byteCount>. The body
       streams right after the HTTP headers, so nothing may be discarded —
       hand off to the FW state machine instead. The already-read bytes
       beyond the request line are scanned for the "\r\n\r\n" terminator
       (and seeded into the rolling match if the terminator straddles). */
    const char *fwPath = strstr(reqBuf, "/api/firmware/");
    if (fwPath != NULL)
    {
        uint32_t declared = 0U;
        const char *pDig  = fwPath + 14U;   /* strlen("/api/firmware/") */
        while ((*pDig >= '0') && (*pDig <= '9'))
        {
            declared = (declared * 10U) + (uint32_t)(*pDig - '0');
            pDig++;
        }

        if ((declared > 0U) && (declared <= NVM_STG_LENGTH))
        {
            const char *lineEnd = strstr(reqBuf, "\r\n");
            const char *rest    = (lineEnd != NULL) ? (lineEnd + 2) : reqBuf;
            size_t      restLen = (size_t)n - (size_t)(rest - reqBuf);
            const char *term    = NULL;

            for (size_t i = 0U; (restLen >= 4U) && (i + 4U <= restLen); i++)
            {
                if (memcmp(rest + i, "\r\n\r\n", 4) == 0)
                {
                    term = rest + i;
                    break;
                }
            }

            NVM_StagingBegin(&g_fwStream);
            g_fwSize     = declared;
            g_fwReceived = 0U;

            if (term != NULL)
            {
                size_t bodyLen = restLen - (size_t)(term - rest) - 4U;
                g_fwState = DASH_FW_BODY;
                if (bodyLen > 0U)
                {
                    (void)NVM_StagingAppend(&g_fwStream, (const uint8_t *)term + 4, (uint32_t)bodyLen);
                    g_fwReceived += (uint32_t)bodyLen;
                }
            }
            else
            {
                g_fwState    = DASH_FW_HEADERS;
                g_fwHdrMatch = Dashboard_FwSeedMatch(rest, restLen);
            }

            Dashboard_FwPump(g_dashSocket);   /* body bytes may already be buffered */
            return;
        }
        /* Invalid declared size: fall through and treat as an unknown route. */
    }

    /* USB file upload route: POST /api/usbupload/<byteCount>?path=<name>.
       Same header-terminator handoff as the firmware upload. */
    const char *usbUpPath = strstr(reqBuf, "/api/usbupload/");
    if (usbUpPath != NULL)
    {
        uint32_t declared = 0U;
        const char *pDig  = usbUpPath + 15U;  /* strlen("/api/usbupload/") */
        while ((*pDig >= '0') && (*pDig <= '9'))
        {
            declared = (declared * 10U) + (uint32_t)(*pDig - '0');
            pDig++;
        }

        if ((declared > 0U) && (declared <= USB_STORAGE_UPLOAD_MAX))
        {
            Dashboard_ParseUsbFilePath(reqBuf);
            if (g_usbFilePath[0] != '\0')
            {
                const char *lineEnd = strstr(reqBuf, "\r\n");
                const char *rest    = (lineEnd != NULL) ? (lineEnd + 2) : reqBuf;
                size_t      restLen = (size_t)n - (size_t)(rest - reqBuf);
                const char *term    = NULL;

                for (size_t i = 0U; (restLen >= 4U) && (i + 4U <= restLen); i++)
                {
                    if (memcmp(rest + i, "\r\n\r\n", 4) == 0)
                    {
                        term = rest + i;
                        break;
                    }
                }

                g_usbUpOpened   = USBStorage_WriteBegin(g_usbFilePath);
                g_usbUpSize     = declared;
                g_usbUpReceived = 0U;

                if (!g_usbUpOpened)
                {
                    /* Open failed (unmounted/bad path/disk error): answer
                       now rather than parking the session in BODY state. */
                    g_usbUpState = DASH_USBUP_IDLE;
                    g_jsonBodyBuilder = Dashboard_BuildUsbUpErrJson;
                    g_jsonHasConsole  = false;
                    Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
                    return;
                }

                if (term != NULL)
                {
                    size_t bodyLen = restLen - (size_t)(term - rest) - 4U;
                    if (bodyLen > (size_t)declared)
                    {
                        bodyLen = (size_t)declared;   /* clamp overrun */
                    }
                    g_usbUpState = DASH_USBUP_BODY;
                    if ((bodyLen > 0U) && g_usbUpOpened)
                    {
                        if (USBStorage_WriteAppend((const uint8_t *)term + 4,
                                                   bodyLen))
                        {
                            g_usbUpReceived += (uint32_t)bodyLen;
                        }
                        else
                        {
                            Dashboard_UsbUpFinalize();
                            return;
                        }
                    }
                }
                else
                {
                    g_usbUpState    = DASH_USBUP_HEADERS;
                    g_usbUpHdrMatch = Dashboard_FwSeedMatch(rest, restLen);
                }

                Dashboard_UsbUpPump(g_dashSocket);
                return;
            }
        }
        /* Invalid size/path: fall through to the unknown-route shell. */
    }

    /* Discard any remaining buffered bytes (request headers/body we don't need) */
    uint16_t remaining = TCPIP_TCP_GetIsReady(g_dashSocket);
    while (remaining > 0U)
    {
        uint8_t discard[64];
        uint16_t chunk = remaining;
        if (chunk > (uint16_t)sizeof(discard))
        {
            chunk = (uint16_t)sizeof(discard);
        }
        (void)TCPIP_TCP_ArrayGet(g_dashSocket, discard, chunk);
        remaining = TCPIP_TCP_GetIsReady(g_dashSocket);
    }

    /* Route on the request line. Order matters: check the specific
       routes before falling back to the SPA shell for everything else
       (including plain "GET / HTTP/1.1").

       RESTful API endpoints (resource-oriented, no console tail):
         GET /api/leds       -> {"mode":"Running","speed":100,"allOn":false}
         GET /api/switches   -> {"sw1":0,"sw2":0,"sw3":0,"resetHoldMs":0,...}
         GET /api/resources  -> {"ramUsed":...,"ramTotal":...,...}
         GET /api/network    -> {"link":1,"ip":"...","uptime":...,"rx":...,"tx":...}
         GET /api/reset      -> {"reset":true}  (triggers a delayed board reset)

       Legacy endpoints (kept for the SPA):
         GET /api/status     -> full status JSON with console tail
         GET /cmd?cmd=...    -> 204 ack (LED control actions) */
    /* Auth gate (#9): when enabled via /api/settings?auth=1, every /api
       and /cmd route requires ?key=DASH_AUTH_KEY. /api/settings stays
       open so the gate can always be lifted; the SPA shell ("/") is
       public but its API calls will 401 until the key is supplied. */
    if (SETTINGS_AuthEnabledGet()
        && ((strstr(reqBuf, "/api/") != NULL) || (strstr(reqBuf, "/cmd") != NULL))
        && (strstr(reqBuf, "/api/settings") == NULL)
        && (strstr(reqBuf, "key=" DASH_AUTH_KEY) == NULL))
    {
        Dashboard_StartSegment(DASH_SEG_AUTH);
    }
    else if (strstr(reqBuf, "/api/status") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildJsonBody;
        g_jsonHasConsole  = true;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/leds") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildLedsJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/switches") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildSwitchesJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/resources") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildResourcesJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/network") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildNetworkJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/version") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildVersionJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/dns") != NULL)
    {
        Dashboard_ParseDnsName(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildDnsJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/ntp") != NULL)
    {
        Dashboard_ParseNtp(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildNtpJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/webhook") != NULL)
    {
        Dashboard_ParseWebhook(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildWebhookJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/settings") != NULL)
    {
        Dashboard_ParseSettings(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildSettingsJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/modbus") != NULL)
    {
        Dashboard_ParseModbus(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildModbusJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/usbstatus") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildUsbStatusJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/usbdelete") != NULL)
    {
        Dashboard_ParseUsbFilePath(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildUsbDelJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/usbfiles") != NULL)
    {
        /* NOTE: must be tested before /api/usbfile — "usbfiles" contains
           "usbfile" as a substring. */
        Dashboard_ParseUsbFilePath(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildUsbFilesJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/usbfile") != NULL)
    {
        Dashboard_ParseUsbFilePath(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildUsbFileJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/canstatus") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildCanStatusJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/canrx") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildCanRxJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/cantx") != NULL)
    {
        Dashboard_ParseCanTx(reqBuf);
        g_jsonBodyBuilder = Dashboard_BuildCanTxJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/canflush") != NULL)
    {
        g_jsonBodyBuilder = Dashboard_BuildCanFlushJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "/api/reset") != NULL)
    {
        Main_RequestReset();
        g_jsonBodyBuilder = Dashboard_BuildResetJson;
        g_jsonHasConsole  = false;
        Dashboard_StartSegment(DASH_SEG_JSON_HEAD);
    }
    else if (strstr(reqBuf, "cmd=") != NULL)
    {
        Dashboard_ApplyCommand(reqBuf);
        Dashboard_StartSegment(DASH_SEG_CMD_ACK);
    }
    else
    {
        Dashboard_StartSegment(DASH_SEG_SHELL_HDR);
    }
    /* The g_dashSeg branch above takes over from the next call (or
       immediately, if Dashboard_Tasks() is invoked again this same
       iteration) to queue the segment and whatever follows it. */
}
