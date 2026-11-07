#include "io.h"
#include "text.h"
#include <errno.h>
#include <unistd.h>

int main(void) {
    unsigned char input[BUFFER_SIZE], output[BUFFER_SIZE + 2];
    int previous_space = 0;
    for (;;) {
        ssize_t count = read(STDIN_FILENO, input, sizeof(input));
        if (count < 0) {
            if (errno == EINTR) continue;
            report_errno("child2: read");
            return 1;
        }
        size_t used = collapse_spaces(input, (size_t)count, output, &previous_space);
        if (write_all(STDOUT_FILENO, output, used) < 0) {
            report_errno("child2: write");
            return 1;
        }
        if (count == 0) break;
    }
    return 0;
}
