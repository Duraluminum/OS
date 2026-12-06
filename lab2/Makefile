CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -pedantic -Iinclude
LDFLAGS = -pthread

TARGET = build/kmeans.out
SOURCES = src/main.c src/functions.c

all: $(TARGET)

$(TARGET): $(SOURCES) include/functions.h
	mkdir -p build
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET) $(LDFLAGS)

clean:
	rm -rf build

.PHONY: all clean