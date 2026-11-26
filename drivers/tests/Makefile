# Generic GCC mirror of the driver-library unit suite.
#
# Same tests Ceedling runs, no Ruby required — mirrors how the MPT
# reference project keeps a Makefile next to project.yml so CI images
# and bare Windows machines can run the identical suite.
#
# One executable per module: each Unity module defines its own
# setUp()/tearDown() so modules cannot share a runner.
#
#   make            build + run every module
#   make clean

# GNU make's built-in default is cc, which does not exist on bare Windows —
# hard-assign gcc (command-line CC=... still overrides).
CC       = gcc
BUILD   := build

DRIVERS := ..
UNIT    := unit
VENDOR  := vendor/unity

CFLAGS  := -std=c99 -Wall -Wextra -Werror -g -DUNIT_TEST_HOST
# Include order matters: unit/support shadows <xc.h> with the host mock.
INCLUDES := -I$(UNIT)/support \
            -I$(DRIVERS)/peripherals/uart \
            -I$(DRIVERS)/bsp \
            -I$(VENDOR)

MODULES := mx_uart

BINARIES := $(addprefix $(BUILD)/run_,$(addsuffix .exe,$(MODULES)))

all: $(BINARIES)
	@fail=0; \
	for bin in $(BINARIES); do \
		echo "--- $$bin"; \
		$$bin || fail=1; \
	done; \
	if [ $$fail -ne 0 ]; then echo "FAILURES PRESENT"; exit 1; fi; \
	echo "ALL MODULES PASS"

$(BUILD)/run_mx_uart.exe: $(UNIT)/native_runner_mx_uart.c \
		$(UNIT)/test_mx_uart.c \
		$(UNIT)/support/mock_sfr.c \
		$(DRIVERS)/peripherals/uart/mx_uart.c \
		$(VENDOR)/unity.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
