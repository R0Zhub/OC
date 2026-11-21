#include "common.h"

#include <errno.h>
#include <unistd.h>

volatile sig_atomic_t stopped = 0;

size_t str_length(const char *text) {
    size_t count = 0;
    while (text[count] != '\0') {
        ++count;
    }
    return count;
}

int write_all(int fd, const void *buffer, size_t length) {
    const unsigned char *bytes = buffer;
    size_t offset = 0;
    while (offset != length) {
        if (stopped) { errno = EINTR; return -1; }
        ssize_t written = write(fd, bytes + offset, length - offset);
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            return -1;
        }
        offset += (size_t)written;
    }
    return 0;
}

void report_error(const char *message) {
    (void)write_all(STDERR_FILENO, message, str_length(message));
}

void report_errno(const char *operation) {
    int code = errno;
    char digits[16];
    size_t count = 0;
    unsigned int value = (unsigned int)code;
    do {
        digits[count++] = (char)('0' + value % 10U);
        value /= 10U;
    } while (value != 0U);
    report_error(operation);
    report_error(" (errno=");
    while (count > 0U) {
        --count;
        (void)write_all(STDERR_FILENO, &digits[count], 1);
    }
    report_error(")\n");
}
