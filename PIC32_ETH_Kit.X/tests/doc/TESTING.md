# Testing — PIC32_ETH_Kit.X

Three-layer test strategy (mirrors the MPT-Firmware-1U-BTS-POPO reference):

| Layer | Tool | What it covers | Needs hardware? |
|-------|------|----------------|-----------------|
| Unit (native) | GCC + Unity | `nvm_flash`, `usb_storage`, `dashboard` compiled for the host with Harmony/PIC32 stubs | No |
| Unit (canonical) | Ceedling + Unity | Same suites via `project.yml` | No (needs Ruby + ceedling gem) |
| Hardware/API | pytest | Live dashboard HTTP API on the board | Software mode: no. Hardware mode: yes |

## Layout

```
tests/
├── Makefile                  # native GCC runner (no Ruby needed)
├── project.yml               # Ceedling config (lives in project root actually — see below)
├── unit/
│   ├── test_nvm_flash.c      # CRC32, OTA staging/flag logic (real nvm_flash.c, RAM flash model)
│   ├── test_usb_storage.c    # mount FSM, capacity, dir listing, file reads, debug probes
│   ├── test_dashboard.c      # HTTP routing, JSON builders, OTA upload stream, escaping
│   └── support/              # PIC32/Harmony stub headers (definitions.h, bsp.h, xc.h, sys/*, usb/*)
├── support/
│   ├── test_harmony_mocks.c/h# mock implementations: SYS_FS, FatFs/diskio, USB host, TCPIP_TCP, Main_*
│   └── vendor/unity/         # vendored Unity test framework
└── hardware/
    ├── pic32_http.py         # GET-only JSON transport (injectable opener)
    ├── conftest.py           # `pic32` fixture — mock transport or live board
    └── tests/
        ├── test_infrastructure.py  # transport/parsing/wrappers — always runs
        └── test_pic32_api.py       # live API shape tests — hardware mode only
```

Note: `project.yml` is at the **project root** (`PIC32_ETH_Kit.X/project.yml`)
because Ceedling expects it there.

## How host compilation works

Production sources `src/nvm_flash.c`, `src/usb_storage.c`, `src/dashboard.c`
are compiled on the PC with `-DUNIT_TEST_HOST`. Under that define:

- `nvm_flash.c` swaps the NVM controller registers for a RAM-backed flash
  model — staging, CRC32 and flag-page logic are the **real** code.
- Everything else goes through stub headers in `tests/unit/support/` plus
  behavioural mocks in `tests/support/test_harmony_mocks.c` (SYS_FS mount,
  FatFs directory/file APIs, USB host attach events, TCP socket RX/TX
  scripting, Main_/Ethernet_/Console_ hooks).

`dashboard.c`'s OTA CRC read uses `NVM_TestHostPtr()` under `UNIT_TEST_HOST`
so the streamed-upload path exercises the same staging buffer the firmware
reads.

## Running

### Native GCC (no Ruby required)

```
# from PIC32_ETH_Kit.X/
make -f tests/Makefile test          # all three suites
make -f tests/Makefile test-nvm      # single suite
make -f tests/Makefile clean
```

Result: 73 tests, 0 failures (11 nvm + 43 usb + 19 dashboard).

### Ceedling

```
# from PIC32_ETH_Kit.X/
ceedling test:all
```

Requires Ruby + `gem install ceedling` (1.1.x). `project.yml` scopes
`-DUNIT_TEST_HOST` and warning flags to the `:test` compile context.

### pytest — software mode (default)

```
py -3 -m pytest            # or: python -m pytest
```

17 transport/infrastructure tests run; 8 live-API tests skip.

### pytest — hardware mode

Board must be powered, on the network, running firmware with the dashboard:

```
set PIC32_TRANSPORT=hardware     # cmd
set PIC32_HOST=192.168.1.151     # optional, this is the default
set PIC32_PORT=80                # optional
set PIC32_TIMEOUT=3.0            # optional
py -3 -m pytest -m hardware
```

## What is real vs mocked

- **Real:** CRC32, OTA staging buffer/flag protocol, USB storage state
  machine, path validation, JSON generation, HTTP request parsing,
  percent-decoding, firmware-upload stream state machine.
- **Mocked:** Harmony SYS/USB/TCPIP layers, FatFs media (scriptable
  directory/file responses), board peripherals (LEDs, switches, Ethernet
  counters), NVM controller registers (RAM model instead).

## Bugs the suite already caught

- `Dashboard_SendConsoleEscaped` dropped `\n` before the escape branch —
  newlines never reached `/api/status` console output. Fixed.
- `FwPump` never finalized an OTA upload when the whole body arrived in a
  single RX burst. Fixed.
- `DASH_JSON_FOOT` appended a stray `}` after every JSON response —
  `fetch().json()` threw "Unexpected non-whitespace character" and the
  dashboard showed no data. Fixed.
