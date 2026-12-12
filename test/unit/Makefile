# C and C++ unit tests.
TARGET_NAME := unit-tests
SOURCES := $(wildcard *.cpp) ../../src/pricing.cpp
CPPFLAGS += -I../../src
include ../../mk/common.mk

$(TARGET): $(OBJECTS) $(COMMON_LIBRARY)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
