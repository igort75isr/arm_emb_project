# Library shared by the server, the database and the price updater.
TARGET_NAME := libparking-common.a
SOURCES := $(wildcard *.c *.cpp)
include ../mk/common.mk

$(TARGET): $(OBJECTS)
	$(AR) rcs $@ $^
