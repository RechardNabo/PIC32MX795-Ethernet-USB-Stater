#include "unity.h"
#include <string.h>

#include "tcp_console.h"
#include "console.h"
#include "test_harmony_mocks.h"

void setUp(void)
{
    Mock_Reset();
    Console_TestReset();
    TcpConsole_TestReset();
    TcpConsole_Initialize();
}

void tearDown(void) { }

/* Drive the state machine until the socket is open and greeted. */
static void ConnectClient(void)
{
    TcpConsole_Tasks();              /* opens listener */
    TcpConsole_Tasks();              /* sees connect, greets, drains  */
}

static bool TxContains(const char *needle)
{
    const uint8_t *tx = Mock_TcpTxData();
    uint16_t n = Mock_TcpTxLen();
    size_t nl = strlen(needle);
    uint16_t i;
    if (nl > n)
    {
        return false;
    }
    for (i = 0U; i + nl <= n; i++)
    {
        if (memcmp(&tx[i], needle, nl) == 0)
        {
            return true;
        }
    }
    return false;
}

/* ---------------- listener / lifecycle ---------------- */

void test_tcpconsole_listener_opens_on_2323(void)
{
    TcpConsole_Tasks();
    TEST_ASSERT_EQUAL(1, Mock_TcpServerOpenCalls());
    TEST_ASSERT_EQUAL_UINT16(2323, Mock_TcpLastPort());
}

void test_tcpconsole_connect_sends_banner(void)
{
    ConnectClient();
    TEST_ASSERT_TRUE(TcpConsole_IsConnected());
    TEST_ASSERT_TRUE(TxContains("PIC32MX795 console"));
    TEST_ASSERT_TRUE(TxContains("> "));
}

void test_tcpconsole_greeting_includes_mirror_tail(void)
{
    Console_Print("BOOT-MARKER-123");
    ConnectClient();
    TEST_ASSERT_TRUE(TxContains("BOOT-MARKER-123"));
}

void test_tcpconsole_output_streams_while_connected(void)
{
    ConnectClient();
    uint16_t before = Mock_TcpTxLen();
    Console_Println("LIVE-LINE");
    TcpConsole_Tasks();
    TEST_ASSERT_TRUE(TxContains("LIVE-LINE"));
    TEST_ASSERT_TRUE(Mock_TcpTxLen() > before);
}

void test_tcpconsole_output_dropped_before_connect(void)
{
    Console_Print("PRE-CONNECT-JUNK");
    TcpConsole_Tasks();              /* opens socket, flushes stale fifo */
    /* nothing may be transmitted before the greeting cycle runs */
    TEST_ASSERT_EQUAL_UINT16(0, Mock_TcpTxLen());
}

void test_tcpconsole_disconnect_resets_and_reconnects(void)
{
    ConnectClient();
    Mock_TcpSetConnected(false);
    TcpConsole_Tasks();
    TEST_ASSERT_FALSE(TcpConsole_IsConnected());
    TEST_ASSERT_FALSE(Console_IsConnected());

    /* reconnect: new greeting cycle */
    Mock_TcpSetConnected(true);
    TcpConsole_Tasks();
    TcpConsole_Tasks();
    TEST_ASSERT_TRUE(TcpConsole_IsConnected());
    TEST_ASSERT_TRUE(TxContains("PIC32MX795 console"));
}

/* ---------------- RX -> console input ---------------- */

void test_tcpconsole_rx_feeds_console_input(void)
{
    ConnectClient();
    Mock_TcpPushRx("help\n", 5);
    TcpConsole_Tasks();
    TEST_ASSERT_TRUE(Console_HasData());
    TEST_ASSERT_EQUAL('h', Console_GetChar());
    TEST_ASSERT_EQUAL('e', Console_GetChar());
    TEST_ASSERT_EQUAL('l', Console_GetChar());
    TEST_ASSERT_EQUAL('p', Console_GetChar());
    TEST_ASSERT_EQUAL('\n', Console_GetChar());
    TEST_ASSERT_EQUAL(-1, Console_GetChar());
}

