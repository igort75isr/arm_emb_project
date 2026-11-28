BOARD ?= local
LOCAL_UT ?= 0
TARGET_NAME := parking-server
SRC_DIR := src
CPPFLAGS ?= -Iinclude

ifeq ($(LOCAL_UT),1)
ifneq ($(BOARD),local)
$(error LOCAL_UT is only supported with BOARD=local)
endif
UT_BUILD_SUFFIX := -ut
CPPFLAGS += -DLOCAL_UT
endif

ifeq ($(BOARD),local)
CC = gcc
BOARD_CFLAGS =
else ifeq ($(BOARD),beaglebone)
CROSS_COMPILE ?= arm-linux-gnueabihf-
CC = $(CROSS_COMPILE)gcc
BOARD_CFLAGS ?= -mcpu=cortex-a8 -mfpu=vfpv3-d16 -mfloat-abi=hard
else
$(error Unsupported BOARD '$(BOARD)'; choose BOARD=local or BOARD=beaglebone)
endif

BUILD_DIR := build/$(BOARD)$(UT_BUILD_SUFFIX)
TARGET := $(BUILD_DIR)/$(TARGET_NAME)
SOURCES := $(SRC_DIR)/tcp_server.c
OBJECTS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/obj/%.o,$(SOURCES))
DEPS := $(OBJECTS:.o=.d)

CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2
LDFLAGS ?=
LDLIBS ?= -lm

.PHONY: all clean local beaglebone ut

all: $(TARGET)

local:
	$(MAKE) BOARD=local

beaglebone:
	$(MAKE) BOARD=beaglebone

ut:
	$(MAKE) BOARD=local LOCAL_UT=1 all
	PARKING_SERVER="$(CURDIR)/build/local-ut/$(TARGET_NAME)" \
		python3 -m unittest discover -s test -p 'test_*.py' -v

$(TARGET): $(OBJECTS) | $(BUILD_DIR)
	$(CC) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@

$(BUILD_DIR)/obj/%.o: $(SRC_DIR)/%.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BOARD_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR):
	mkdir -p $@

-include $(DEPS)

clean:
	rm -rf build
	find test -type d -name __pycache__ -prune -exec rm -rf {} +
