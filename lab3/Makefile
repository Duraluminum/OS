CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -D_POSIX_C_SOURCE=200809L -Iinclude
LDFLAGS = -pthread -lrt

BUILD_DIR = build
SRC_DIR = src

all: $(BUILD_DIR)/parent $(BUILD_DIR)/child1 $(BUILD_DIR)/child2

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/parent: $(SRC_DIR)/parent.c include/shared.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

$(BUILD_DIR)/child1: $(SRC_DIR)/child1.c include/shared.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

$(BUILD_DIR)/child2: $(SRC_DIR)/child2.c include/shared.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean