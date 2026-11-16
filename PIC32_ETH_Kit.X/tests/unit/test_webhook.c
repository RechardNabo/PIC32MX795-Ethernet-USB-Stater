#include "unity.h"
#include <string.h>

#include "webhook.h"
#include "test_harmony_mocks.h"

void setUp(void)
{
    Mock_Reset();
    Webhook_TestReset();
}

void tearDown(void) { }

static void AdvanceTo(uint32_t ms)
{
    g_mockMain.uptimeMs = ms;
}

void test_webhook_rejects_bad_ip(void)
{
    TEST_ASSERT_FALSE(Webhook_Send("999.1.1.1", 80, "/", NULL));
    TEST_ASSERT_FALSE(Webhook_Send("1.2.3", 80, "/", NULL));
    TEST_ASSERT_FALSE(Webhook_Send("", 80, "/", NULL));
    TEST_ASSERT_EQUAL_INT(0, Mock_TcpClientOpenCalls());
    TEST_ASSERT_EQUAL_INT(-4, Webhook_GetResult());
    TEST_ASSERT_EQUAL_UINT32(3, Webhook_GetFailCount());
}

void test_webhook_rejects_bad_path(void)
{
    TEST_ASSERT_FALSE(Webhook_Send("192.168.1.10", 80, "nolead", NULL));
    TEST_ASSERT_FALSE(Webhook_Send("192.168.1.10", 80, "/has space", NULL));
    TEST_ASSERT_EQUAL_INT(0, Mock_TcpClientOpenCalls());
}

void test_webhook_rejects_zero_port(void)
{
    TEST_ASSERT_FALSE(Webhook_Send("192.168.1.10", 0, "/", NULL));
    TEST_ASSERT_EQUAL_INT(0, Mock_TcpClientOpenCalls());
}

void test_webhook_send_streams_request_and_completes(void)
{
    TEST_ASSERT_TRUE(Webhook_Send("192.168.1.10", 8080, "/hook",
                                  "{\"a\":1}"));
    TEST_ASSERT_EQUAL_INT(1, Mock_TcpClientOpenCalls());
    TEST_ASSERT_EQUAL(WHK_CONNECT, Webhook_GetState());

    Webhook_Tasks();                 /* connect -> send */
    Webhook_Tasks();                 /* write request bytes */
    const char *tx = (const char *)Mock_TcpTxData();
    TEST_ASSERT_NOT_NULL(strstr(tx, "POST /hook HTTP/1.0"));
    TEST_ASSERT_NOT_NULL(strstr(tx, "Content-Length: 7"));
    TEST_ASSERT_NOT_NULL(strstr(tx, "{\"a\":1}"));

    /* Peer closes -> drain completes. */
    Mock_TcpSetConnected(false);
    Webhook_Tasks();
    TEST_ASSERT_EQUAL(WHK_DONE, Webhook_GetState());
    TEST_ASSERT_EQUAL_INT(1, Webhook_GetResult());
    TEST_ASSERT_EQUAL_UINT32(1, Webhook_GetSentCount());
}

void test_webhook_busy_rejects_second_send(void)
{
    TEST_ASSERT_TRUE(Webhook_Send("192.168.1.10", 80, "/", NULL));
    TEST_ASSERT_FALSE(Webhook_Send("192.168.1.11", 80, "/", NULL));
    TEST_ASSERT_EQUAL_INT(1, Mock_TcpClientOpenCalls());
}

void test_webhook_connect_failure_latches_error(void)
{
    TEST_ASSERT_TRUE(Webhook_Send("192.168.1.10", 80, "/", NULL));
    Mock_TcpSetConnected(false);     /* peer never connects */
    Mock_TcpClientSetConnectFail(true);
    Webhook_Tasks();
    TEST_ASSERT_EQUAL(WHK_DONE, Webhook_GetState());
    TEST_ASSERT_EQUAL_INT(-1, Webhook_GetResult());
    TEST_ASSERT_EQUAL_UINT32(1, Webhook_GetFailCount());
}

void test_webhook_times_out_when_peer_stalls(void)
{
    TEST_ASSERT_TRUE(Webhook_Send("192.168.1.10", 80, "/", NULL));
    Webhook_Tasks();                 /* -> SEND -> DRAIN (peer stays up) */
    Webhook_Tasks();
    AdvanceTo(7000);                 /* > 5 s deadline */
    Webhook_Tasks();
    TEST_ASSERT_EQUAL(WHK_DONE, Webhook_GetState());
    TEST_ASSERT_EQUAL_INT(-3, Webhook_GetResult());
}

void test_webhook_clientopen_failure_latches_error(void)
{
    Mock_TcpClientSetOpenFail(true);
    TEST_ASSERT_FALSE(Webhook_Send("192.168.1.10", 80, "/", NULL));
    TEST_ASSERT_EQUAL_INT(-1, Webhook_GetResult());
    TEST_ASSERT_EQUAL(WHK_DONE, Webhook_GetState());
}
