#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#include "lab.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <float.h>
#include <sys/mman.h>
#include <unistd.h>

static size_t text_length(const char *str) {
    size_t n = 0;
    while (str[n] != '\0') ++n;
    return n;
}

static int write_all(int fd, const char *data, size_t count) {
    while (count > 0) {
        ssize_t n = write(fd, data, count);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        data += (size_t)n;
        count -= (size_t)n;
    }
    return 0;
}

static int output_failed = 0;

int output_status(void) { return output_failed ? -1 : 0; }

void put_text(int fd, const char *str) {
    if (write_all(fd, str, text_length(str)) < 0) output_failed = 1;
}

void put_error(const char *message) {
    put_text(STDERR_FILENO, "Error: ");
    put_text(STDERR_FILENO, message);
    put_text(STDERR_FILENO, "\n");
}

static size_t unsigned_to_chars(char *out, uint64_t number) {
    char rev[32];
    size_t i = 0;
    do {
        rev[i++] = (char)('0' + number % 10u);
        number /= 10u;
    } while (number != 0u);
    for (size_t j = 0; j < i; ++j) out[j] = rev[i - 1 - j];
    return i;
}

void put_unsigned(int fd, uint64_t number) {
    char buffer[32];
    size_t n = unsigned_to_chars(buffer, number);
    if (write_all(fd, buffer, n) < 0) output_failed = 1;
}

static size_t decimal_to_chars(char *dst, double value) {
    if (value == 0.0) { dst[0] = '0'; return 1; }
    size_t pos = 0;
    long double scaled = value;
    if (scaled < 0) { dst[pos++] = '-'; scaled = -scaled; }
    int exponent = 0;
    while (scaled >= 10) { scaled /= 10; ++exponent; }
    while (scaled < 1) { scaled *= 10; --exponent; }
    int digit[17];
    for (int i = 0; i < 17; ++i) {
        digit[i] = (int)scaled;
        scaled = (scaled - digit[i]) * 10;
    }
    if (scaled >= 5) {
        int i = 16;
        while (i >= 0 && digit[i] == 9) digit[i--] = 0;
        if (i < 0) { digit[0] = 1; ++exponent; }
        else ++digit[i];
    }
    dst[pos++] = (char)('0' + digit[0]);
    dst[pos++] = '.';
    for (int i = 1; i < 17; ++i) dst[pos++] = (char)('0' + digit[i]);
    dst[pos++] = 'e';
    dst[pos++] = exponent < 0 ? '-' : '+';
    unsigned int power = (unsigned int)(exponent < 0 ? -exponent : exponent);
    pos += unsigned_to_chars(dst + pos, power);
    return pos;
}

void put_decimal(int fd, double value) {
    char buffer[64];
    if (write_all(fd, buffer, decimal_to_chars(buffer, value)) < 0)
        output_failed = 1;
}

