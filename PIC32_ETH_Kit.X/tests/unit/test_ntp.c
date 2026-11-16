#include "unity.h"
#include <string.h>

#include "ntp.h"
#include "settings.h"
#include "nvm_flash.h"
#include "test_harmony_mocks.h"

void setUp(void)
{
    Mock_Reset();
    NTP_TestReset();
}

void tearDown(void) { }

static void AdvanceTo(uint32_t ms)
{
    g_mockMain.uptimeMs = ms;
}

/* Build a minimal valid SNTP server reply; secs = unix + 2208988800. */
static void MakeReply(uint8_t *pkt, uint32_t unixSecs)
{
    uint32_t ntp = unixSecs + 2208988800UL;
    memset(pkt, 0, 48);
    pkt[0] = 0x24;              /* LI=0, VN=4, Mode=4 (server) */
    pkt[1] = 2;                 /* stratum */
    pkt[40] = (uint8_t)(ntp >> 24);
    pkt[41] = (uint8_t)(ntp >> 16);
    pkt[42] = (uint8_t)(ntp >> 8);
    pkt[43] = (uint8_t)(ntp);
}

/* ---------------- init / config ---------------- */

void test_ntp_init_not_synced_default_server(void)
{
    char srv[20];
    NTP_GetServer(srv, sizeof(srv));
    TEST_ASSERT_FALSE(NTP_IsSynced());
    TEST_ASSERT_EQUAL_STRING("129.6.15.28", srv);
    TEST_ASSERT_EQUAL_UINT32(0, NTP_PollCount());
}

void test_ntp_setserver_valid(void)
{
    TEST_ASSERT_TRUE(NTP_SetServer("8.8.8.8"));
    char srv[20];
    NTP_GetServer(srv, sizeof(srv));
    TEST_ASSERT_EQUAL_STRING("8.8.8.8", srv);
}

void test_ntp_setserver_rejects_bad(void)
{
    TEST_ASSERT_FALSE(NTP_SetServer("999.1.1.1"));
    TEST_ASSERT_FALSE(NTP_SetServer("1.2.3"));
    TEST_ASSERT_FALSE(NTP_SetServer("1.2.3.4.5"));
    TEST_ASSERT_FALSE(NTP_SetServer("a.b.c.d"));
    TEST_ASSERT_FALSE(NTP_SetServer(""));
    TEST_ASSERT_FALSE(NTP_SetServer(NULL));
    /* server unchanged after failures */
    char srv[20];
    NTP_GetServer(srv, sizeof(srv));
    TEST_ASSERT_EQUAL_STRING("129.6.15.28", srv);
}

/* ---------------- polling FSM ---------------- */

void test_ntp_waits_for_first_delay(void)
{
    AdvanceTo(5000);            /* < 10 s first delay */
    NTP_Tasks();
    TEST_ASSERT_EQUAL(0, Mock_UdpOpenCalls());
}

void test_ntp_waits_for_link(void)
{
    AdvanceTo(20000);
    Mock_EthernetSetLink(false);
    NTP_Tasks();
    TEST_ASSERT_EQUAL(0, Mock_UdpOpenCalls());
}

void test_ntp_sends_request_after_delay(void)
{
    AdvanceTo(20000);
    NTP_Tasks();
    TEST_ASSERT_EQUAL(1, Mock_UdpOpenCalls());
    TEST_ASSERT_EQUAL_UINT16(123, Mock_UdpLastRemotePort());
    uint8_t ip[4];
    Mock_UdpLastRemoteIp(ip);
    TEST_ASSERT_EQUAL_UINT8(129, ip[0]);
    TEST_ASSERT_EQUAL_UINT8(6,  ip[1]);
    TEST_ASSERT_EQUAL_UINT8(15, ip[2]);
    TEST_ASSERT_EQUAL_UINT8(28, ip[3]);
    /* 48-byte request, byte0 = 0x1B (VN=3, Mode=3) */
    TEST_ASSERT_EQUAL_UINT16(48, Mock_UdpTxLen());
    TEST_ASSERT_EQUAL_HEX8(0x1B, Mock_UdpTxData()[0]);
    TEST_ASSERT_EQUAL_UINT32(1, NTP_PollCount());
}

