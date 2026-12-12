# C and C++ unit tests.
TARGET_NAME := unit-tests
SOURCES := $(wildcard *.cpp) ../../src/pricing.cpp \
	../../db/database.cpp ../../db/sqlite_handle.cpp ../../db/update_file_reader.cpp
CPPFLAGS += -I../../src -I../../db
LDLIBS += -lsqlite3
include ../../mk/common.mk

$(TARGET): $(OBJECTS) $(COMMON_LIBRARY)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
