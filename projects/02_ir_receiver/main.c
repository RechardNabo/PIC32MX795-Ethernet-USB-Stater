/* main.c — kit module #2 IR Receiver — standalone firmware, PIC32MX795.
 * Super-loop over the device layer. Wiring/verification: README.md.
 * Build: XC32. Host-verified logic: drivers/tests/unit/ (154 tests). */
#include <stdint.h>
#include <stdbool.h>
#include "../../drivers/devices/kit/kit.h"
#include "../../drivers/devices/pal/devpal.h"

#define LOOP_PAUSE  200000UL

int main(void)
{

    for (;;) {
        /* PLACEHOLDER: needs the 1-wire/capture time engine —
         * honestly UNSUPPORTED on PIC32 this pass; see kit.c */
    }
}
