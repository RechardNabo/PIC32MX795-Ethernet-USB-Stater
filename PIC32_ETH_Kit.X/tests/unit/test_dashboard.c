/*
 * Unit tests for src/dashboard.c — the embedded HTTP server. Exercises the
 * real request parser, segment state machine and JSON builders over a
 * mocked TCP/IP socket (tests/support/test_harmony_mocks.c), including the
 * USB-host API routes and the OTA firmware-upload path (real nvm_flash.c
 * host flash model).
 *
 * Naming rule: test_<module>_<condition>_<expected_result>
 */
#include "unity.h"

#include <stdio.h>
#include <string.h>

#include "dashboard.h"
#include "usb_storage.h"
#include "nvm_flash.h"
#include "can.h"
#include "modbus.h"
#include "console.h"
#include "ntp.h"
#include "settings.h"
#include "webhook.h"
#include "peripheral/can/plib_can1.h"
#include "test_harmony_mocks.h"

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

void setUp(void)
{
    Mock_Reset();
    Mock_TcpReset();
    USBStorage_TestReset();   /* usb_storage statics persist across tests */
    NTP_TestReset();         /* ntp statics persist across tests */
    SETTINGS_TestReset();    /* settings statics persist across tests */
    Webhook_TestReset();     /* webhook FSM statics persist across tests */
    Modbus_Init();           /* picks up default node id */
    Dashboard_Initialize();
    Dashboard_Tasks();          /* opens the listening socket */
}

void tearDown(void)
{
}

/* Push one request, pump the state machine until the response is fully
   sent (disconnect) or the iteration budget runs out. Returns total TX
   bytes captured for this request. */
static size_t HttpRequestBuf(const void *req, size_t reqLen)
{
    Mock_TcpPushRx(req, (uint16_t)reqLen);

    int dc = Mock_TcpDisconnectCalls();
    for (int i = 0; i < 500; i++)
    {
        Dashboard_Tasks();
        if (Mock_TcpDisconnectCalls() > dc)
        {
            break;
        }
    }
    return Mock_TcpTxLen();
}

static size_t HttpRequest(const char *req)
{
    return HttpRequestBuf(req, strlen(req));
}

/* Pointer just past the HTTP header terminator, or NULL. */
static const char *HttpBody(const uint8_t *tx, size_t len)
{
    for (size_t i = 0U; i + 4U <= len; i++)
    {
        if (memcmp(tx + i, "\r\n\r\n", 4U) == 0)
        {
            return (const char *)(tx + i + 4U);
        }
    }
    return NULL;
}

/* Minimal JSON sanity check: braces/brackets balanced outside strings,
   strings properly terminated. Catches the class of bug where a stray
   segment (e.g. the console FOOT) is appended after a complete object. */
static bool JsonSane(const char *json)
{
    int depth = 0;
    bool inStr = false;
    bool esc   = false;

    for (const char *p = json; *p != '\0'; p++)
    {
        char c = *p;
        if (inStr)
        {
            if (esc)        { esc = false; }
            else if (c == '\\') { esc = true; }
            else if (c == '"')  { inStr = false; }
            continue;
        }
        if (c == '"')      { inStr = true; continue; }
        if (c == '{' || c == '[') { depth++; }
        if (c == '}' || c == ']') { depth--; if (depth < 0) return false; }
    }
    return (!inStr) && (depth == 0) && (!esc);
}

/* Re-open the connection after a disconnect (mock stays "open", just
   flip connected back — same as a client reconnecting to port 80). */
static void Reconnect(void)
{
    Mock_TcpSetConnected(true);
}

/* Mount the USB drive through the real usb_storage module + mocks. */
static void MountUsbDrive(void)
{
    Mock_MediaSetPresent(true);
    USBStorage_Initialize();
    Mock_UsbHostFireScsiAttach();
    g_mockMain.uptimeMs += 2000U;
    Mock_SysFsSetMountResult(SYS_FS_RES_SUCCESS);
    Mock_SysFsSetError(SYS_FS_ERROR_OK);
    USBStorage_Tasks();
}

/* ------------------------------------------------------------------ */
/* Shell page                                                          */
/* ------------------------------------------------------------------ */

