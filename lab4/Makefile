CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -D_POSIX_C_SOURCE=200809L -Iinclude

BUILD_DIR = build
SRC_DIR = src

all: $(BUILD_DIR)/libfirst.so $(BUILD_DIR)/libsecond.so $(BUILD_DIR)/program1 $(BUILD_DIR)/program2

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/libfirst.so: $(SRC_DIR)/first.c include/functions.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -fPIC -shared $(SRC_DIR)/first.c -o $@

$(BUILD_DIR)/libsecond.so: $(SRC_DIR)/second.c include/functions.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -fPIC -shared $(SRC_DIR)/second.c -o $@

$(BUILD_DIR)/program1: $(SRC_DIR)/program1.c $(SRC_DIR)/common.c include/functions.h $(BUILD_DIR)/libfirst.so
	$(CC) $(CFLAGS) $(SRC_DIR)/program1.c $(SRC_DIR)/common.c -L$(BUILD_DIR) -lfirst -Wl,-rpath,'$$ORIGIN' -o $@

$(BUILD_DIR)/program2: $(SRC_DIR)/program2.c $(SRC_DIR)/common.c include/functions.h
	$(CC) $(CFLAGS) $(SRC_DIR)/program2.c $(SRC_DIR)/common.c -ldl -o $@

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean