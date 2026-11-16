#include "unity.h"
#include <string.h>

#include "modbus.h"
#include "settings.h"
#include "nvm_flash.h"
#include "can.h"
#include "usb_storage.h"
#include "test_harmony_mocks.h"

/* Build an MBAP+PDU request frame; returns total frame length. */
static size_t MbReq(uint8_t *buf, uint16_t txid, uint8_t unit,
                    const uint8_t *pdu, size_t pduLen)
{
    buf[0] = (uint8_t)(txid >> 8);
    buf[1] = (uint8_t)(txid & 0xFFU);
    buf[2] = 0U; buf[3] = 0U;                  /* protocol 0 */
    buf[4] = (uint8_t)((pduLen + 1U) >> 8);
    buf[5] = (uint8_t)((pduLen + 1U) & 0xFFU);
    buf[6] = unit;
    memcpy(&buf[7], pdu, pduLen);
    return 7U + pduLen;
}

static uint16_t Rd16(const uint8_t *p)
{ return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]); }

void setUp(void)
{
    Mock_Reset();
    USBStorage_TestReset();
    CAN_TestReset();
    Modbus_TestReset();
    SETTINGS_TestReset();   /* persisted node id would leak into Init */
    Modbus_Init();
}

void tearDown(void) { }

/* ---------------- register map ---------------- */

void test_modbus_reg0_magic(void)
{
    bool ok = false;
    TEST_ASSERT_EQUAL_HEX16(0x4D42, Modbus_ReadRegister(0, &ok));
    TEST_ASSERT_TRUE(ok);
}

void test_modbus_reg1_3_version_digits(void)
{
    bool ok = false;
    /* FW_VERSION is "1.4.0-can" in this build. */
    TEST_ASSERT_EQUAL(1, Modbus_ReadRegister(1, &ok));
    TEST_ASSERT_EQUAL(4, Modbus_ReadRegister(2, &ok));
    TEST_ASSERT_EQUAL(0, Modbus_ReadRegister(3, &ok));
}

void test_modbus_reg6_8_ip_octets(void)
{
    bool ok = false;
    TEST_ASSERT_EQUAL(192, Modbus_ReadRegister(6, &ok));
    TEST_ASSERT_EQUAL(168, Modbus_ReadRegister(7, &ok));
    TEST_ASSERT_EQUAL(1,   Modbus_ReadRegister(8, &ok));
}

void test_modbus_reg9_ip_last_octet(void)
{
    bool ok = false;
    /* reg 9 is reserved-adjacent: IP occupies 6,7,8 only per map;
       reg 9 reads as reserved 0. */
    TEST_ASSERT_EQUAL(0, Modbus_ReadRegister(9, &ok));
    TEST_ASSERT_TRUE(ok);
}

void test_modbus_reg10_nodeid_default_and_write(void)
{
    bool ok = false;
    TEST_ASSERT_EQUAL(1, Modbus_ReadRegister(10, &ok));
    TEST_ASSERT_EQUAL(0, Modbus_WriteRegister(10, 42));
    TEST_ASSERT_EQUAL(42, Modbus_ReadRegister(10, &ok));
    TEST_ASSERT_EQUAL(42, Modbus_NodeIdGet());
}

void test_modbus_write_rejects_bad_nodeid(void)
{
    TEST_ASSERT_EQUAL(3, Modbus_WriteRegister(10, 0));
    TEST_ASSERT_EQUAL(3, Modbus_WriteRegister(10, 251));
    TEST_ASSERT_EQUAL(1, Modbus_ReadRegister(10, &(bool){0}));
}

void test_modbus_write_rejects_ro_register(void)
{
    TEST_ASSERT_EQUAL(2, Modbus_WriteRegister(0, 1));
    TEST_ASSERT_EQUAL(2, Modbus_WriteRegister(40, 99));
}

void test_modbus_read_reserved_returns_zero(void)
{
    bool ok = false;
    TEST_ASSERT_EQUAL(0, Modbus_ReadRegister(100, &ok));
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL(0, Modbus_ReadRegister(249, &ok));
    TEST_ASSERT_TRUE(ok);
}

void test_modbus_read_above_max_faults(void)
{
    bool ok = true;
    (void)Modbus_ReadRegister(250, &ok);
    TEST_ASSERT_FALSE(ok);
    ok = true;
    (void)Modbus_ReadRegister(0xFFFF, &ok);
    TEST_ASSERT_FALSE(ok);
}

/* ---------------- FC03/FC04 read ---------------- */

