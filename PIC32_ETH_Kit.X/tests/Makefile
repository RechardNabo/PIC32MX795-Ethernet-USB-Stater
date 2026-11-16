# Native unit-test runner (no Ruby required).
# Usage:  mingw32-make -f tests/Makefile test        (from project root)
#         mingw32-make -f tests/Makefile test-nvm    (single suite)
#
# Ceedling (project.yml) is the canonical runner; this Makefile runs the
# same suite without a Ruby toolchain. Three runner executables are built
# — one per test module — because each test_*.c provides its own
# setUp()/tearDown() and Unity allows exactly one definition per binary.

CC      := gcc
BUILD   := tests/build

ifeq ($(OS),Windows_NT)
SHELL := $(COMSPEC)
MKDIR_BUILD = if not exist "$(BUILD)" mkdir "$(BUILD)"
MKDIR_DEEP  = for %%d in ("$(BUILD)") do @if not exist "%%~d" mkdir "%%~d"
REMOVE_BUILD = if exist "$(BUILD)" rmdir /s /q "$(BUILD)"
else
MKDIR_BUILD = mkdir -p $(BUILD)
MKDIR_DEEP  = mkdir -p $(BUILD)
REMOVE_BUILD = rm -rf $(BUILD)
endif

INC := \
	-Itests/unit/support \
	-Isrc \
	-Itests/support \
	-Itests/vendor/unity

CFLAGS := -std=c11 -DUNIT_TEST_HOST -Wall -Wextra -Wno-unknown-pragmas -Wno-pragmas \
	-O1 $(INC) -MMD -MP

VPATH := src tests/unit tests/unit/support tests/support tests/vendor/unity

# Shared objects (compiled once, linked into whichever suite needs them)
SHARED_OBJS := \
	$(BUILD)/unity.o \
	$(BUILD)/test_harmony_mocks.o \
	$(BUILD)/nvm_flash.o \
	$(BUILD)/usb_storage.o \
	$(BUILD)/dashboard.o

RUNNER_NVM := $(BUILD)/native_runner_nvm.o
RUNNER_USB := $(BUILD)/native_runner_usb.o
RUNNER_DASH := $(BUILD)/native_runner_dash.o
RUNNER_CAN := $(BUILD)/native_runner_can.o
RUNNER_MODBUS := $(BUILD)/native_runner_modbus.o
RUNNER_TCPCON := $(BUILD)/native_runner_tcpcon.o
RUNNER_NTP := $(BUILD)/native_runner_ntp.o
RUNNER_SETTINGS := $(BUILD)/native_runner_settings.o
RUNNER_WEBHOOK := $(BUILD)/native_runner_webhook.o

OBJS := $(SHARED_OBJS) $(RUNNER_NVM) $(RUNNER_USB) $(RUNNER_DASH) \
	$(RUNNER_CAN) $(RUNNER_MODBUS) $(RUNNER_TCPCON) $(RUNNER_NTP) $(RUNNER_SETTINGS) $(RUNNER_WEBHOOK) \
	$(BUILD)/can.o $(BUILD)/modbus.o $(BUILD)/tcp_console.o \
	$(BUILD)/console.o $(BUILD)/ntp.o $(BUILD)/settings.o $(BUILD)/webhook.o \
	$(BUILD)/test_nvm_flash.o $(BUILD)/test_usb_storage.o \
	$(BUILD)/test_dashboard.o $(BUILD)/test_can.o $(BUILD)/test_modbus.o \
	$(BUILD)/test_tcp_console.o $(BUILD)/test_ntp.o $(BUILD)/test_settings.o $(BUILD)/test_webhook.o

DEPS := $(OBJS:.o=.d)

.PHONY: test test-nvm test-usb test-dash test-can test-modbus test-tcpcon test-ntp test-settings test-webhook all clean

test: test-nvm test-usb test-dash test-can test-modbus test-tcpcon test-ntp test-settings test-webhook

test-nvm: $(BUILD)/test_runner_nvm.exe
	$(BUILD)/test_runner_nvm.exe

test-usb: $(BUILD)/test_runner_usb.exe
	$(BUILD)/test_runner_usb.exe

test-dash: $(BUILD)/test_runner_dash.exe
	$(BUILD)/test_runner_dash.exe

