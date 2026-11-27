/*
 * mx_uart.c — see mx_uart.h for the contract.
 *
 * Implementation notes:
 *  - Register accesses resolve identically on target (<xc.h> hardware) and
 *    on the host test rig (mock memory) — the driver never knows which.
 *  - Atomic updates (ON set, OERR clear) go through mx_sfr helpers so the
 *    target build uses the hardware CLR/SET shadows.
 */
#include <xc.h>

#include "mx_uart.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

/* UxMODE bits */
#define UMODE_ON      (1U << 15)
#define UMODE_BRGH    (1U << 3)
#define UMODE_PDSEL_8N  (0U << 1)
#define UMODE_PDSEL_8E  (1U << 1)
#define UMODE_PDSEL_8O  (2U << 1)
#define UMODE_PDSEL_9N  (3U << 1)
#define UMODE_STSEL   (1U << 0)

/* UxSTA bits */
#define USTA_URXDA  (1U << 0)
#define USTA_OERR   (1U << 1)
#define USTA_FERR   (1U << 2)
#define USTA_PERR   (1U << 3)
#define USTA_TRMT   (1U << 8)
#define USTA_UTXBF  (1U << 9)
#define USTA_UTXEN  (1U << 10)
#define USTA_URXEN  (1U << 12)

#define UBRG_MAX  65535UL

typedef struct {
    volatile uint32_t *mode;
    volatile uint32_t *sta;
    volatile uint32_t *txreg;
    volatile uint32_t *rxreg;
    volatile uint32_t *brg;
} mx_uart_regs_t;

/* SFR blocks are fixed in silicon — one row per UART module. */
static const mx_uart_regs_t mx_uart_regs[MX_UART_CHANNEL_COUNT] = {
    { &U1MODE, &U1STA, &U1TXREG, &U1RXREG, &U1BRG },
    { &U2MODE, &U2STA, &U2TXREG, &U2RXREG, &U2BRG },
    { &U3MODE, &U3STA, &U3TXREG, &U3RXREG, &U3BRG },
    { &U4MODE, &U4STA, &U4TXREG, &U4RXREG, &U4BRG },
    { &U5MODE, &U5STA, &U5TXREG, &U5RXREG, &U5BRG },
    { &U6MODE, &U6STA, &U6TXREG, &U6RXREG, &U6BRG },
};

static const mx_uart_regs_t *mx_uart_regmap(mx_uart_channel_t channel)
{
    if ((unsigned int)channel >= (unsigned int)MX_UART_CHANNEL_COUNT) {
        return 0;
    }
    return &mx_uart_regs[channel];
}

/* Nearest divisor for the requested rate; actual rate recovered as
 * pbclk / (factor × (divisor + 1)). Integer math only — no floating point
 * in a driver that runs on a part with no FPU. */
static uint32_t mx_uart_divisor(uint32_t pbclk_hz, uint32_t baud, bool high_speed)
{
    const uint32_t factor = high_speed ? 4UL : 16UL;
    const uint32_t quantum = factor * baud;
    return (pbclk_hz + quantum / 2U) / quantum - 1UL;
}

uint32_t mx_uart_actual_baud(const mx_uart_config_t *config)
{
    const uint32_t factor = config->high_speed ? 4UL : 16UL;
    const uint32_t divisor = mx_uart_divisor(config->pbclk_hz, config->baud,
                                             config->high_speed);
    return config->pbclk_hz / (factor * (divisor + 1UL));
}

static uint32_t mx_uart_baud_error_pct(uint32_t requested, uint32_t actual)
{
    const uint32_t delta = (actual > requested) ? actual - requested
                                                : requested - actual;
    return (delta * 100U) / requested;
}

mx_uart_status_t mx_uart_init(mx_uart_channel_t channel,
                              const mx_uart_config_t *config)
{
    const mx_uart_regs_t *regs = mx_uart_regmap(channel);
    uint32_t mode_bits;
    uint32_t divisor;

    if (regs == 0) {
        return MX_UART_STATUS_INVALID_CHANNEL;
    }
    if (config == 0 || config->baud == 0U || config->pbclk_hz == 0U) {
        return MX_UART_STATUS_INVALID_PARAM;
    }
    if (!bsp_uart_present((unsigned int)channel)) {
        return MX_UART_STATUS_NOT_PRESENT;
    }

    divisor = mx_uart_divisor(config->pbclk_hz, config->baud,
                              config->high_speed);
    if (divisor > UBRG_MAX) {
        return MX_UART_STATUS_INVALID_BAUD;
    }
    if (mx_uart_baud_error_pct(config->baud, mx_uart_actual_baud(config))
        > MX_UART_BAUD_ERR_LIMIT_PCT) {
        return MX_UART_STATUS_INVALID_BAUD;
    }

    /* Family-manual sequence: module off, divisor, frame format, enables,
     * then ON last so no partial frame ever clocks out. */
    *regs->mode = 0U;
    *regs->sta = 0U;
    *regs->brg = divisor;

    switch (config->parity) {
    case MX_UART_PARITY_EVEN: mode_bits = UMODE_PDSEL_8E; break;
    case MX_UART_PARITY_ODD:  mode_bits = UMODE_PDSEL_8O; break;
    default:
        mode_bits = (config->data_bits == MX_UART_DATA_9)
            ? UMODE_PDSEL_9N : UMODE_PDSEL_8N;
        break;
    }
    if (config->stop_bits == MX_UART_STOP_2) {
        mode_bits |= UMODE_STSEL;
    }
    if (config->high_speed) {
        mode_bits |= UMODE_BRGH;
    }
    *regs->mode = mode_bits;
    *regs->sta = USTA_UTXEN | USTA_URXEN;
    mx_sfr_set(regs->mode, UMODE_ON);
    return MX_UART_STATUS_OK;
}

bool mx_uart_write_byte(mx_uart_channel_t channel, uint8_t byte)
{
    const mx_uart_regs_t *regs = mx_uart_regmap(channel);
    if (regs == 0) {
        return false;
    }
    if ((*regs->sta & USTA_UTXBF) != 0U) {
        return false;
    }
    *regs->txreg = byte;
    return true;
}

bool mx_uart_read_byte(mx_uart_channel_t channel, uint8_t *byte_out)
{
    const mx_uart_regs_t *regs = mx_uart_regmap(channel);
    if (regs == 0 || byte_out == 0) {
        return false;
    }
    if ((*regs->sta & USTA_URXDA) == 0U) {
        return false;
    }
    *byte_out = (uint8_t)(*regs->rxreg & 0xFFU);
    return true;
}

uint8_t mx_uart_errors(mx_uart_channel_t channel)
{
    const mx_uart_regs_t *regs = mx_uart_regmap(channel);
    uint8_t errors = 0U;
    uint32_t sta;

    if (regs == 0) {
        return 0U;
    }
    sta = *regs->sta;
    if ((sta & USTA_OERR) != 0U) errors |= MX_UART_ERR_OERR;
    if ((sta & USTA_FERR) != 0U) errors |= MX_UART_ERR_FERR;
    if ((sta & USTA_PERR) != 0U) errors |= MX_UART_ERR_PERR;
    return errors;
}

void mx_uart_clear_errors(mx_uart_channel_t channel)
{
    const mx_uart_regs_t *regs = mx_uart_regmap(channel);
    if (regs == 0) {
        return;
    }
    mx_sfr_clr(regs->sta, USTA_OERR);
}
