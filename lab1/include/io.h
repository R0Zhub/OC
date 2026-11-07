#ifndef LAB1_IO_H
#define LAB1_IO_H

#include <stddef.h>
#include <signal.h>
extern volatile sig_atomic_t stopped;
void report_errno(const char *operation);

#define BUFFER_SIZE 8192

/* Учитывает частичную запись и EINTR. */
int write_all(int fd, const void *buffer, size_t size);

/* Сообщение в stderr через write. */
void print_error(const char *message);

#endif