void test_modbus_fc3_read_magic_version_ip(void)
{
    uint8_t req[32], resp[300];
    /* FC03 read addr 0 qty 9 -> magic, ver x3, uptime x2, ip x3 = 9 regs */
    uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x09};
    size_t n = MbReq(req, 0x1234, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(27, r);                       /* 9 + 2*9 */
    /* MBAP echo */
    TEST_ASSERT_EQUAL_HEX8(0x12, resp[0]);
    TEST_ASSERT_EQUAL_HEX8(0x34, resp[1]);
    TEST_ASSERT_EQUAL_HEX8(0x00, resp[2]);
    TEST_ASSERT_EQUAL_HEX8(0x00, resp[3]);
    TEST_ASSERT_EQUAL_HEX8(0x00, resp[4]);
    TEST_ASSERT_EQUAL_HEX8(0x15, resp[5]);          /* len = 1+1+1+18 = 21 */
    TEST_ASSERT_EQUAL_HEX8(1, resp[6]);             /* unit echo */
    TEST_ASSERT_EQUAL_HEX8(0x03, resp[7]);          /* fc echo */
    TEST_ASSERT_EQUAL_HEX8(18, resp[8]);            /* byte count */
    TEST_ASSERT_EQUAL_HEX16(0x4D42, Rd16(&resp[9]));/* magic */
    TEST_ASSERT_EQUAL_HEX16(1, Rd16(&resp[11]));    /* fw major */
    TEST_ASSERT_EQUAL_HEX16(4, Rd16(&resp[13]));    /* fw minor */
    TEST_ASSERT_EQUAL_HEX16(0, Rd16(&resp[15]));    /* fw patch */
    TEST_ASSERT_EQUAL_HEX16(192, Rd16(&resp[21]));  /* ip .0 (reg 6) */
    TEST_ASSERT_EQUAL_HEX16(168, Rd16(&resp[23]));  /* ip .1 (reg 7) */
    TEST_ASSERT_EQUAL_HEX16(1,   Rd16(&resp[25]));  /* ip .2 (reg 8) */
}

