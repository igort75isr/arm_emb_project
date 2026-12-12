# Database process.
TARGET_NAME := parking-db
SOURCES := $(wildcard *.cpp)
LDLIBS += -lsqlite3
include ../mk/common.mk

$(TARGET): $(OBJECTS) $(COMMON_LIBRARY)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
