/*
 * Unit tests for src/nvm_flash.c — CRC32 vectors, streamed staging writes
 * (including page-boundary crossings), and the OTA flag page. Runs against
 * the host RAM flash model (UNIT_TEST_HOST), so the real staging/erase/
 * program logic is exercised end to end.
 */
#include "unity.h"

#include <string.h>

#include "nvm_flash.h"

void setUp(void)
{
    NVM_TestHostReset();
}

void tearDown(void)
{
}

/* ------------------------------------------------------------------ */
/* CRC32                                                               */
/* ------------------------------------------------------------------ */

void test_crc32_empty_is_zero(void)
{
    TEST_ASSERT_EQUAL_UINT32(0x00000000UL, NVM_Crc32((const uint8_t *)"", 0U));
}

void test_crc32_check_value_123456789(void)
{
    /* Canonical CRC-32 check value (reflected, poly 0xEDB88320). */
    const char *s = "123456789";
    TEST_ASSERT_EQUAL_UINT32(0xCBF43926UL, NVM_Crc32((const uint8_t *)s, 9U));
}

void test_crc32_single_byte_A(void)
{
    const uint8_t b = (uint8_t)'A';
    TEST_ASSERT_EQUAL_UINT32(0xD3D99E8BUL, NVM_Crc32(&b, 1U));
}

void test_crc32_differs_on_length(void)
{
    const char *s = "123456789";
    TEST_ASSERT_NOT_EQUAL(NVM_Crc32((const uint8_t *)s, 8U),
                          NVM_Crc32((const uint8_t *)s, 9U));
}

/* ------------------------------------------------------------------ */
/* Streamed staging                                                   */
/* ------------------------------------------------------------------ */

void test_staging_roundtrip_word_aligned(void)
{
    NVM_STREAM s;
    uint8_t src[256];
    uint8_t *flash;

    for (uint32_t i = 0U; i < sizeof(src); i++)
    {
        src[i] = (uint8_t)(i * 31U + 7U);
    }

    NVM_StagingBegin(&s);
    TEST_ASSERT_TRUE(NVM_StagingAppend(&s, src, sizeof(src)));
    TEST_ASSERT_TRUE(NVM_StagingFinish(&s));

    flash = NVM_TestHostPtr(NVM_STG_BASE);
    TEST_ASSERT_NOT_NULL(flash);
    TEST_ASSERT_EQUAL_UINT32(sizeof(src), s.offset);
    TEST_ASSERT_EQUAL_MEMORY(src, flash, sizeof(src));
    TEST_ASSERT_EQUAL_UINT32(NVM_Crc32(src, sizeof(src)),
                             NVM_Crc32(flash, sizeof(src)));
}

void test_staging_crosses_page_boundary(void)
{
    /* 5000 bytes > one 4 KB page: forces a second page erase mid-stream. */
    NVM_STREAM s;
    static uint8_t src[NVM_PAGE_SIZE + 904U];   /* 5000 bytes, %4 == 0 */
    uint8_t *flash;

    for (uint32_t i = 0U; i < sizeof(src); i++)
    {
        src[i] = (uint8_t)(i ^ (i >> 8));
    }

    NVM_StagingBegin(&s);
    TEST_ASSERT_TRUE(NVM_StagingAppend(&s, src, sizeof(src)));
    TEST_ASSERT_TRUE(NVM_StagingFinish(&s));

    flash = NVM_TestHostPtr(NVM_STG_BASE);
    TEST_ASSERT_NOT_NULL(flash);
    TEST_ASSERT_EQUAL_MEMORY(src, flash, sizeof(src));
}

void test_staging_partial_word_zero_padded(void)
{
    NVM_STREAM s;
    uint8_t src[5] = {0x11U, 0x22U, 0x33U, 0x44U, 0x55U};
    uint8_t *flash;

    NVM_StagingBegin(&s);
    TEST_ASSERT_TRUE(NVM_StagingAppend(&s, src, sizeof(src)));
    TEST_ASSERT_TRUE(NVM_StagingFinish(&s));

    flash = NVM_TestHostPtr(NVM_STG_BASE);
    TEST_ASSERT_NOT_NULL(flash);
    /* Two words programmed: bytes 0-3, then the padded tail word 4-7. */
    TEST_ASSERT_EQUAL_UINT32(2U * NVM_WORD_SIZE, s.offset);
    TEST_ASSERT_EQUAL_UINT8(0x11U, flash[0]);
    TEST_ASSERT_EQUAL_UINT8(0x55U, flash[4]);
    TEST_ASSERT_EQUAL_UINT8(0x00U, flash[5]);
    TEST_ASSERT_EQUAL_UINT8(0x00U, flash[6]);
    TEST_ASSERT_EQUAL_UINT8(0x00U, flash[7]);
}

void test_staging_append_after_failure_stays_failed(void)
{
    NVM_STREAM s;
    uint8_t buf[8] = {0};

    NVM_StagingBegin(&s);
    s.failed = true;                    /* simulate a prior NVM error */
    TEST_ASSERT_FALSE(NVM_StagingAppend(&s, buf, sizeof(buf)));
    TEST_ASSERT_FALSE(NVM_StagingFinish(&s));
}

void test_word_program_requires_erased_page(void)
{
    /* A virgin (never-erased) page must reject word programming, matching
       the real controller's NVMERR behaviour. */
    TEST_ASSERT_FALSE(NVM_WordProgram(NVM_STG_BASE, 0xA5A5A5A5UL));

    TEST_ASSERT_TRUE(NVM_PageErase(NVM_STG_BASE));
    TEST_ASSERT_TRUE(NVM_WordProgram(NVM_STG_BASE, 0x11223344UL));

    uint8_t *flash = NVM_TestHostPtr(NVM_STG_BASE);
    TEST_ASSERT_EQUAL_UINT32(0x11223344UL,
                             (uint32_t)flash[0] |
                             ((uint32_t)flash[1] << 8) |
                             ((uint32_t)flash[2] << 16) |
                             ((uint32_t)flash[3] << 24));
}

/* ------------------------------------------------------------------ */
/* OTA flag page                                                       */
/* ------------------------------------------------------------------ */

void test_flag_write_then_read(void)
{
    const uint32_t size = 123456U;
    const uint32_t crc  = 0xDEADBEEFUL;

    TEST_ASSERT_TRUE(NVM_FlagWrite(size, crc));
    TEST_ASSERT_EQUAL_UINT32(NVM_OTA_MAGIC, NVM_FLAG_MAGIC);
    TEST_ASSERT_EQUAL_UINT32(size,        NVM_FLAG_SIZE);
    TEST_ASSERT_EQUAL_UINT32(crc,         NVM_FLAG_CRC);
}

void test_flag_clear_erases_page(void)
{
    TEST_ASSERT_TRUE(NVM_FlagWrite(1U, 2U));
    TEST_ASSERT_TRUE(NVM_FlagClear());
    /* Erased flash reads as 0xFF. */
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFUL, NVM_FLAG_MAGIC);
}

/* Tests are invoked individually by tests/unit/support/native_runner.c
   (and discovered per-file by Ceedling). */
