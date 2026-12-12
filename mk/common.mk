# Settings and rules shared by the Makefiles of all parts.
# A part sets TARGET_NAME and SOURCES, then includes this file. A part that uses the
# database also sets USES_SQLITE := 1.
#
# BOARD=local builds for the computer that runs make: the laptop, or the board itself.
# BOARD=beaglebone cross-compiles for the BeagleBone.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)
BOARD ?= local
LOCAL_UT ?= 0
ifeq ($(BOARD),local)
CC = gcc
CXX = g++
AR = ar
BOARD_CFLAGS =
BOARD_LDFLAGS =
SQLITE_LIBS := -lsqlite3
# Location of the CONFIG file when no -c argument is given.
CONFIG_PATH ?= $(ROOT)/config/parking.conf
else ifeq ($(BOARD),beaglebone)
CROSS_COMPILE ?= arm-linux-gnueabihf-
CC = $(CROSS_COMPILE)gcc
CXX = $(CROSS_COMPILE)g++
AR = $(CROSS_COMPILE)ar
BOARD_CFLAGS ?= -mcpu=cortex-a8 -mfpu=vfpv3-d16 -mfloat-abi=hard
# Static programs do not depend on the library versions of the board.
BOARD_LDFLAGS ?= -static
CONFIG_PATH ?= /opt/parking/config/parking.conf
# The laptop has no ARM SQLite library, so it is built from source.
SQLITE_DIR ?= $(ROOT)/third_party/sqlite
SQLITE_LIBS = $(BUILD_DIR)/libsqlite3.a
ifeq ($(USES_SQLITE),1)
CPPFLAGS += -I$(SQLITE_DIR)
endif
ifeq ($(shell command -v $(CXX)),)
$(error $(CXX) not found; run: sudo apt install g++-arm-linux-gnueabihf)
endif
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

ifeq ($(USES_SQLITE),1)
LDLIBS := $(SQLITE_LIBS) $(LDLIBS)
endif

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

# Links the objects and libraries of a program. The common library has C++ code, so
# the C++ compiler also links the C program.
define LINK_PROGRAM
$(CXX) $(BOARD_LDFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@
endef

-include $(OBJECTS:.o=.d)
