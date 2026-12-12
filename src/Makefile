# TCP server.
TARGET_NAME := parking-server
SOURCES := $(wildcard *.cpp)
include ../mk/common.mk

$(TARGET): $(OBJECTS) $(COMMON_LIBRARY)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