void test_dashboard_root_serves_html_shell(void)
{
    size_t tx = HttpRequest("GET / HTTP/1.1\r\nHost: x\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    /* Shell is served gzip-compressed (dashboard.html -> dash_shell_gz.h). */
    TEST_ASSERT_NOT_NULL(strstr((const char *)Mock_TcpTxData(),
                                "Content-Encoding: gzip"));
    TEST_ASSERT_EQUAL_HEX8(0x1f, (uint8_t)body[0]);
    TEST_ASSERT_EQUAL_HEX8(0x8b, (uint8_t)body[1]);
    TEST_ASSERT_GREATER_THAN(5000U, tx);
}

void test_dashboard_unknown_route_serves_shell(void)
{
    size_t tx = HttpRequest("GET /no/such/page HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);
    /* Gzipped shell: body begins with the gzip magic 1f 8b. */
    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_EQUAL_HEX8(0x1f, (uint8_t)body[0]);
    TEST_ASSERT_EQUAL_HEX8(0x8b, (uint8_t)body[1]);
    (void)tx;
}

/* ------------------------------------------------------------------ */
/* JSON API endpoints                                                  */
/* ------------------------------------------------------------------ */

void test_dashboard_api_leds_returns_valid_json(void)
{
    size_t tx = HttpRequest("GET /api/leds HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"mode\":\"Running\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"speed\":100"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"allOn\":0"));
    TEST_ASSERT_TRUE(JsonSane(body));
    /* Regression: the console FOOT segment must NOT be appended to
       non-console endpoints (it produced a stray "}" and broke
       JSON.parse in the browser). */
    TEST_ASSERT_NULL(strstr(body, "}\"}"));
}

void test_dashboard_api_switches_reports_portd_state(void)
{
    MOCK_PORTD = 0xFFFFFFFFUL & ~(1U << 6);   /* SW1 pressed (active-low) */
    size_t tx = HttpRequest("GET /api/switches HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"sw1\":1"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"sw2\":0"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"sw3\":0"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_resources_reports_metrics(void)
{
    size_t tx = HttpRequest("GET /api/resources HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ramUsed\":20480"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ramTotal\":131072"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"heapReserved\":49152"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"loopRate\":10000"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_network_reports_link_and_ip(void)
{
    Mock_EthernetSetIp("10.0.0.5");
    size_t tx = HttpRequest("GET /api/network HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"link\":1"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ip\":\"10.0.0.5\""));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_network_link_down(void)
{
    Mock_EthernetSetLink(false);
    size_t tx = HttpRequest("GET /api/network HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"link\":0"));
}

void test_dashboard_api_status_streams_escaped_console(void)
{
    static const char mirror[] = "alpha\nbeta\"q\" \\ end";
    Console_TestReset();
    Console_Print(mirror);
    size_t tx = HttpRequest("GET /api/status HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"console\":\""));
    /* newline -> \n, quote -> \", backslash -> \\ in the JSON string. */
    TEST_ASSERT_NOT_NULL(strstr(body, "alpha\\nbeta\\\"q\\\" \\\\ end"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_reset_requests_board_reset(void)
{
    int before = Mock_MainRequestResetCalls();
    size_t tx = HttpRequest("GET /api/reset HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_EQUAL(before + 1, Mock_MainRequestResetCalls());
    TEST_ASSERT_NOT_NULL(strstr(body, "\"reset\":true"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

/* ------------------------------------------------------------------ */
/* Command endpoint                                                    */
/* ------------------------------------------------------------------ */

void test_dashboard_cmd_toggle_acks_and_toggles(void)
{
    size_t tx = HttpRequest("GET /cmd?cmd=toggle HTTP/1.1\r\n\r\n");
    TEST_ASSERT_EQUAL(1, Mock_MainToggleAllLedsCalls());
    TEST_ASSERT_NOT_NULL(strstr((const char *)Mock_TcpTxData(),
                                "204 No Content"));
    (void)tx;
}

void test_dashboard_cmd_mode_and_speed_cycle(void)
{
    (void)HttpRequest("GET /cmd?cmd=mode HTTP/1.1\r\n\r\n");
    Reconnect();
    (void)HttpRequest("GET /cmd?cmd=speed HTTP/1.1\r\n\r\n");

    TEST_ASSERT_EQUAL(1, Mock_MainCycleLedModeCalls());
    TEST_ASSERT_EQUAL(1, Mock_MainCycleSpeedCalls());
}

/* ------------------------------------------------------------------ */
/* USB host API routes                                                 */
/* ------------------------------------------------------------------ */

void test_dashboard_api_usbstatus_unmounted(void)
{
    size_t tx = HttpRequest("GET /api/usbstatus HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"status\":\"starting\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"mounted\":false"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_usbstatus_mounted_reports_capacity(void)
{
    MountUsbDrive();
    Mock_DiskSetSectorCount(15633408U);

    size_t tx = HttpRequest("GET /api/usbstatus HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"status\":\"mounted\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"mounted\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"capacityKB\":7816704"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_usbfiles_lists_directory(void)
{
    MountUsbDrive();
    static const MockDirEntry dir[] = {
        { "WBDesign20.svg", 37744U, false },
        { "System Volume Information", 0U, true },
    };
    Mock_FatFsResetDir(dir, 2);

    size_t tx = HttpRequest("GET /api/usbfiles HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"count\":2"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"n\":\"WBDesign20.svg\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"n\":\"System Volume Information\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"d\":true"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_usbfiles_percent_decodes_path(void)
{
    MountUsbDrive();
    Mock_FatFsResetDir(NULL, 0);

    (void)HttpRequest("GET /api/usbfiles?path=System%20Volume%20Information"
                      " HTTP/1.1\r\n\r\n");
    /* The decoded path must reach FatFs intact. */
    TEST_ASSERT_EQUAL_STRING("0:/System Volume Information",
                             Mock_FatFsLastOpendirPath());
}

void test_dashboard_api_usbfiles_rejects_traversal(void)
{
    MountUsbDrive();
    size_t tx = HttpRequest("GET /api/usbfiles?path=..%2F..%2Fetc"
                            " HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":false"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_usbfile_returns_hex_preview(void)
{
    MountUsbDrive();
    static const uint8_t svg[] = {'<', 's', 'v', 'g'};
    Mock_FatFsSetFileData(svg, sizeof(svg));

    size_t tx = HttpRequest("GET /api/usbfile?path=WBDesign20.svg"
                            " HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"bytes\":4"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"hex\":\"3c737667\""));
    TEST_ASSERT_TRUE(JsonSane(body));
}

/* ------------------------------------------------------------------ */
/* OTA firmware upload                                                 */
/* ------------------------------------------------------------------ */

void test_dashboard_ota_upload_stages_image_and_acks(void)
{
    /* Whole request + 16-byte body pushed in one RX burst — exercises the
       route-time fast path where the body is already inside reqBuf. */
    static const char reqPrefix[] =
        "POST /api/firmware/16 HTTP/1.1\r\nContent-Length: 16\r\n\r\n";
    static const uint8_t fwBody[16] = {
        0x4D, 0x5A, 0x90, 0x00, 0x03, 0x00, 0x00, 0x00,
        0x04, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00
    };
    uint8_t req[128];
    size_t  reqLen = 0U;

    memcpy(req, reqPrefix, sizeof(reqPrefix) - 1U);
    reqLen = sizeof(reqPrefix) - 1U;
    memcpy(req + reqLen, fwBody, sizeof(fwBody));
    reqLen += sizeof(fwBody);

    int resetsBefore = Mock_MainRequestResetCalls();
    /* Binary-safe: the body contains NUL bytes, so strlen() won't work. */
    size_t tx = HttpRequestBuf(req, reqLen);
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    /* Staged bytes landed in the host flash model, byte-identical. */
    const uint8_t *staged = NVM_TestHostPtr(NVM_STG_BASE);
    TEST_ASSERT_NOT_NULL(staged);
    TEST_ASSERT_EQUAL_MEMORY(fwBody, staged, sizeof(fwBody));

    /* Flag page written with size + matching CRC32. */
    TEST_ASSERT_EQUAL_UINT32(NVM_OTA_MAGIC, NVM_FLAG_MAGIC);
    TEST_ASSERT_EQUAL_UINT32(sizeof(fwBody), NVM_FLAG_SIZE);
    TEST_ASSERT_EQUAL_UINT32(NVM_Crc32(fwBody, sizeof(fwBody)),
                             NVM_FLAG_CRC);

    /* Ack JSON + delayed reset request. */
    TEST_ASSERT_NOT_NULL(strstr(body, "\"staged\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"size\":16"));
    TEST_ASSERT_EQUAL(resetsBefore + 1, Mock_MainRequestResetCalls());
    TEST_ASSERT_TRUE(JsonSane(body));
}

/* ------------------------------------------------------------------ */
/* CAN endpoints                                                       */
/* ------------------------------------------------------------------ */

void test_dashboard_api_canstatus_returns_valid_json(void)
{
    size_t tx = HttpRequest("GET /api/canstatus HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"state\":\"ok\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"node\":1"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"baud\":500000"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_canrx_drains_frames(void)
{
    uint8_t d1[2] = {0xDE, 0xAD};
    uint8_t d2[3] = {0x01, 0x02, 0x03};
    CAN_Initialize();
    Mock_Can1InjectRx(0x18FF0001, 2, d1);
    Mock_Can1InjectRx(0x0801FF20, 3, d2);

    size_t tx = HttpRequest("GET /api/canrx HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"count\":2"));
    TEST_ASSERT_NOT_NULL(strstr(body, "0x18FF0001"));
    TEST_ASSERT_NOT_NULL(strstr(body, "dead"));
    TEST_ASSERT_NOT_NULL(strstr(body, "010203"));
    TEST_ASSERT_TRUE(JsonSane(body));

    /* Ring drained — second poll reports zero pending. */
    Reconnect();
    tx = HttpRequest("GET /api/canrx HTTP/1.1\r\n\r\n");
    body = HttpBody(Mock_TcpTxData(), tx);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"count\":0"));
}

void test_dashboard_api_cantx_sends_frame(void)
{
    uint32_t txBefore = Mock_Can1TxCount();
    size_t tx = HttpRequest(
        "GET /api/cantx?id=0x18FF0001&data=DEADBEEF&ext=1 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_EQUAL_UINT32(txBefore + 1, Mock_Can1TxCount());
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_cantx_rejects_short_id_for_extended(void)
{
    /* ext=1 with id <= 0x7FF is rejected by CAN_Send's guard. */
    uint32_t txBefore = Mock_Can1TxCount();
    size_t tx = HttpRequest(
        "GET /api/cantx?id=0x123&data=AA&ext=1 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":false"));
    TEST_ASSERT_EQUAL_UINT32(txBefore, Mock_Can1TxCount());
}

void test_dashboard_api_canflush_empties_ring(void)
{
    uint8_t d[1] = {0x5A};
    CAN_Initialize();
    Mock_Can1InjectRx(0x123, 1, d);

    size_t tx = HttpRequest("GET /api/canflush HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));

    Reconnect();
    tx = HttpRequest("GET /api/canrx HTTP/1.1\r\n\r\n");
    body = HttpBody(Mock_TcpTxData(), tx);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"count\":0"));
}

/* ------------------------------------------------------------------ */
/* /api/version, /api/dns, usbstatus free space                       */
/* ------------------------------------------------------------------ */

void test_dashboard_api_version_returns_fw_and_reset(void)
{
    Mock_RconSet(0x00000012u);   /* POR | WDTO */

    size_t tx = HttpRequest("GET /api/version HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"fw\":\"1.4.0-can\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"mcu\":\"PIC32MX795F512L\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"reset\":\"0x00000012\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"reason\":\"watchdog\""));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_dns_bad_name_rejected(void)
{
    size_t tx = HttpRequest("GET /api/dns?name=bad!name HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":false"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"err\":\"bad-name\""));
    TEST_ASSERT_EQUAL(0, Mock_DnsResolveCalls());
}

void test_dashboard_api_dns_reports_unavailable(void)
{
    /* DNS client module is disabled for flash budget: the endpoint validates
       the name then reports "unavailable" without touching the DNS client. */
    size_t tx = HttpRequest("GET /api/dns?name=example.com HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":false"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"state\":\"unavailable\""));
    TEST_ASSERT_EQUAL(0, Mock_DnsResolveCalls());
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_usbstatus_includes_free_space(void)
{
    MountUsbDrive();
    Mock_DiskSetSectorCount(15633408U);
    Mock_FatFsSetFreeSpace(3900000U, 64U, 512U, 3900002U, FR_OK);

    size_t tx = HttpRequest("GET /api/usbstatus HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"freeKB\":124800000"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"freePct\":100"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

/* ------------------------------------------------------------------ */
/* USB file upload + delete                                            */
/* ------------------------------------------------------------------ */

void test_dashboard_usbupload_streams_body_to_fatfs(void)
{
    MountUsbDrive();
    static const char payload[] = "hello stick";
    char req[256];
    int  len = snprintf(req, sizeof(req),
        "POST /api/usbupload/%u?path=notes/hello.txt HTTP/1.1\r\n"
        "Content-Length: %u\r\n\r\n%s",
        (unsigned)(sizeof(payload) - 1U),
        (unsigned)(sizeof(payload) - 1U), payload);

    size_t tx = HttpRequestBuf(req, (size_t)len);
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    /* Body bytes landed in the mock FAT write session, byte-identical. */
    TEST_ASSERT_EQUAL_UINT32(sizeof(payload) - 1U, Mock_FatFsWrittenSize());
    TEST_ASSERT_EQUAL_MEMORY(payload, Mock_FatFsWrittenData(),
                             sizeof(payload) - 1U);
    TEST_ASSERT_EQUAL_STRING("0:/notes/hello.txt", Mock_FatFsWrittenPath());

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"size\":11"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_usbupload_split_across_rx_bursts(void)
{
    MountUsbDrive();
    static const char part1[] =
        "POST /api/usbupload/10?path=split.bin HTTP/1.1\r\n"
        "Content-Length: 10\r\n\r\n";
    static const char part2[] = "0123456789";

    /* Headers first — pump until the state machine parks in BODY. */
    Mock_TcpPushRx(part1, (uint16_t)(sizeof(part1) - 1U));
    for (int i = 0; i < 20; i++) { Dashboard_Tasks(); }

    /* Then the body in a second burst. */
    int dc = Mock_TcpDisconnectCalls();
    Mock_TcpPushRx(part2, (uint16_t)(sizeof(part2) - 1U));
    for (int i = 0; i < 500; i++)
    {
        Dashboard_Tasks();
        if (Mock_TcpDisconnectCalls() > dc) { break; }
    }

    TEST_ASSERT_EQUAL_UINT32(10U, Mock_FatFsWrittenSize());
    TEST_ASSERT_EQUAL_MEMORY(part2, Mock_FatFsWrittenData(), 10U);
    const char *body = HttpBody(Mock_TcpTxData(), Mock_TcpTxLen());
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
}

void test_dashboard_usbupload_unmounted_fails_fast(void)
{
    /* No MountUsbDrive — WriteBegin fails, error JSON, no file written. */
    char req[160];
    int  len = snprintf(req, sizeof(req),
        "POST /api/usbupload/4?path=x.bin HTTP/1.1\r\n\r\nABCD");

    size_t tx = HttpRequestBuf(req, (size_t)len);
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":false"));
    TEST_ASSERT_TRUE(JsonSane(body));
    TEST_ASSERT_EQUAL(0, Mock_FatFsWriteCalls());
}

void test_dashboard_usbupload_rejects_traversal_path(void)
{
    MountUsbDrive();
    char req[192];
    int  len = snprintf(req, sizeof(req),
        "POST /api/usbupload/4?path=..%%2F..%%2Fevil.bin HTTP/1.1\r\n\r\nABCD");

    size_t tx = HttpRequestBuf(req, (size_t)len);
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    /* Path decodes to ../../evil.bin -> PathIsSafe rejects -> error JSON,
       and no FAT write session is opened. */
    TEST_ASSERT_EQUAL(0, Mock_FatFsWriteCalls());
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":false"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_usbdelete_removes_file(void)
{
    MountUsbDrive();
    size_t tx = HttpRequest(
        "GET /api/usbdelete?path=old/report.csv HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_EQUAL(1, Mock_FatFsUnlinkCalls());
    TEST_ASSERT_EQUAL_STRING("0:/old/report.csv", Mock_FatFsLastUnlinkPath());
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_usbdelete_unmounted_fails(void)
{
    size_t tx = HttpRequest(
        "GET /api/usbdelete?path=x.txt HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":false"));
    TEST_ASSERT_EQUAL(0, Mock_FatFsUnlinkCalls());
    TEST_ASSERT_TRUE(JsonSane(body));
}

/* ------------------------------------------------------------------ */
/* NTP endpoint                                                        */
/* ------------------------------------------------------------------ */

void test_dashboard_api_ntp_status_json(void)
{
    size_t tx = HttpRequest("GET /api/ntp HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"synced\":0"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"server\":\"129.6.15.28\""));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_ntp_sets_server(void)
{
    size_t tx = HttpRequest("GET /api/ntp?server=8.8.8.8 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"server\":\"8.8.8.8\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"serverSet\":true"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_ntp_rejects_bad_server(void)
{
    size_t tx = HttpRequest("GET /api/ntp?server=999.1.1.1 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"server\":\"129.6.15.28\""));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_ntp_sync_flag(void)
{
    size_t tx = HttpRequest("GET /api/ntp?sync=1 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"syncRequested\":true"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

/* ------------------------------------------------------------------ */
/* Settings + auth gate (#8/#9)                                        */
/* ------------------------------------------------------------------ */

void test_dashboard_api_settings_status_json(void)
{
    size_t tx = HttpRequest("GET /api/settings HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"node\":1"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"auth\":false"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"saved\":true"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_settings_sets_node(void)
{
    size_t tx = HttpRequest("GET /api/settings?node=7 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"node\":7"));
    TEST_ASSERT_EQUAL_UINT16(7, Modbus_NodeIdGet());
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_settings_rejects_bad_node(void)
{
    size_t tx = HttpRequest("GET /api/settings?node=300 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":false"));
    TEST_ASSERT_EQUAL_UINT16(1, Modbus_NodeIdGet());
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_auth_gate_blocks_api_when_enabled(void)
{
    /* Enable auth via the exempt settings route. */
    (void)HttpRequest("GET /api/settings?auth=1 HTTP/1.1\r\n\r\n");
    Mock_TcpTxReset();
    Mock_TcpSetConnected(true);   /* mock doesn't auto re-accept */

    /* Ungated request must now get a 401. */
    size_t tx = HttpRequest("GET /api/status HTTP/1.1\r\n\r\n");
    const char *raw = (const char *)Mock_TcpTxData();
    TEST_ASSERT_NOT_NULL(strstr(raw, "401 Unauthorized"));
    TEST_ASSERT_NOT_NULL(strstr(raw, "\"err\":\"auth\""));
    (void)tx;
}

void test_dashboard_auth_gate_allows_key_and_settings(void)
{
    (void)HttpRequest("GET /api/settings?auth=1 HTTP/1.1\r\n\r\n");
    Mock_TcpTxReset();
    Mock_TcpSetConnected(true);

    /* Correct key passes. */
    size_t tx = HttpRequest("GET /api/leds?key=pic32 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);
    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NULL(strstr((const char *)Mock_TcpTxData(), "401 Unauthorized"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"mode\""));

    /* Settings route stays reachable without a key (can disable auth). */
    Mock_TcpTxReset();
    Mock_TcpSetConnected(true);
    tx = HttpRequest("GET /api/settings HTTP/1.1\r\n\r\n");
    body = HttpBody(Mock_TcpTxData(), tx);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"auth\":true"));

    /* Disable again; API open. */
    Mock_TcpTxReset();
    Mock_TcpSetConnected(true);
    (void)HttpRequest("GET /api/settings?auth=0 HTTP/1.1\r\n\r\n");
    Mock_TcpTxReset();
    Mock_TcpSetConnected(true);
    tx = HttpRequest("GET /api/leds HTTP/1.1\r\n\r\n");
    body = HttpBody(Mock_TcpTxData(), tx);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"mode\""));
}

/* ------------------------------------------------------------------ */
/* Webhook endpoint (#10)                                              */
/* ------------------------------------------------------------------ */

void test_dashboard_api_webhook_status_json(void)
{
    size_t tx = HttpRequest("GET /api/webhook HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"state\":\"idle\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"sent\":0"));
    TEST_ASSERT_TRUE(JsonSane(body));
}

void test_dashboard_api_webhook_send_queues(void)
{
    size_t tx = HttpRequest(
        "GET /api/webhook?ip=192.168.1.10&port=8080&path=/hook HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"ok\":true"));
    /* State advanced past idle (connect/send/drain/done). */
    TEST_ASSERT_NOT_NULL(strstr(body, "\"state\":\"connect\""));
    TEST_ASSERT_TRUE(JsonSane(body));
}

