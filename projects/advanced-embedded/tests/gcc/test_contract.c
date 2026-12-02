/**
 * @file    test_contract.c
 * @brief   Host unit tests: test contract.
 * @project Advanced Embedded Home Lab
 * @date    2026-12-02
 *
 * @details This module keeps portable logic separate from hardware access.
 */
#include <assert.h>
#include <stdint.h>
#include "pic32_mailbox.h"
int main(void) {
    const uint8_t good[] = {0xecU, 2U, 0x10U, 0x20U, 0xdeU};
    uint8_t bad[sizeof(good)] = {0xecU, 2U, 0x10U, 0x20U, 0U};
    assert(pic32_mailbox_frame_valid(good, sizeof(good)));
    assert(!pic32_mailbox_frame_valid(bad, sizeof(bad)));
    assert(!pic32_mailbox_frame_valid(good, sizeof(good) - 1U));
    assert(!pic32_mailbox_frame_valid(0, sizeof(good)));
    return 0;
}