void test_ntp_syncs_on_valid_reply(void)
{
    uint8_t reply[48];
    AdvanceTo(20000);
    NTP_Tasks();
    MakeReply(reply, 1700000000UL);
    Mock_UdpPushRx(reply, sizeof(reply));
    NTP_Tasks();
    TEST_ASSERT_TRUE(NTP_IsSynced());
    TEST_ASSERT_EQUAL_UINT32(1700000000UL, NTP_GetUnixTime());
    TEST_ASSERT_EQUAL_UINT32(1, NTP_RxCount());
    TEST_ASSERT_EQUAL(1, Mock_UdpCloseCalls());
}

void test_ntp_rejects_bad_mode_reply(void)
{
    uint8_t reply[48];
    AdvanceTo(20000);
    NTP_Tasks();
    MakeReply(reply, 1700000000UL);
    reply[0] = 0x03;            /* Mode=3 (client) — not a server reply */
    Mock_UdpPushRx(reply, sizeof(reply));
    NTP_Tasks();
    TEST_ASSERT_FALSE(NTP_IsSynced());
    TEST_ASSERT_EQUAL_UINT32(1, NTP_ErrCount());
}

void test_ntp_rejects_stratum_zero(void)
{
    uint8_t reply[48];
    AdvanceTo(20000);
    NTP_Tasks();
    MakeReply(reply, 1700000000UL);
    reply[1] = 0;               /* stratum 0 = unspecified */
    Mock_UdpPushRx(reply, sizeof(reply));
    NTP_Tasks();
    TEST_ASSERT_FALSE(NTP_IsSynced());
    TEST_ASSERT_EQUAL_UINT32(1, NTP_ErrCount());
}

void test_ntp_rejects_short_reply(void)
{
    uint8_t reply[20];
    memset(reply, 0, sizeof(reply));
    AdvanceTo(20000);
    NTP_Tasks();
    Mock_UdpPushRx(reply, sizeof(reply));
    NTP_Tasks();
    TEST_ASSERT_FALSE(NTP_IsSynced());
    TEST_ASSERT_EQUAL_UINT32(1, NTP_ErrCount());
}

void test_ntp_times_out_without_reply(void)
{
    AdvanceTo(20000);
    NTP_Tasks();               /* sends request */
    AdvanceTo(20000 + 6000);   /* > 5 s RX timeout */
    NTP_Tasks();
    TEST_ASSERT_FALSE(NTP_IsSynced());
    TEST_ASSERT_EQUAL_UINT32(1, NTP_ErrCount());
    TEST_ASSERT_EQUAL(1, Mock_UdpCloseCalls());
    /* retry scheduled 60 s later — not immediate */
    NTP_Tasks();
    TEST_ASSERT_EQUAL(1, Mock_UdpOpenCalls());
    AdvanceTo(20000 + 6000 + 61000);
    NTP_Tasks();
    TEST_ASSERT_EQUAL(2, Mock_UdpOpenCalls());
}

void test_ntp_requestsync_forces_poll(void)
{
    AdvanceTo(5000);            /* before first delay */
    NTP_RequestSync();
    NTP_Tasks();
    TEST_ASSERT_EQUAL(1, Mock_UdpOpenCalls());
}

void test_ntp_next_sync_after_success_is_hourly(void)
{
    uint8_t reply[48];
    AdvanceTo(20000);
    NTP_Tasks();
    MakeReply(reply, 1700000000UL);
    Mock_UdpPushRx(reply, sizeof(reply));
    NTP_Tasks();
    /* ~1 h until next poll */
    TEST_ASSERT_TRUE(NTP_SecsToNextSync() > 3500U);
    AdvanceTo(20000 + 3600000U + 100U);
    NTP_Tasks();
    TEST_ASSERT_EQUAL(2, Mock_UdpOpenCalls());
}
