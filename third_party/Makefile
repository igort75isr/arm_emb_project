# SQLite library for the BeagleBone. The laptop build uses the installed library.
TARGET_NAME := libsqlite3.a
USES_SQLITE := 1
SOURCES = $(SQLITE_DIR)/sqlite3.c
include ../mk/common.mk

ifeq ($(wildcard $(SOURCES)),)
$(error SQLite source not found in $(SQLITE_DIR); run: ./scripts/get-sqlite.sh)
endif

# SQLite is not project code, so its own warnings are not checked. The programs have
# one thread and load no extensions.
WARNINGS := -w
CPPFLAGS += -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION

$(TARGET): $(OBJECTS)
	$(AR) rcs $@ $^
