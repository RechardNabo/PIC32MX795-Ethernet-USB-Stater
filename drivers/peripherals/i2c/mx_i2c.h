/*
 * mx_i2c.h — register-level I2C master driver for PIC32MX795F512L.
 *
 * Byte-level master primitives across the five I2C modules. Transaction
 * composition (repeated-start sequences, register-address protocols) is
 * the device driver's business — this layer owns the wire mechanics.
 *
 * Baud: I2CxBRG = (PBCLK/(2·Fsck)) − 2 − PBCLK·Tpgd, Tpgd = 130 ns per
 * the family manual. Integer math, rounded down — the error is always in
 * the safe direction (slightly slower clock).
 */
#ifndef MX_I2C_H
#define MX_I2C_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_I2C1 = 0, MX_I2C2, MX_I2C3, MX_I2C4, MX_I2C5, MX_I2C_CHANNEL_COUNT
} mx_i2c_channel_t;

typedef enum {
    MX_I2C_STATUS_OK = 0,
    MX_I2C_STATUS_INVALID_CHANNEL,
    MX_I2C_STATUS_NOT_PRESENT,
    MX_I2C_STATUS_INVALID_CLOCK,
    MX_I2C_STATUS_INVALID_PARAM,
    MX_I2C_STATUS_BUSY,
    MX_I2C_STATUS_NACK,
    MX_I2C_STATUS_BUS_COLLISION
} mx_i2c_status_t;

typedef struct {
    uint32_t pbclk_hz;
    uint32_t clock_hz;   /* 100000 standard, 400000 fast, 1000000 fast-plus */
} mx_i2c_config_t;

#define MX_I2C_TIMEOUT  100000U

mx_i2c_status_t mx_i2c_init(mx_i2c_channel_t channel, const mx_i2c_config_t *config);

/* Bus condition primitives — each waits bounded time for the silicon to
 * finish the sequence. BUSY means the hardware never completed it. */
mx_i2c_status_t mx_i2c_start(mx_i2c_channel_t channel);
mx_i2c_status_t mx_i2c_repeated_start(mx_i2c_channel_t channel);
mx_i2c_status_t mx_i2c_stop(mx_i2c_channel_t channel);

/* Transmit one byte; NACK status when the receiver does not acknowledge —
 * for the address byte that means "no device at this address". */
mx_i2c_status_t mx_i2c_write_byte(mx_i2c_channel_t channel, uint8_t byte);

/* Receive one byte, then ACK (more bytes follow) or NACK (final byte). */
mx_i2c_status_t mx_i2c_read_byte(mx_i2c_channel_t channel, uint8_t *byte_out,
                                 bool final);

/* True when a bus collision (BCL) or write-collision (IWCOL) is latched. */
bool mx_i2c_collided(mx_i2c_channel_t channel);

uint32_t mx_i2c_divisor(uint32_t pbclk_hz, uint32_t clock_hz);

#endif /* MX_I2C_H */
