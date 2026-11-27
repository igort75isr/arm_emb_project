BOARD ?= local
TARGET_NAME := parking-server
SRC_DIR := src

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

BUILD_DIR := build/$(BOARD)
TARGET := $(BUILD_DIR)/$(TARGET_NAME)
SOURCES := $(SRC_DIR)/tcp_server.c
OBJECTS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/obj/%.o,$(SOURCES))
DEPS := $(OBJECTS:.o=.d)

CPPFLAGS ?= -Iinclude
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2
LDFLAGS ?=
LDLIBS ?= -lm

.PHONY: all clean local beaglebone

all: $(TARGET)

local:
	$(MAKE) BOARD=local

beaglebone:
	$(MAKE) BOARD=beaglebone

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
