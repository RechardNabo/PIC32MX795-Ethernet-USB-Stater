# PIC32MX795 Advanced Embedded / Avionics Track

Central shared workspace: [SoC-Linux-Systems/projects/avionics-platform](../../../SoC-Linux-Systems/projects/avionics-platform)

**Target role:** MIPS32 PAL reference target, RS-422/RS-232 driver target, Ethernet MAC/PHY and bootloader study platform.

This directory is the target-specific entry point for the advanced-embedded /
avionics-platform labs. It is intentionally separate from the generic sensor
sensor/integration project set elsewhere in this repo.

## Boundary

Keep portable protocol, PAL and requirements-based logic in the central
`SoC-Linux-Systems/projects/avionics-platform` workspace. Put only target
startup, peripheral binding, pin/clock configuration, timing measurement and
hardware-specific evidence here. Do not copy the portable core into this repo
unless a deliberate shared-library import mechanism is introduced.

## Initial target work

- [ ] Implement a thin PAL UART backend that calls the existing PIC32 UART driver.
- [ ] Build an RS-422/RS-232 echo/framing exercise using the central bounded ring buffer.
- [ ] Prototype Ethernet MAC/PHY descriptor-ring experiments and record DMA/cache-coherency decisions.
- [ ] Study the existing bootloader and document signed-image/anti-rollback requirements before changing it.

## Evidence expected

MPLAB/XC32 build instructions, UART/RS-422 test logs, linker/startup notes, and a written KSEG0/KSEG1 DMA-coherency explanation.

## Done when

- the target binding builds without hiding warnings;
- the central host tests still pass;
- target behaviour is captured in a repeatable test or measurement log;
- limitations and electrical assumptions are written down.

## Test suites

This project includes its own Ceedling/Unity, standalone GCC, and Python
hardware-mock tests for PIC32 command mailbox frame validation. Run all three from this directory:

```sh
make test
```

Use `make test-ceedling`, `make test-gcc`, or `make test-python` to run one
layer. The hardware mock does not replace on-board HIL checks. See
[`tests/README.md`](tests/README.md) for scope and boundaries.
