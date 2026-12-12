# Database process.
TARGET_NAME := parking-db
SOURCES := $(wildcard *.cpp)
USES_SQLITE := 1
include ../mk/common.mk

$(TARGET): $(OBJECTS) $(COMMON_LIBRARY)
	$(LINK_PROGRAM)
