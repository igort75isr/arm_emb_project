# Price updater command-line program.
TARGET_NAME := parking-price-updater
SOURCES := $(wildcard *.c)
LDLIBS += -lsqlite3 -lm
include ../mk/common.mk

# The common library also has C++ code, so the C++ compiler links the program.
$(TARGET): $(OBJECTS) $(COMMON_LIBRARY)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
