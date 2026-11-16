#include "unity.h"
#include "settings.h"
#include "nvm_flash.h"

void setUp(void)
{
    NVM_TestHostReset();
    SETTINGS_TestReset();
}

void tearDown(void)
{
}

void test_settings_blank_flash_load_fails_defaults(void)
{
    TEST_ASSERT_FALSE(SETTINGS_Load());
    TEST_ASSERT_EQUAL_UINT16(0, SETTINGS_NodeIdGet());
    TEST_ASSERT_FALSE(SETTINGS_AuthEnabledGet());
    TEST_ASSERT_FALSE(SETTINGS_NtpServerGet(NULL));
}

void test_settings_save_load_roundtrip(void)
{
    uint8_t ip[4] = { 10, 0, 0, 1 };
    uint8_t got[4];

    TEST_ASSERT_TRUE(SETTINGS_NodeIdSet(42));
    SETTINGS_AuthEnabledSet(true);
    SETTINGS_NtpServerSet(ip);
    TEST_ASSERT_TRUE(SETTINGS_Save());

    SETTINGS_TestReset();
    TEST_ASSERT_TRUE(SETTINGS_Load());
    TEST_ASSERT_EQUAL_UINT16(42, SETTINGS_NodeIdGet());
    TEST_ASSERT_TRUE(SETTINGS_AuthEnabledGet());
    TEST_ASSERT_TRUE(SETTINGS_NtpServerGet(got));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ip, got, 4);
}

void test_settings_corrupt_record_rejected(void)
{
    uint8_t ip[4] = { 1, 2, 3, 4 };
    (void)SETTINGS_NodeIdSet(9);
    SETTINGS_NtpServerSet(ip);
    TEST_ASSERT_TRUE(SETTINGS_Save());

    /* Flip a payload byte -> CRC mismatch. */
    uint8_t *rec = NVM_TestHostPtr(0x9D07E000UL);
    TEST_ASSERT_NOT_NULL(rec);
    rec[20] ^= 0x55U;

    SETTINGS_TestReset();
    TEST_ASSERT_FALSE(SETTINGS_Load());
    TEST_ASSERT_EQUAL_UINT16(0, SETTINGS_NodeIdGet());
    TEST_ASSERT_FALSE(SETTINGS_AuthEnabledGet());
}

void test_settings_bad_magic_rejected(void)
{
    uint8_t *rec = NVM_TestHostPtr(0x9D07E000UL);
    TEST_ASSERT_NOT_NULL(rec);
    NVM_TestHostReset();
    /* Program a record with wrong magic via a valid save, then corrupt magic. */
    (void)SETTINGS_NodeIdSet(5);
    TEST_ASSERT_TRUE(SETTINGS_Save());
    rec = NVM_TestHostPtr(0x9D07E000UL);
    rec[0] = 0x00U;   /* magic low byte */

    SETTINGS_TestReset();
    TEST_ASSERT_FALSE(SETTINGS_Load());
}

void test_settings_nodeid_bounds(void)
{
    TEST_ASSERT_FALSE(SETTINGS_NodeIdSet(0));
    TEST_ASSERT_FALSE(SETTINGS_NodeIdSet(251));
    TEST_ASSERT_FALSE(SETTINGS_NodeIdSet(65535));
    TEST_ASSERT_TRUE(SETTINGS_NodeIdSet(1));
    TEST_ASSERT_TRUE(SETTINGS_NodeIdSet(250));
    TEST_ASSERT_EQUAL_UINT16(250, SETTINGS_NodeIdGet());
}

void test_settings_ntp_clear_flag(void)
{
    uint8_t ip[4] = { 8, 8, 8, 8 };
    SETTINGS_NtpServerSet(ip);
    TEST_ASSERT_TRUE(SETTINGS_NtpServerGet(NULL));
    SETTINGS_NtpServerSet(NULL);
    TEST_ASSERT_FALSE(SETTINGS_NtpServerGet(NULL));
}

void test_settings_auth_flag_persists(void)
{
    SETTINGS_AuthEnabledSet(true);
    TEST_ASSERT_TRUE(SETTINGS_Save());
    SETTINGS_TestReset();
    TEST_ASSERT_TRUE(SETTINGS_Load());
    TEST_ASSERT_TRUE(SETTINGS_AuthEnabledGet());
    SETTINGS_AuthEnabledSet(false);
    TEST_ASSERT_TRUE(SETTINGS_Save());
    SETTINGS_TestReset();
    TEST_ASSERT_TRUE(SETTINGS_Load());
    TEST_ASSERT_FALSE(SETTINGS_AuthEnabledGet());
}
