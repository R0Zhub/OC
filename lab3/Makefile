mCC = gcc
CPPFLAGS = -D_POSIX_C_SOURCE=200809L -Iinclude
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
LDLIBS = -pthread -lrt
COMMON = src/common.c src/ipc.c
HEADERS = include/common.h include/ipc.h include/text.h

.PHONY: all clean

all: bin/parent bin/child1 bin/child2

bin:
	mkdir -p bin

bin/parent: main.c $(COMMON) $(HEADERS) | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) main.c $(COMMON) -o $@ $(LDLIBS)

bin/child1: src/uppercase.c src/text.c $(COMMON) $(HEADERS) | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) src/uppercase.c src/text.c $(COMMON) -o $@ $(LDLIBS)

bin/child2: src/collapse_spaces.c src/text.c $(COMMON) $(HEADERS) | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) src/collapse_spaces.c src/text.c $(COMMON) -o $@ $(LDLIBS)

clean:
	rm -f bin/parent bin/child1 bin/child2
