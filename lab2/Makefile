CC = gcc
CFLAGS = -Wall -Wextra -Iinclude

lab2: main.c src/filters.c src/utils.c include/filters.h include/utils.h
	$(CC) $(CFLAGS) main.c src/filters.c src/utils.c -o lab2 -pthread

clean:
	rm -f lab2
