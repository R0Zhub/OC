#ifndef LAB3_COMMON_H
#define LAB3_COMMON_H

#include <stddef.h>
#include <signal.h>
extern volatile sig_atomic_t stopped;

#define PACKET_CAPACITY 4096U

int write_all(int fd, const void *buffer, size_t length);
void report_error(const char *message);
void report_errno(const char *operation);
size_t str_length(const char *text);

#endif
