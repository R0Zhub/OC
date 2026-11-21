CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -Iinclude -D_POSIX_C_SOURCE=200809L
LDLIBS = -pthread
SOURCES = main.c src/io.c src/filters.c
TARGET = bin/lab2

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES) include/lab.h
	@mkdir -p bin results
	$(CC) $(CFLAGS) $(SOURCES) -o $@ $(LDLIBS)

clean:
	rm -f $(TARGET)
