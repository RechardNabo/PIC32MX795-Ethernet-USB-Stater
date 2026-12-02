/**
 * @file    test_pic32_mailbox.c
 * @brief   Host unit tests: test pic32 mailbox.
 * @project Advanced Embedded Home Lab
 * @date    2026-12-02
 *
 * @details This module keeps portable logic separate from hardware access.
 */
#include "unity.h"
#include "pic32_mailbox.h"
void setUp(void) {}
void tearDown(void) {}
void test_accepts_valid_command_frame(void) {
    const uint8_t frame[] = {0xecU, 2U, 0x10U, 0x20U, 0xdeU};
    TEST_ASSERT_TRUE(pic32_mailbox_frame_valid(frame, sizeof(frame)));
}
void test_rejects_corrupt_truncated_and_null_frames(void) {
    const uint8_t corrupt[] = {0xecU, 2U, 0x10U, 0x20U, 0U};
    const uint8_t valid[] = {0xecU, 2U, 0x10U, 0x20U, 0xdeU};
    TEST_ASSERT_FALSE(pic32_mailbox_frame_valid(corrupt, sizeof(corrupt)));
    TEST_ASSERT_FALSE(pic32_mailbox_frame_valid(valid, sizeof(valid) - 1U));
    TEST_ASSERT_FALSE(pic32_mailbox_frame_valid(0, sizeof(valid)));
}
