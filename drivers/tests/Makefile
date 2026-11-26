# Generic GCC mirror of the driver-library unit suite.
#
# Same tests Ceedling runs, no Ruby required. Test modules carry their own
# main() guarded by UNIT_TEST_HOST_STANDALONE (Ceedling generates its own
# runner and never defines it), so adding a peripheral means:
#   1. adding <name> to MODULES below
#   2. adding its source to the module's DRIVER_SRCS_<name> line
# Nothing else — the pattern rules do the rest.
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

CFLAGS  := -std=c99 -Wall -Wextra -Werror -g -DUNIT_TEST_HOST -DUNIT_TEST_HOST_STANDALONE
# Include order matters: unit/support shadows <xc.h> with the host mock.
INCLUDES := -I$(UNIT)/support \
            -I$(DRIVERS)/peripherals/uart \
            -I$(DRIVERS)/peripherals/spi \
            -I$(DRIVERS)/peripherals/i2c \
            -I$(DRIVERS)/peripherals/timer \
            -I$(DRIVERS)/peripherals/input_capture \
            -I$(DRIVERS)/peripherals/output_compare \
            -I$(DRIVERS)/peripherals/adc \
            -I$(DRIVERS)/peripherals/dma \
            -I$(DRIVERS)/peripherals/rtcc \
            -I$(DRIVERS)/peripherals/eth \
            -I$(DRIVERS)/bsp \
            -I$(VENDOR)

MODULES := uart spi i2c tim ic oc adc dma rtcc eth

DRIVER_SRCS_uart := $(DRIVERS)/peripherals/uart/mx_uart.c
DRIVER_SRCS_spi  := $(DRIVERS)/peripherals/spi/mx_spi.c
DRIVER_SRCS_i2c  := $(DRIVERS)/peripherals/i2c/mx_i2c.c
DRIVER_SRCS_tim  := $(DRIVERS)/peripherals/timer/mx_tim.c
DRIVER_SRCS_ic   := $(DRIVERS)/peripherals/input_capture/mx_ic.c
DRIVER_SRCS_oc   := $(DRIVERS)/peripherals/output_compare/mx_oc.c
DRIVER_SRCS_adc  := $(DRIVERS)/peripherals/adc/mx_adc.c
DRIVER_SRCS_dma  := $(DRIVERS)/peripherals/dma/mx_dma.c
DRIVER_SRCS_rtcc := $(DRIVERS)/peripherals/rtcc/mx_rtcc.c
DRIVER_SRCS_eth  := $(DRIVERS)/peripherals/eth/mx_eth.c

BINARIES := $(addprefix $(BUILD)/run_,$(addsuffix .exe,$(MODULES)))

all: $(BINARIES)
	@fail=0; \
	for bin in $(BINARIES); do \
		echo "--- $$bin"; \
		$$bin || fail=1; \
	done; \
	if [ $$fail -ne 0 ]; then echo "FAILURES PRESENT"; exit 1; fi; \
	echo "ALL MODULES PASS"

define module_rule
$(BUILD)/run_$(1).exe: $(UNIT)/test_mx_$(1).c $(UNIT)/support/mock_sfr.c $(DRIVER_SRCS_$(1)) $(VENDOR)/unity.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(INCLUDES) $$^ -o $$@
endef
$(foreach m,$(MODULES),$(eval $(call module_rule,$(m))))

clean:
	rm -rf $(BUILD)

.PHONY: all clean
