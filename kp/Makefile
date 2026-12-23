CC = gcc
CFLAGS = -std=c99 -O2 -fno-builtin -Wall -Wextra -pedantic -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -Iinclude

BUILD_DIR = build
SRC_DIR = src

TARGET = $(BUILD_DIR)/kp.out
SOURCES = $(SRC_DIR)/main.c $(SRC_DIR)/functions.c
HEADERS = include/allocator.h

all: $(TARGET)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(TARGET): $(SOURCES) $(HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET)

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean
