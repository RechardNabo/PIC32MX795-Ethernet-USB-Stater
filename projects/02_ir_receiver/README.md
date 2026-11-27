# 02 — IR Receiver (PIC32MX795)

Standalone firmware for kit module #2. Wiring: starter-kit header,
pin table in `drivers/devices/kit/kit.h`. NOTE: ADC is 10-bit on this
silicon — analog scaling differs from 12-bit MCUs. Device logic
host-verified in `drivers/tests/` (154 tests). Status: UNSUPPORTED this pass — needs time engine.