void *map_bytes(size_t size) {
    if (size == 0) return NULL;
    void *ptr = mmap(NULL, size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return ptr == MAP_FAILED ? NULL : ptr;
}

void unmap_bytes(void *ptr, size_t size) {
    if (ptr != NULL && size > 0) (void)munmap(ptr, size);
}

static int parse_size(const char *value, size_t *out) {
    size_t number = 0;
    if (!value || !*value) return -1;
    for (const char *p = value; *p; ++p) {
        if (*p < '0' || *p > '9') return -1;
        size_t digit = (size_t)(*p - '0');
        if (number > (SIZE_MAX - digit) / 10) return -1;
        number = number * 10 + digit;
    }
    *out = number;
    return 0;
}

int parse_options(int argc, char **argv, Options *opt) {
    *opt = (Options){ .rows = 512, .cols = 512, .window = 5,
                      .repeats = 2, .threads = 4,
                      .input_path = NULL, .output_prefix = NULL,
                      .generate = 1, .save_results = 0 };
    for (int i = 1; i < argc; ++i) {
        if ((i + 1) >= argc) return -1;
        const char *arg = argv[i];
        const char *val = argv[++i];
        if (arg[0] != '-' || arg[1] == '\0' || arg[2] != '\0') return -1;
        size_t parsed;
        switch (arg[1]) {
            case 'n': if (parse_size(val, &parsed)) return -1; opt->rows = parsed; break;
            case 'm': if (parse_size(val, &parsed)) return -1; opt->cols = parsed; break;
            case 'w': if (parse_size(val, &parsed)) return -1; opt->window = parsed; break;
            case 'k': if (parse_size(val, &parsed)) return -1; opt->repeats = parsed; break;
            case 't': if (parse_size(val, &parsed)) return -1; opt->threads = parsed; break;
            case 'i': opt->input_path = val; opt->generate = 0; break;
            case 'o': opt->output_prefix = val; opt->save_results = 1; break;
            default: return -1;
        }
    }
    if (opt->rows == 0 || opt->cols == 0 || opt->repeats == 0 ||
        opt->window == 0 || opt->window % 2 == 0 ||
        opt->rows > SIZE_MAX / opt->cols ||
        opt->rows * opt->cols > SIZE_MAX / sizeof(double) ||
        opt->threads > 4096) return -1;
    return 0;
}

typedef struct {
    int fd;
    char bytes[8192];
    size_t pos, end;
} Reader;

static int next_char(Reader *reader) {
    if (reader->pos == reader->end) {
        ssize_t n;
        do { n = read(reader->fd, reader->bytes, sizeof(reader->bytes)); }
        while (n < 0 && errno == EINTR);
        if (n <= 0) return n == 0 ? -1 : -2;
        reader->pos = 0;
        reader->end = (size_t)n;
    }
    return (unsigned char)reader->bytes[reader->pos++];
}

static int whitespace(int ch) {
    return ch == ' ' || ch == '\n' || ch == '\t' || ch == '\r' ||
           ch == '\v' || ch == '\f';
}

static int next_number(Reader *reader, double *value) {
    int ch;
    do { ch = next_char(reader); } while (whitespace(ch));
    if (ch < 0) return ch == -1 ? 0 : -1;
    int negative = 0, any = 0, significant = 0, fractional = 0;
    int point = 0, length = 0;
    long double acc = 0;
    if (ch == '+' || ch == '-') {
        negative = ch == '-';
        ch = next_char(reader);
    }
    while ((ch >= '0' && ch <= '9') || ch == '.') {
        if (++length > 128) return -1;
        if (ch == '.') {
            if (point) return -1;
            point = 1;
        } else {
            any = 1;
            if (significant || ch != '0') {
                if (++significant > 19) return -1;
            }
            acc = acc * 10 + (ch - '0');
            if (point) ++fractional;
        }
        ch = next_char(reader);
    }
    if (!any) return -1;
    int exponent = 0, exp_negative = 0;
    if (ch == 'e' || ch == 'E') {
        ch = next_char(reader);
        if (ch == '+' || ch == '-') {
            exp_negative = ch == '-';
            ch = next_char(reader);
        }
        if (ch < '0' || ch > '9') return -1;
        while (ch >= '0' && ch <= '9') {
            if (++length > 128) return -1;
            exponent = exponent * 10 + (ch - '0');
            if (exponent > 400) return -1;
            ch = next_char(reader);
        }
    }
    if (ch == -2 || (ch != -1 && !whitespace(ch))) return -1;
    exponent = (exp_negative ? -exponent : exponent) - fractional;
    while (exponent > 0) { acc *= 10; --exponent; }
    while (exponent < 0) { acc /= 10; ++exponent; }
    if (acc > DBL_MAX) return -1;
    double result = (double)acc;
    if (acc != 0 && result == 0) return -1;
    *value = negative ? -result : result;
    return 1;
}

int read_matrix(const char *path, double *matrix, size_t rows, size_t cols) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    Reader r = { .fd = fd, .pos = 0, .end = 0 };
    
    int ok = 1;
    for (size_t i = 0; i < rows * cols; ++i) {
        if (next_number(&r, &matrix[i]) != 1) { ok = 0; break; }
    }
    double extra;
    if (ok && next_number(&r, &extra) != 0) ok = 0;
    if (close(fd) != 0) ok = 0;
    return ok ? 0 : -1;
}

void generate_matrix(double *matrix, size_t rows, size_t cols) {
    uint32_t state = 123456789u;
    for (size_t i = 0; i < rows * cols; ++i) {
        state = state * 1664525u + 1013904223u;
        matrix[i] = (double)((int)(state % 20001u) - 10000) / 100.0;
    }
}

int write_matrix(const char *path, const double *matrix, size_t rows, size_t cols) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;
    char buffer[8192];
    size_t len = 0;
    int ok = 1;
    for (size_t r = 0; r < rows && ok; ++r) {
        for (size_t c = 0; c < cols && ok; ++c) {
            char digits[64];
            size_t count = decimal_to_chars(digits, matrix[r * cols + c]);
            if (len + count + 1 > sizeof(buffer)) {
                if (write_all(fd, buffer, len) != 0) ok = 0;
                len = 0;
            }
            if (ok) {
                for (size_t i = 0; i < count; ++i) buffer[len++] = digits[i];
                buffer[len++] = (c + 1 == cols) ? '\n' : ' ';
            }
        }
    }
    if (ok && len > 0 && write_all(fd, buffer, len) != 0) ok = 0;
    if (close(fd) != 0) ok = 0;
    return ok ? 0 : -1;
}
