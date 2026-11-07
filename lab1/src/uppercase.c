#include "io.h"
#include "text.h"
#include <errno.h>
#include <unistd.h>

int main(void) {
    unsigned char input[BUFFER_SIZE], output[BUFFER_SIZE + 2];
    unsigned char pending = 0;
    for (;;) {
        ssize_t count = read(STDIN_FILENO, input, sizeof(input));
        if (count < 0) {
            if (errno == EINTR) continue;
            report_errno("child1: read");
            return 1;
        }
        size_t used = uppercase(input, (size_t)count, output, &pending, count == 0);
        if (write_all(STDOUT_FILENO, output, used) < 0) {
            report_errno("child1: write");
            return 1;
        }
        if (count == 0) break;
    }
    return 0;
}
