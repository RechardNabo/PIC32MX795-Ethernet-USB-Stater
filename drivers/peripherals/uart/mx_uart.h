/*
 * mx_uart.h — register-level UART driver for PIC32MX795F512L.
 *
 * Polled, non-blocking byte I/O across the six UART modules. Interrupt
 * and ring-buffer policy live in the feature layer above; this driver
 * exposes exactly what the silicon offers.
 *
 * Baud generation: BRGH=0 divisor UxBRG = PBCLK/(16·baud) − 1,
 * BRGH=1 divisor PBCLK/(4·baud) − 1. init() rounds to the nearest
 * divisor and rejects configurations whose actual baud error exceeds
 * MX_UART_BAUD_ERR_LIMIT_PCT — silent clock drift is how serial links
 * fail in the field at temperature extremes.
 */
#ifndef MX_UART_H
#define MX_UART_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_UART1 = 0,
    MX_UART2,
    MX_UART3,
    MX_UART4,
    MX_UART5,
    MX_UART6,
    MX_UART_CHANNEL_COUNT
} mx_uart_channel_t;

typedef enum {
    MX_UART_STATUS_OK = 0,
    MX_UART_STATUS_INVALID_CHANNEL,
    MX_UART_STATUS_NOT_PRESENT,
    MX_UART_STATUS_INVALID_BAUD,
    MX_UART_STATUS_INVALID_PARAM
} mx_uart_status_t;

typedef enum {
    MX_UART_DATA_8 = 8,
    MX_UART_DATA_9 = 9
} mx_uart_data_bits_t;

typedef enum {
    MX_UART_PARITY_NONE = 0,
    MX_UART_PARITY_EVEN,
    MX_UART_PARITY_ODD
} mx_uart_parity_t;

typedef enum {
    MX_UART_STOP_1 = 1,
    MX_UART_STOP_2 = 2
} mx_uart_stop_bits_t;

typedef struct {
    uint32_t            pbclk_hz;
    uint32_t            baud;
    mx_uart_data_bits_t data_bits;
    mx_uart_parity_t    parity;
    mx_uart_stop_bits_t stop_bits;
    bool                high_speed;   /* BRGH=1 — 4× divisor instead of 16× */
} mx_uart_config_t;

/* Baud error tolerance — beyond this, init refuses the configuration. */
#define MX_UART_BAUD_ERR_LIMIT_PCT  2

/* Error bits returned by mx_uart_errors(). */
#define MX_UART_ERR_OERR  0x01U   /* receive overrun — data lost */
#define MX_UART_ERR_FERR  0x02U   /* framing error */
#define MX_UART_ERR_PERR  0x04U   /* parity error */

mx_uart_status_t mx_uart_init(mx_uart_channel_t channel,
                              const mx_uart_config_t *config);

/* Non-blocking transmit. Returns false when the TX FIFO is full — the
 * caller decides whether to retry, buffer, or drop. */
bool mx_uart_write_byte(mx_uart_channel_t channel, uint8_t byte);

/* Non-blocking receive. Returns false when no byte is waiting. */
bool mx_uart_read_byte(mx_uart_channel_t channel, uint8_t *byte_out);

/* Sticky error flags (MX_UART_ERR_*). Overrun must be cleared explicitly
 * via mx_uart_clear_errors() — the silicon holds OERR until software
 * resets it, and a held OERR stops all further reception. */
uint8_t mx_uart_errors(mx_uart_channel_t channel);
void    mx_uart_clear_errors(mx_uart_channel_t channel);

/* Actual baud rate achieved for a configuration, in Hz — exposed so
 * callers can log the deviation rather than discover it on a scope. */
uint32_t mx_uart_actual_baud(const mx_uart_config_t *config);

#endif /* MX_UART_H */
