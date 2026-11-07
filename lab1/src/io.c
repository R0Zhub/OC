#include "io.h"

#include <errno.h>
#include <unistd.h>

volatile sig_atomic_t stopped = 0;

int write_all(int fd, const void *buffer, size_t size) {
    const unsigned char *bytes = buffer;
    size_t written = 0;

    while (written < size) {
        if (stopped) { errno = EINTR; return -1; }
        ssize_t count = write(fd, bytes + written, size - written);
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (count == 0) {
            errno = EIO;
            return -1;
        }
        written += (size_t)count;
    }
    return 0;
}

void print_error(const char *message) {
    size_t length = 0;
    while (message[length] != '\0') {
        ++length;
    }
    (void)write_all(STDERR_FILENO, message, length);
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
    print_error(operation);
    print_error(" (errno=");
    while (count > 0U) {
        --count;
        (void)write_all(STDERR_FILENO, &digits[count], 1);
    }
    print_error(")\n");
}
