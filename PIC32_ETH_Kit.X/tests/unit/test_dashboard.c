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
#include "test_harmony_mocks.h"

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

void setUp(void)
{
    Mock_Reset();
    Mock_TcpReset();
    USBStorage_TestReset();   /* usb_storage statics persist across tests */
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
    TEST_ASSERT_NOT_NULL(strstr(body, "</html>"));
    TEST_ASSERT_NOT_NULL(strstr(body, "usbStorage"));   /* USB Host tab */
    TEST_ASSERT_GREATER_THAN(5000U, tx);
}

void test_dashboard_unknown_route_serves_shell(void)
{
    size_t tx = HttpRequest("GET /no/such/page HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);
    TEST_ASSERT_NOT_NULL(strstr(body, "</html>"));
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
    Mock_ConsoleSetMirror(mirror, sizeof(mirror) - 1U);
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

void test_dashboard_api_usbdebug_returns_probe_json(void)
{
    MountUsbDrive();
    Mock_MediaSetGeometry(512U, 15633408U, true);
    Mock_DiskSetSectorCount(15633408U);

    size_t tx = HttpRequest("GET /api/usbdebug?stage=0 HTTP/1.1\r\n\r\n");
    const char *body = HttpBody(Mock_TcpTxData(), tx);

    TEST_ASSERT_NOT_NULL(strstr(body, "\"stage\":0"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"capacityKB\":7816704"));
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
