# C and C++ unit tests.
TARGET_NAME := unit-tests
SOURCES := $(wildcard *.cpp) ../../src/pricing.cpp ../../src/request_parser.cpp \
	../../src/session_id_source.cpp \
	../../db/database.cpp ../../db/sqlite_handle.cpp ../../db/update_file_reader.cpp
CPPFLAGS += -I../../src -I../../db
USES_SQLITE := 1
include ../../mk/common.mk

$(TARGET): $(OBJECTS) $(COMMON_LIBRARY)
	$(LINK_PROGRAM)
