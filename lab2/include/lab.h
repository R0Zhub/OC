#ifndef LAB_H
#define LAB_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    size_t rows;
    size_t cols;
    size_t window;
    size_t repeats;
    size_t threads;
    const char *input_path;
    const char *output_prefix;
    int generate;
    int save_results;
} Options;

typedef struct {
    const double *input;
    double *output;
    size_t rows;
    size_t cols;
    size_t radius;
    size_t from_row;
    size_t to_row;
    int dilation;
} Work;

int parse_options(int argc, char **argv, Options *opt);
int read_matrix(const char *path, double *matrix, size_t rows, size_t cols);
void generate_matrix(double *matrix, size_t rows, size_t cols);
int write_matrix(const char *path, const double *matrix, size_t rows, size_t cols);
int output_status(void);
void put_text(int fd, const char *str);
void put_unsigned(int fd, uint64_t value);
void put_decimal(int fd, double value);
void put_error(const char *message);
void transform_rows(const Work *work);
int run_filter(const double *input, double *a, double *b,
               size_t rows, size_t cols, size_t radius,
               size_t repeats, size_t threads, int dilation,
               double **result);
void *map_bytes(size_t size);
void unmap_bytes(void *ptr, size_t size);

#endif
