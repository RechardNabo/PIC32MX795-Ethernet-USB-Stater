/**
 * @file    pic32_mailbox.h
 * @brief   Portable target contract: pic32 mailbox.
 * @project Advanced Embedded Home Lab
 * @date    2026-12-02
 *
 * @details This module keeps portable logic separate from hardware access.
 */
#ifndef PIC32_MAILBOX_H
#define PIC32_MAILBOX_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PIC32_MAILBOX_MAGIC UINT8_C(0xec)
#define PIC32_MAILBOX_MAX_PAYLOAD 16U
/**
 * @brief Pic32 mailbox frame valid.
 * @param frame Input or state parameter.
 * @param length Input or state parameter.
 * @return Status or validated result.
 * @note Pure logic; no peripheral access or blocking calls.
 */
bool pic32_mailbox_frame_valid(const uint8_t *frame, size_t length);
#endif
