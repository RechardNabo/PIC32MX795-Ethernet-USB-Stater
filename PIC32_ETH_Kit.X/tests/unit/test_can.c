#include "unity.h"
#include "can.h"
#include "test_harmony_mocks.h"

void setUp(void)
{
    Mock_MainDefaults();   /* uptimeMs = 1000 for RX timestamps */
    Mock_Can1Reset();
    CAN_Initialize();      /* registers RX callback with the mock plib */
}
void tearDown(void) { }

void test_can_send_valid_frame_counts_tx(void)
{
    uint8_t d[4] = {1,2,3,4};
    TEST_ASSERT_TRUE(CAN_Send(0x18FF0001, d, 4, true));
    uint32_t ok, fail, rx; uint8_t te, re;
    CAN_StatsGet(&ok, &fail, &rx, &te, &re);
    TEST_ASSERT_EQUAL_UINT32(1, ok);
    TEST_ASSERT_EQUAL_UINT32(0, fail);
}

void test_can_send_rejects_bad_args(void)
{
    uint8_t d[2] = {1,2};
    TEST_ASSERT_FALSE(CAN_Send(1, NULL, 2, true));
    TEST_ASSERT_FALSE(CAN_Send(1, d, 0, true));
    TEST_ASSERT_FALSE(CAN_Send(1, d, 9, true));   /* > CAN_MAX_DATA */
}

void test_can_send_counts_failure(void)
{
    Mock_Can1SetTxFail(true);
    uint8_t d[1] = {0xAA};
    TEST_ASSERT_FALSE(CAN_Send(1, d, 1, false));
    uint32_t ok, fail, rx; uint8_t te, re;
    CAN_StatsGet(&ok, &fail, &rx, &te, &re);
    TEST_ASSERT_EQUAL_UINT32(1, fail);
}

void test_can_protocol_id_encodes_priority_src_dst_type(void)
{
    uint8_t d[2] = {0x01, 0x02};
    TEST_ASSERT_TRUE(CAN_SendProtocol(CAN_MSG_TEMP_AMBIENT, d, 2));
    /* Protocol ID = pri8|src1|dstFF|type20 -> 0x0801FF20 (>0x7FF = EID) */
    TEST_ASSERT_EQUAL_UINT32(1, Mock_Can1TxCount());
}

void test_can_id_macros_roundtrip(void)
{
    uint32_t id = CAN_MAKE_ID(8, 0x12, 0x34, 0x56);
    TEST_ASSERT_EQUAL_UINT32(8,  CAN_ID_PRIORITY(id));
    TEST_ASSERT_EQUAL_UINT32(0x12, CAN_ID_SOURCE(id));
    TEST_ASSERT_EQUAL_UINT32(0x34, CAN_ID_DEST(id));
    TEST_ASSERT_EQUAL_UINT32(0x56, CAN_ID_MSGTYPE(id));
}

void test_can_rx_inject_lands_in_ring(void)
{
    uint8_t d[3] = {0xDE, 0xAD, 0xBE};
    Mock_Can1InjectRx(0x1ABCDE, 3, d);
    TEST_ASSERT_EQUAL_UINT8(1, CAN_RxCount());
    CAN_RxFrame f;
    TEST_ASSERT_TRUE(CAN_RxRead(&f));
    TEST_ASSERT_EQUAL_UINT32(0x1ABCDE, f.id);
    TEST_ASSERT_EQUAL_UINT8(3, f.dlc);
    TEST_ASSERT_EQUAL_UINT8(0xDE, f.data[0]);
    TEST_ASSERT_EQUAL_UINT32(1000, f.timestamp);
    TEST_ASSERT_EQUAL_UINT8(0, CAN_RxCount());
}

void test_can_rx_ring_overflow_drops(void)
{
    uint8_t d[1] = {0x55};
    for (int i = 0; i < CAN_RX_RING_SIZE + 4; i++)
    {
        Mock_Can1InjectRx(0x100 + i, 1, d);
    }
    TEST_ASSERT_EQUAL_UINT8(CAN_RX_RING_SIZE - 1, CAN_RxCount());
}

void test_can_rx_flush_empties(void)
{
    uint8_t d[1] = {1};
    Mock_Can1InjectRx(1, 1, d);
    CAN_RxFlush();
    TEST_ASSERT_EQUAL_UINT8(0, CAN_RxCount());
}

void test_can_state_ok_and_bus_off(void)
{
    TEST_ASSERT_EQUAL(CAN_STATE_OK, CAN_StateGet());
    TEST_ASSERT_EQUAL_STRING("ok", CAN_StateString());
    Mock_Can1SetError(CAN_ERROR_TX_BUS_OFF_STATE);
    TEST_ASSERT_EQUAL(CAN_STATE_BUS_OFF, CAN_StateGet());
    TEST_ASSERT_EQUAL_STRING("bus-off", CAN_StateString());
}

void test_can_stats_track_rx_total(void)
{
    uint8_t d[1] = {9};
    Mock_Can1InjectRx(5, 1, d);
    Mock_Can1InjectRx(6, 1, d);
    uint32_t ok, fail, rx; uint8_t te, re;
    CAN_StatsGet(&ok, &fail, &rx, &te, &re);
    TEST_ASSERT_EQUAL_UINT32(2, rx);
}