void test_modbus_fc4_input_registers_alias(void)
{
    uint8_t req[32], resp[300];
    uint8_t pdu[] = {0x04, 0x00, 0x0A, 0x00, 0x01};  /* read input reg 10 qty1 */
    size_t n = MbReq(req, 1, 0, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(11, r);
    TEST_ASSERT_EQUAL_HEX8(0x04, resp[7]);
    TEST_ASSERT_EQUAL_HEX8(2, resp[8]);
    TEST_ASSERT_EQUAL_HEX16(1, Rd16(&resp[9]));     /* node id default */
}

void test_modbus_fc3_zero_quantity_exception(void)
{
    uint8_t req[32], resp[300];
    uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x00};
    size_t n = MbReq(req, 7, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(9, r);
    TEST_ASSERT_EQUAL_HEX8(0x83, resp[7]);
    TEST_ASSERT_EQUAL_HEX8(0x02, resp[8]);          /* illegal address */
}

void test_modbus_fc3_qty_over_125_exception(void)
{
    uint8_t req[32], resp[300];
    uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x7E};  /* qty 126 */
    size_t n = MbReq(req, 8, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(9, r);
    TEST_ASSERT_EQUAL_HEX8(0x02, resp[8]);
}

void test_modbus_fc3_range_past_map_faults(void)
{
    uint8_t req[32], resp[300];
    uint8_t pdu[] = {0x03, 0x00, 0xF9, 0x00, 0x02};  /* addr 249 qty 2 -> past end */
    size_t n = MbReq(req, 9, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(9, r);
    TEST_ASSERT_EQUAL_HEX8(0x02, resp[8]);
}

void test_modbus_unknown_function_exception(void)
{
    uint8_t req[32], resp[300];
    uint8_t pdu[] = {0x2B, 0x00, 0x00};
    size_t n = MbReq(req, 10, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(9, r);
    TEST_ASSERT_EQUAL_HEX8(0xAB, resp[7]);
    TEST_ASSERT_EQUAL_HEX8(0x01, resp[8]);          /* illegal function */
}

void test_modbus_nonzero_protocol_id_dropped(void)
{
    uint8_t req[32], resp[300];
    uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    size_t n = MbReq(req, 11, 1, pdu, sizeof(pdu));
    req[2] = 0x00; req[3] = 0x01;                   /* proto != 0 */
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));
    TEST_ASSERT_EQUAL(0, r);
}

/* ---------------- FC06 write single ---------------- */

void test_modbus_fc6_write_nodeid_ok(void)
{
    uint8_t req[32], resp[300];
    /* FC06 write addr 10 value 7 */
    uint8_t pdu[] = {0x06, 0x00, 0x0A, 0x00, 0x07};
    size_t n = MbReq(req, 0x2222, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(12, r);
    TEST_ASSERT_EQUAL_HEX8(0x06, resp[7]);
    TEST_ASSERT_EQUAL_HEX16(10, Rd16(&resp[8]));
    TEST_ASSERT_EQUAL_HEX16(7, Rd16(&resp[10]));
    bool ok = false;
    TEST_ASSERT_EQUAL(7, Modbus_ReadRegister(10, &ok));
}

void test_modbus_fc6_readonly_register_exception(void)
{
    uint8_t req[32], resp[300];
    uint8_t pdu[] = {0x06, 0x00, 0x00, 0x00, 0x01};  /* write reg 0 */
    size_t n = MbReq(req, 12, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(9, r);
    TEST_ASSERT_EQUAL_HEX8(0x86, resp[7]);
    TEST_ASSERT_EQUAL_HEX8(0x02, resp[8]);          /* illegal address */
}

void test_modbus_fc6_bad_value_exception(void)
{
    uint8_t req[32], resp[300];
    uint8_t pdu[] = {0x06, 0x00, 0x0A, 0x00, 0x00};  /* node id 0 */
    size_t n = MbReq(req, 13, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(9, r);
    TEST_ASSERT_EQUAL_HEX8(0x03, resp[8]);          /* illegal value */
}

/* ---------------- FC16 write multiple ---------------- */

void test_modbus_fc16_write_nodeid_ok(void)
{
    uint8_t req[40], resp[300];
    /* FC16 addr 10 qty 1 bytecount 2 value 9 */
    uint8_t pdu[] = {0x10, 0x00, 0x0A, 0x00, 0x01, 0x02, 0x00, 0x09};
    size_t n = MbReq(req, 0x3333, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(12, r);
    TEST_ASSERT_EQUAL_HEX8(0x10, resp[7]);
    TEST_ASSERT_EQUAL_HEX16(10, Rd16(&resp[8]));
    TEST_ASSERT_EQUAL_HEX16(1, Rd16(&resp[10]));
    bool ok = false;
    TEST_ASSERT_EQUAL(9, Modbus_ReadRegister(10, &ok));
}

void test_modbus_fc16_bad_bytecount_exception(void)
{
    uint8_t req[40], resp[300];
    uint8_t pdu[] = {0x10, 0x00, 0x0A, 0x00, 0x01, 0x04, 0x00, 0x09, 0x00, 0x01};
    size_t n = MbReq(req, 14, 1, pdu, sizeof(pdu));
    size_t r = Modbus_ProcessFrame(req, n, resp, sizeof(resp));

    TEST_ASSERT_EQUAL(9, r);
    TEST_ASSERT_EQUAL_HEX8(0x02, resp[8]);
}

/* ---------------- socket-level pump ---------------- */

void test_modbus_tasks_listens_on_502(void)
{
    Modbus_Tasks();
    TEST_ASSERT_EQUAL(1, Mock_TcpServerOpenCalls());
    TEST_ASSERT_EQUAL(502, Mock_TcpLastPort());
}

void test_modbus_fc3_over_socket(void)
{
    uint8_t req[32];
    uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    size_t n = MbReq(req, 0xABCD, 1, pdu, sizeof(pdu));

    Modbus_Tasks();                                   /* opens listener */
    Mock_TcpPushRx(req, (uint16_t)n);
    Modbus_Tasks();                                   /* pumps frame */

    TEST_ASSERT_TRUE(Mock_TcpTxLen() >= 11U);
    const uint8_t *tx = Mock_TcpTxData();
    TEST_ASSERT_EQUAL_HEX8(0xAB, tx[0]);
    TEST_ASSERT_EQUAL_HEX8(0xCD, tx[1]);
    TEST_ASSERT_EQUAL_HEX8(0x4D, tx[9]);              /* magic hi */
    TEST_ASSERT_EQUAL_HEX8(0x42, tx[10]);             /* magic lo */
}

void test_modbus_short_frame_waits_for_more(void)
{
    uint8_t partial[] = {0x00, 0x01, 0x00, 0x00, 0x00, 0x06, 0x01, 0x03};
    Modbus_Tasks();
    Mock_TcpPushRx(partial, sizeof(partial));
    Modbus_Tasks();
    TEST_ASSERT_EQUAL(0, Mock_TcpTxLen());            /* incomplete -> nothing */
}