test-can: $(BUILD)/test_runner_can.exe
	$(BUILD)/test_runner_can.exe

test-modbus: $(BUILD)/test_runner_modbus.exe
	$(BUILD)/test_runner_modbus.exe

test-tcpcon: $(BUILD)/test_runner_tcpcon.exe
	$(BUILD)/test_runner_tcpcon.exe

test-ntp: $(BUILD)/test_runner_ntp.exe
	$(BUILD)/test_runner_ntp.exe

test-settings: $(BUILD)/test_runner_settings.exe
	$(BUILD)/test_runner_settings.exe

test-webhook: $(BUILD)/test_runner_webhook.exe
	$(BUILD)/test_runner_webhook.exe

all: test

-include $(DEPS)

$(BUILD)/test_runner_nvm.exe: $(BUILD)/test_nvm_flash.o $(BUILD)/nvm_flash.o \
	$(BUILD)/unity.o $(RUNNER_NVM)
	$(CC) -o $@ $^

$(BUILD)/test_runner_usb.exe: $(BUILD)/test_usb_storage.o $(BUILD)/usb_storage.o \
	$(BUILD)/test_harmony_mocks.o $(BUILD)/unity.o $(RUNNER_USB)
	$(CC) -o $@ $^

$(BUILD)/test_runner_dash.exe: $(BUILD)/test_dashboard.o $(BUILD)/dashboard.o \
	$(BUILD)/usb_storage.o $(BUILD)/nvm_flash.o $(BUILD)/can.o $(BUILD)/modbus.o \
	$(BUILD)/console.o $(BUILD)/ntp.o $(BUILD)/settings.o $(BUILD)/webhook.o \
	$(BUILD)/test_harmony_mocks.o $(BUILD)/unity.o $(RUNNER_DASH)
	$(CC) -o $@ $^

$(BUILD)/test_runner_can.exe: $(BUILD)/test_can.o $(BUILD)/can.o \
	$(BUILD)/test_harmony_mocks.o $(BUILD)/unity.o $(RUNNER_CAN)
	$(CC) -o $@ $^

$(BUILD)/test_runner_modbus.exe: $(BUILD)/test_modbus.o $(BUILD)/modbus.o \
	$(BUILD)/can.o $(BUILD)/usb_storage.o $(BUILD)/nvm_flash.o $(BUILD)/settings.o \
	$(BUILD)/test_harmony_mocks.o $(BUILD)/unity.o $(RUNNER_MODBUS)
	$(CC) -o $@ $^

$(BUILD)/test_runner_tcpcon.exe: $(BUILD)/test_tcp_console.o \
	$(BUILD)/tcp_console.o $(BUILD)/console.o \
	$(BUILD)/test_harmony_mocks.o $(BUILD)/unity.o $(RUNNER_TCPCON)
	$(CC) -o $@ $^

$(BUILD)/test_runner_ntp.exe: $(BUILD)/test_ntp.o $(BUILD)/ntp.o \
	$(BUILD)/nvm_flash.o $(BUILD)/settings.o \
	$(BUILD)/test_harmony_mocks.o $(BUILD)/unity.o $(RUNNER_NTP)
	$(CC) -o $@ $^

$(BUILD)/test_runner_settings.exe: $(BUILD)/test_settings.o $(BUILD)/settings.o \
	$(BUILD)/nvm_flash.o $(BUILD)/unity.o $(RUNNER_SETTINGS)
	$(CC) -o $@ $^

$(BUILD)/test_runner_webhook.exe: $(BUILD)/test_webhook.o $(BUILD)/webhook.o \
	$(BUILD)/test_harmony_mocks.o $(BUILD)/unity.o $(RUNNER_WEBHOOK)
	$(CC) -o $@ $^

$(RUNNER_NVM): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_NVM

$(RUNNER_USB): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_USB

$(RUNNER_DASH): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_DASH

$(RUNNER_CAN): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_CAN

$(RUNNER_MODBUS): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_MODBUS

$(RUNNER_TCPCON): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_TCPCON

$(RUNNER_NTP): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_NTP

$(RUNNER_SETTINGS): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_SETTINGS

$(RUNNER_WEBHOOK): native_runner.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS) -DTEST_SUITE_WEBHOOK

$(BUILD)/%.o: %.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS)

clean:
	@$(REMOVE_BUILD)
