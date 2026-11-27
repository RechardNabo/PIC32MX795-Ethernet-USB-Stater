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
            -I$(DRIVERS)/peripherals/gpio \
            -I$(DRIVERS)/devices/pal \
            -I$(DRIVERS)/devices/dig_in \
            -I$(DRIVERS)/devices/dig_out \
            -I$(DRIVERS)/devices/analog_in \
            -I$(DRIVERS)/devices/pwm_out \
            -I$(DRIVERS)/devices/quad_enc \
            -I$(DRIVERS)/devices/kit \
            -I$(DRIVERS)/apps/climate_station \
            -I$(DRIVERS)/apps/security_alarm \
            -I$(DRIVERS)/bsp \
            -I$(VENDOR)

MODULES := mx_uart mx_spi mx_i2c mx_tim mx_ic mx_oc mx_adc mx_dma mx_rtcc mx_eth mx_gpio \
           dev_dig_in dev_dig_out dev_analog_in dev_pwm_out dev_quad_enc dev_kit app_climate app_alarm

DRIVER_SRCS_mx_uart := $(DRIVERS)/peripherals/uart/mx_uart.c
DRIVER_SRCS_mx_spi  := $(DRIVERS)/peripherals/spi/mx_spi.c
DRIVER_SRCS_mx_i2c  := $(DRIVERS)/peripherals/i2c/mx_i2c.c
DRIVER_SRCS_mx_tim  := $(DRIVERS)/peripherals/timer/mx_tim.c
DRIVER_SRCS_mx_ic   := $(DRIVERS)/peripherals/input_capture/mx_ic.c
DRIVER_SRCS_mx_oc   := $(DRIVERS)/peripherals/output_compare/mx_oc.c
DRIVER_SRCS_mx_adc  := $(DRIVERS)/peripherals/adc/mx_adc.c
DRIVER_SRCS_mx_dma  := $(DRIVERS)/peripherals/dma/mx_dma.c
DRIVER_SRCS_mx_rtcc := $(DRIVERS)/peripherals/rtcc/mx_rtcc.c
DRIVER_SRCS_mx_eth  := $(DRIVERS)/peripherals/eth/mx_eth.c
DRIVER_SRCS_mx_gpio := $(DRIVERS)/peripherals/gpio/mx_gpio.c
DEVPAL           := $(DRIVERS)/devices/pal/devpal.c
DRIVER_SRCS_dev_dig_in    := $(DRIVERS)/devices/dig_in/dig_in.c $(DEVPAL) $(DRIVERS)/peripherals/gpio/mx_gpio.c
DRIVER_SRCS_dev_dig_out   := $(DRIVERS)/devices/dig_out/dig_out.c $(DEVPAL) $(DRIVERS)/peripherals/gpio/mx_gpio.c
DRIVER_SRCS_dev_analog_in := $(DRIVERS)/devices/analog_in/analog_in.c $(DRIVERS)/devices/kit/kit.c $(DRIVERS)/peripherals/adc/mx_adc.c
DRIVER_SRCS_dev_pwm_out   := $(DRIVERS)/devices/pwm_out/pwm_out.c $(DRIVERS)/peripherals/output_compare/mx_oc.c $(DRIVERS)/peripherals/timer/mx_tim.c
DRIVER_SRCS_dev_quad_enc  := $(DRIVERS)/devices/quad_enc/quad_enc.c $(DEVPAL) $(DRIVERS)/peripherals/gpio/mx_gpio.c
DRIVER_SRCS_dev_kit       := $(DRIVERS)/devices/kit/kit.c $(DEVPAL) $(DRIVERS)/peripherals/gpio/mx_gpio.c
DRIVER_SRCS_app_climate   := $(DRIVERS)/apps/climate_station/climate_station.c $(DRIVERS)/devices/analog_in/analog_in.c $(DRIVERS)/devices/pwm_out/pwm_out.c $(DRIVERS)/devices/kit/kit.c $(DRIVERS)/peripherals/adc/mx_adc.c $(DRIVERS)/peripherals/output_compare/mx_oc.c $(DRIVERS)/peripherals/timer/mx_tim.c
DRIVER_SRCS_app_alarm     := $(DRIVERS)/apps/security_alarm/security_alarm.c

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
$(BUILD)/run_$(1).exe: $(UNIT)/test_$(1).c $(UNIT)/support/mock_sfr.c $(DRIVER_SRCS_$(1)) $(VENDOR)/unity.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(INCLUDES) $$^ -o $$@
endef
$(foreach m,$(MODULES),$(eval $(call module_rule,$(m))))

clean:
	rm -rf $(BUILD)

.PHONY: all clean
