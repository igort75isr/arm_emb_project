# Price updater command-line program.
TARGET_NAME := parking-price-updater
SOURCES := $(wildcard *.c)
USES_SQLITE := 1
LDLIBS += -lm
include ../mk/common.mk

$(TARGET): $(OBJECTS) $(COMMON_LIBRARY)
	$(LINK_PROGRAM)
