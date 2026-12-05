CC = gcc
CFLAGS = -std=gnu11 -Wall -Wextra -Iinclude
LIBS = -pthread -lrt

all: parent child1 child2

parent: main.c src/util.c include/common.h
	$(CC) $(CFLAGS) main.c src/util.c -o parent $(LIBS)

child1: src/child1.c src/util.c include/common.h
	$(CC) $(CFLAGS) src/child1.c src/util.c -o child1 $(LIBS)

child2: src/child2.c src/util.c include/common.h
	$(CC) $(CFLAGS) src/child2.c src/util.c -o child2 $(LIBS)

clean:
	rm -f parent child1 child2
