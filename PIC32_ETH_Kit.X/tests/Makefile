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

OBJS := $(SHARED_OBJS) $(RUNNER_NVM) $(RUNNER_USB) $(RUNNER_DASH) \
	$(BUILD)/test_nvm_flash.o $(BUILD)/test_usb_storage.o \
	$(BUILD)/test_dashboard.o

DEPS := $(OBJS:.o=.d)

.PHONY: test test-nvm test-usb test-dash all clean

test: test-nvm test-usb test-dash

test-nvm: $(BUILD)/test_runner_nvm.exe
	$(BUILD)/test_runner_nvm.exe

test-usb: $(BUILD)/test_runner_usb.exe
	$(BUILD)/test_runner_usb.exe

test-dash: $(BUILD)/test_runner_dash.exe
	$(BUILD)/test_runner_dash.exe

all: test

-include $(DEPS)

$(BUILD)/test_runner_nvm.exe: $(BUILD)/test_nvm_flash.o $(BUILD)/nvm_flash.o \
	$(BUILD)/unity.o $(RUNNER_NVM)
	$(CC) -o $@ $^

$(BUILD)/test_runner_usb.exe: $(BUILD)/test_usb_storage.o $(BUILD)/usb_storage.o \
	$(BUILD)/test_harmony_mocks.o $(BUILD)/unity.o $(RUNNER_USB)
	$(CC) -o $@ $^

$(BUILD)/test_runner_dash.exe: $(BUILD)/test_dashboard.o $(BUILD)/dashboard.o \
	$(BUILD)/usb_storage.o $(BUILD)/nvm_flash.o $(BUILD)/test_harmony_mocks.o \
	$(BUILD)/unity.o $(RUNNER_DASH)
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

$(BUILD)/%.o: %.c
	@$(MKDIR_BUILD)
	$(CC) -c $< -o $@ $(CFLAGS)

clean:
	@$(REMOVE_BUILD)
