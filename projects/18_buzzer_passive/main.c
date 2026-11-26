/* main.c — kit module #18 Passive Buzzer — standalone firmware, PIC32MX795.
 * Super-loop over the device layer. Wiring/verification: README.md.
 * Build: XC32. Host-verified logic: drivers/tests/unit/ (154 tests). */
#include <stdint.h>
#include <stdbool.h>
#include "../../drivers/devices/kit/kit.h"
#include "../../drivers/devices/pal/devpal.h"

#define LOOP_PAUSE  200000UL

int main(void)
{
    buzzer_t buzz;
    static const uint32_t scale[8] = { 262U, 294U, 330U, 349U, 392U, 440U, 494U, 523U };
    uint8_t note = 0U;
    uint32_t n = 0U;
    buzzer_init(&buzz, 3U, MX_OC_TIMER3, 80000000UL);   /* OC4 on TMR3 — RGB TMR2 undisturbed */
    for (;;) {
        buzzer_tone(&buzz, scale[note]);
        note = (uint8_t)((note + 1U) % 8U);
        for (n = 0U; n < LOOP_PAUSE * 2U; n++) { }
    }
}
