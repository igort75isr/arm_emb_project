# Settings and rules shared by the Makefiles of all parts.
# A part sets TARGET_NAME and SOURCES, then includes this file.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)
BOARD ?= local
LOCAL_UT ?= 0
# Location of the CONFIG file when no -c argument is given.
CONFIG_PATH ?= $(ROOT)/config/parking.conf

ifeq ($(BOARD),local)
CC = gcc
CXX = g++
AR = ar
BOARD_CFLAGS =
else ifeq ($(BOARD),beaglebone)
CROSS_COMPILE ?= arm-linux-gnueabihf-
CC = $(CROSS_COMPILE)gcc
CXX = $(CROSS_COMPILE)g++
AR = $(CROSS_COMPILE)ar
BOARD_CFLAGS ?= -mcpu=cortex-a8 -mfpu=vfpv3-d16 -mfloat-abi=hard
else
$(error Unsupported BOARD '$(BOARD)'; choose BOARD=local or BOARD=beaglebone)
endif

CPPFLAGS += -I$(ROOT)/common -DPARKING_DEFAULT_CONFIG='"$(CONFIG_PATH)"'
ifeq ($(LOCAL_UT),1)
ifneq ($(BOARD),local)
$(error LOCAL_UT is only supported with BOARD=local)
endif
UT_BUILD_SUFFIX := -ut
CPPFLAGS += -DLOCAL_UT
endif

WARNINGS := -Wall -Wextra -Werror -Wpedantic
CFLAGS ?= -O2
CXXFLAGS ?= -O2
BUILD_DIR := $(ROOT)/build/$(BOARD)$(UT_BUILD_SUFFIX)
OBJECT_DIR := $(BUILD_DIR)/obj/$(TARGET_NAME)
OBJECTS := $(patsubst %,$(OBJECT_DIR)/%.o,$(notdir $(SOURCES)))
COMMON_LIBRARY := $(BUILD_DIR)/libparking-common.a
TARGET := $(BUILD_DIR)/$(TARGET_NAME)

VPATH := $(sort $(dir $(SOURCES)))

.DEFAULT_GOAL := all
.PHONY: all
all: $(TARGET)

$(OBJECT_DIR)/%.c.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -std=c11 $(WARNINGS) $(CFLAGS) $(BOARD_CFLAGS) -MMD -MP -c $< -o $@

$(OBJECT_DIR)/%.cpp.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) -std=c++17 $(WARNINGS) $(CXXFLAGS) $(BOARD_CFLAGS) -MMD -MP -c $< -o $@

-include $(OBJECTS:.o=.d)
