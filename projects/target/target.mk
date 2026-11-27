# target.mk — shared PIC32MX795F512L target build for every module project.
# Each project Makefile sets PROJECT and APP, then includes this file.
# Produces build-target/$(PROJECT).hex — flashable with MPLAB IPE / pic32prog.
XC32    := C:/Program Files/Microchip/xc32/v5.10/bin
CC      := "$(XC32)/xc32-gcc.exe"
B2H     := "$(XC32)/xc32-bin2hex.exe"
PROC    := 32MX795F512L
# DEPTH — relative path from the project dir back up to projects/
# ("../" for base projects, "../../" for advanced/). Set by the project Makefile.
DEPTH   ?= ../
CFLAGS  := -mprocessor=$(PROC) -mdfp="C:/Users/rnabo/.mchp_packs/Microchip/PIC32MX_DFP/1.6.369" -O1 -Wall -fno-common -g \
           -I. -I$(DEPTH)../drivers -I$(DEPTH)/lib
DRV     := $(DEPTH)../drivers
LIB     := $(DEPTH)/lib
TDIR    := build-target

DEVSRC := $(DRV)/devices/dig_in/dig_in.c $(DRV)/devices/analog_in/analog_in.c \
          $(DRV)/devices/dig_out/dig_out.c $(DRV)/devices/pwm_out/pwm_out.c \
          $(DRV)/devices/quad_enc/quad_enc.c \
          $(DRV)/devices/kit/kit.c $(DRV)/devices/pal/devpal.c \
          $(DRV)/peripherals/gpio/mx_gpio.c $(DRV)/peripherals/adc/mx_adc.c \
          $(DRV)/peripherals/output_compare/mx_oc.c $(DRV)/peripherals/timer/mx_tim.c
LIBSRC := $(LIB)/blink.c $(LIB)/edge_count.c $(LIB)/hysteresis.c \
          $(LIB)/colorwheel.c $(LIB)/sequencer.c $(LIB)/peak_detect.c

all: $(TDIR)/$(PROJECT).hex

$(TDIR):
	mkdir -p $(TDIR)

$(TDIR)/$(PROJECT).elf: main.c $(APP).c $(DEPTH)/target/config_bits.c $(DEVSRC) $(LIBSRC) | $(TDIR)
	$(CC) $(CFLAGS) -o $@ main.c $(APP).c $(DEPTH)/target/config_bits.c $(DEVSRC) $(LIBSRC) \
	      -Wl,--defsym=_min_heap_size=512,-Map=$(TDIR)/$(PROJECT).map

$(TDIR)/$(PROJECT).hex: $(TDIR)/$(PROJECT).elf
	$(B2H) $<

clean:
	rm -rf $(TDIR)

.PHONY: all clean