void test_tcpconsole_rx_echoes_input(void)
{
    ConnectClient();
    uint16_t before = Mock_TcpTxLen();
    Mock_TcpPushRx("hi", 2);
    TcpConsole_Tasks();
    TEST_ASSERT_TRUE(Mock_TcpTxLen() > before);
    /* last two bytes of TX should be the echo */
    const uint8_t *tx = Mock_TcpTxData();
    TEST_ASSERT_EQUAL_UINT8('h', tx[before]);
    TEST_ASSERT_EQUAL_UINT8('i', tx[before + 1]);
}

void test_tcpconsole_crlf_normalized(void)
{
    ConnectClient();
    Mock_TcpPushRx("a\rb\r\nc", 6);
    TcpConsole_Tasks();
    char buf[8];
    uint32_t n = Console_Read(buf, sizeof(buf));
    TEST_ASSERT_EQUAL(4, n);
    TEST_ASSERT_EQUAL_MEMORY("ab\nc", buf, 4);
}

void test_tcpconsole_telnet_iac_swallowed(void)
{
    ConnectClient();
    /* IAC WILL ECHO (FF FB 01) + IAC DO SGA (FF FD 03) + real byte 'x' */
    const uint8_t seq[] = {0xFF, 0xFB, 0x01, 0xFF, 0xFD, 0x03, 'x'};
    Mock_TcpPushRx(seq, sizeof(seq));
    TcpConsole_Tasks();
    TEST_ASSERT_TRUE(Console_HasData());
    TEST_ASSERT_EQUAL('x', Console_GetChar());
    TEST_ASSERT_EQUAL(-1, Console_GetChar());
}

void test_tcpconsole_partial_rx_chunks(void)
{
    ConnectClient();
    /* push more than the 64-byte RX chunk in one go; the console input
       ring is also 64 bytes, so drain it between task passes. */
    char payload[100];
    char got[100];
    uint16_t i;
    uint32_t n = 0;
    for (i = 0; i < sizeof(payload); i++)
    {
        payload[i] = (char)('A' + (i % 26));
    }
    Mock_TcpPushRx(payload, sizeof(payload));
    TcpConsole_Tasks();   /* first 64-byte chunk -> console ring */
    n += (uint32_t)Console_Read(&got[n], (uint32_t)(sizeof(got) - n));
    TcpConsole_Tasks();   /* remaining 36 bytes */
    while (Console_HasData())
    {
        int32_t c = Console_GetChar();
        if (c < 0) break;
        got[n++] = (char)c;
    }
    TEST_ASSERT_EQUAL_UINT32(sizeof(payload), n);
    TEST_ASSERT_EQUAL_MEMORY(payload, got, sizeof(payload));
}

void test_tcpconsole_input_ring_overflow_drops(void)
{
    ConnectClient();
    char payload[80];   /* > 64-byte console input ring */
    memset(payload, 'Q', sizeof(payload));
    Mock_TcpPushRx(payload, sizeof(payload));
    TcpConsole_Tasks();
    TcpConsole_Tasks();
    uint32_t n = 0;
    while (Console_GetChar() >= 0)
    {
        n++;
    }
    TEST_ASSERT_EQUAL_UINT32(64, n);   /* ring capacity, rest dropped */
}

void test_tcpconsole_tx_fifo_overflow_does_not_crash(void)
{
    ConnectClient();
    Mock_TcpSetTxRoom(0);               /* TCP window closed */
    char big[600];
    memset(big, 'Z', sizeof(big));
    Console_Print(big);                 /* fills 512 fifo, drops rest */
    TcpConsole_Tasks();                 /* drain attempt: no room */
    Mock_TcpSetTxRoom(0xFFFFFFFFUL);
    TcpConsole_Tasks();                 /* drains fifo */
    TEST_ASSERT_TRUE(Mock_TcpTxLen() > 0);
}
