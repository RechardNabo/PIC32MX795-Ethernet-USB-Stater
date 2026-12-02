/**
 * @file    pic32_mailbox.c
 * @brief   Portable target contract: pic32 mailbox.
 * @project Advanced Embedded Home Lab
 * @date    2026-12-02
 *
 * @details This module keeps portable logic separate from hardware access.
 */
#include "pic32_mailbox.h"
bool pic32_mailbox_frame_valid(const uint8_t *frame, size_t length) {
    size_t index;
    uint8_t checksum = 0U;
    uint8_t payload_length;
    if ((frame == 0) || (length < 4U)) {
        return false;
    }
    if (frame[0] != PIC32_MAILBOX_MAGIC) {
        return false;
    }
    payload_length = frame[1];
    if ((payload_length == 0U) || (payload_length > PIC32_MAILBOX_MAX_PAYLOAD)) {
        return false;
    }
    if (length != ((size_t)payload_length + 3U)) {
        return false;
    }
    for (index = 0U; index < length - 1U; index++) {
        checksum ^= frame[index];
    }
    return checksum == frame[length - 1U];
}
