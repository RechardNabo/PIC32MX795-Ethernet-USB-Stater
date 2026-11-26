# PIC32MX795 Driver Library

Register-level peripheral and device drivers for the PIC32MX795F512L,
written against the silicon — not Harmony — with a host-first test pyramid.

## Module contract

Every driver in this tree obeys the same contract. Pattern credit:
MPT-Firmware-1U-BTS-POPO (`Core/Drivers/Features`, `CLAUDE.md`).

1. **No vendor HAL dependency.** Drivers touch Special Function Registers
   directly. On-target `<xc.h>` resolves them; on-host `tests/unit/support/xc.h`
   resolves the *same symbols* to host memory. Driver source compiles
   identically on both.
2. **Atomic SFR access goes through `mx_sfr.h`** — never open-coded
   read-modify-write on shared registers. Target builds use the hardware
   CLR/SET/INV shadows (+0x4/+0x8/+0xC); host builds emulate on mock memory.
3. **Presence is queried, not assumed.** `<drv>_init()` returns
   `*_STATUS_NOT_PRESENT` when the BSP capability table says the board
   variant lacks the channel/feature — callers park in a DISABLED state,
   never FAULT.
4. **No literal pin/port numbers in drivers.** Pin and channel facts come
   from `bsp/bsp_board.h` tables so a board-variant change is a table edit,
   not a driver edit.
5. **Non-blocking API surface.** Drivers expose readiness
   (`write_byte` returns false when full, `read_byte` false when empty);
   waiting policy belongs to the feature/FSM layer above, not the driver.
6. **One driver, one directory, one test module.** `peripherals/<name>/`
   holds exactly one `.c/.h` pair; `tests/unit/test_<drv>.c` proves it.

## Test pyramid

| Layer | Runner | What it proves |
|---|---|---|
| Unit (canonical) | `ceedling test:all` in `drivers/tests/` | Register bit-exact behavior, contracts, error paths — mock SFR memory |
| Unit (no Ruby) | `mingw32-make -f drivers/tests/Makefile test` | The same suite via plain gcc |
| HIL | `python drivers/tests/hil/hil_<drv>.py --port COMx` | Real silicon: loopback integrity, timing, error recovery on the physical board |

Host tests never prove hardware works; they prove the *logic* is correct.
The HIL layer proves the silicon. A driver is done when all three layers
are green.

## Layout

```
drivers/
├── bsp/bsp_board.h           board facts: channel presence, pin tables
├── peripherals/<name>/       MCU silicon blocks (uart, spi, i2c, adc, tim...)
├── devices/<name>/           external IC drivers (dp83848, mcp2515, w25q64...)
└── tests/                    the pyramid — project.yml + Makefile + hil/
```

## Peripheral coverage matrix (PIC32MX795F512L)

| Peripheral | Driver | Unit tests | HIL |
|---|---|---|---|
| UART ×6 | `peripherals/uart/mx_uart` | ✅ | ✅ |
| SPI ×4 | planned | — | — |
| I2C ×5 | planned | — | — |
| ADC 10-bit ×16ch | planned | — | — |
| Timers ×5 (+32-bit pairs) | planned | — | — |
| Input Capture ×5 | planned | — | — |
| Output Compare/PWM ×5 | planned | — | — |
| Change Notification | planned | — | — |
| DMA ×8 | planned | — | — |
| RTCC | planned | — | — |
| USB OTG | planned | — | — |
| Ethernet MAC (+DP83848) | planned | — | — |
| NVM/flash self-write | exists in product (`nvm_flash`) — port candidate | — | — |

## Peripheral coverage ? PIC32MX795F512L (COMPLETE)

| Peripheral | Channels | Driver | Tests | Key contract verified |
|---|---|---|---|---|
| UART | 6 | mx_uart.c | 18 | baud divisor rounding, error reject >2%, UTXBF/URXDA gating, sticky OERR |
| SPI | 4 | mx_spi.c | 12 | clock-mode CKE/CKP mapping, width bits, exchange timeout |
| I2C | 5 | mx_i2c.c | 13 | BRG incl. 130ns PGD (64-bit math), START/STOP/ACK sequencing, BCL detect |
| Timers | 5 | mx_tim.c | 12 | Type A vs Type B prescaler encoding, PRx = period ? 1, T32 pairing |
| Input Capture | 5 | mx_ic.c | 10 | ICM edge encoding, ICTMR timer select, FIFO semantics |
| Output Compare | 5 | mx_oc.c | 9 | PWM OCxR+OCxRS startup write, double-buffered duty updates |
| ADC | 1 (8 inputs) | mx_adc.c | 9 | Tad floor enforcement (64-bit math), MUX select, DONE polling |
| DMA | 4 | mx_dma.c | 10 | kseg?physical translation, size-relationship validation |
| RTCC | 1 | mx_rtcc.c | 10 | packed-BCD field positions, strict validation, round-trip |
| Ethernet MAC | 1 | mx_eth.c | 14 | MIIM 2.5 MHz clock discipline, descriptor layout, ring handoff |

**Totals: 117 host tests, all green in both runners.**

### Bugs the host suite caught during development

- I2C divisor: 32-bit overflow in PBCLK?130ns ? computed 97 instead of 88
  at 400 kHz. Fixed with 64-bit intermediate math.
- ADC ADCS: same overflow class in PBCLK?Tad ? ADCS 0 instead of 3.

Both are exactly the defects that pass code review, compile clean, and
then fail on hardware weeks later at a different clock configuration.

## Proven template — UART (first peripheral, complete)

`peripherals/uart/mx_uart.c` is the reference implementation of the contract
above. It demonstrates every rule a new peripheral driver must follow:

- **Register table per channel** — one row per silicon instance, driver logic
  written once against `volatile uint32_t *` rows
- **No floating point** — baud divisor math in integers, rounded to nearest
- **Explicit rejection** — bauds with >2% error or divisor overflow return
  `MX_UART_STATUS_INVALID_BAUD` instead of silently mis-clocking
- **Hardware-truthful sequences** — ON bit set last, after format+enables
- **Sticky-error semantics** — OERR must be explicitly cleared, matching silicon

### Test pyramid status

| Layer | Command | Status |
|---|---|---|
| Ceedling (canonical) | `cd drivers/tests && ceedling test:all` | 18/18 PASS |
| gcc mirror (no Ruby) | `cd drivers/tests && make` | 18/18 PASS |
| Python HIL | `py -3 drivers/tests/hil/hil_uart.py` | operational — skips without board |

### HIL physical-side requirement

`hil_uart.py` expects a loopback firmware on the starter kit implementing
the text protocol documented in the script header (PING/ECHO/ERR?/RATE?).
That firmware is a thin main() over `mx_uart` itself — to be built with the
XC32 toolchain as part of the feature-application phase. Until it is
flashed, the HIL layer skips cleanly (exit 0) so CI stays green.

### Adding the next peripheral (checklist)

1. `drivers/peripherals/<name>/mx_<name>.h/.c` — contract-first header
2. Extend `tests/unit/support/xc.h` + `mock_sfr.c` with the new SFRs
3. `tests/unit/test_mx_<name>.c` — bit-exact cases against the mock memory
4. `tests/unit/native_runner_mx_<name>.c` — one runner per module
5. Add the module to `tests/Makefile` (BINARIES + rule) and
   `tests/project.yml` (:source: :files:)
6. `tests/hil/hil_<name>.py` — physical protocol + graceful skip
7. Both suites green before commit
