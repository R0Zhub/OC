CC       := gcc
CPPFLAGS := -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS   := -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror

.PHONY: all build run clean test
all: run

build: bin/parent bin/child1 bin/child2

run: build
	@./bin/parent

bin:
	mkdir -p bin

bin/parent: main.c src/io.c include/io.h include/text.h | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) main.c src/io.c -o $@

bin/child1: src/uppercase.c src/text.c src/io.c include/io.h include/text.h | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) src/uppercase.c src/text.c src/io.c -o $@

bin/child2: src/collapse_spaces.c src/text.c src/io.c include/io.h include/text.h | bin
	$(CC) $(CPPFLAGS) $(CFLAGS) src/collapse_spaces.c src/text.c src/io.c -o $@

test: build
	python3 tests/test.py

clean:
	rm -f bin/parent bin/child1 bin/child2
