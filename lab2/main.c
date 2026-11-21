#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE
#include "lab.h"

#include <sched.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

static double elapsed_ms(const struct timespec *a, const struct timespec *b) {
    return (double)(b->tv_sec - a->tv_sec) * 1000.0 +
           (double)(b->tv_nsec - a->tv_nsec) / 1000000.0;
}

static int time_now(struct timespec *time) {
    return clock_gettime(CLOCK_MONOTONIC, time);
}

static int append_path(char *out, size_t capacity, const char *prefix,
                       const char *suffix) {
    size_t used = 0;
    for (const char *p = prefix; *p; ++p) {
        if (used + 1 >= capacity) return -1;
        out[used++] = *p;
    }
    for (const char *p = suffix; *p; ++p) {
        if (used + 1 >= capacity) return -1;
        out[used++] = *p;
    }
    out[used] = '\0';
    return 0;
}

static int compare_arrays(const double *a, const double *b, size_t n) {
    for (size_t i = 0; i < n; ++i) if (a[i] != b[i]) return -1;
    return 0;
}

static void show_usage(void) {
    put_text(STDERR_FILENO,
        "Usage: ./bin/lab2 -n ROWS -m COLS -w ODD_WINDOW -k REPEATS -t THREADS\n"
        "       [ -i INPUT_FILE ] [ -o OUTPUT_PREFIX ]\n"
        "-i input file contains exactly ROWS*COLS finite decimal numbers.\n"
        "Without -i a deterministic matrix is generated. -t 0 runs sequential only.\n"
        "-o writes OUTPUT_PREFIX_erosion.txt and OUTPUT_PREFIX_dilation.txt.\n");
}

int main(int argc, char **argv) {
    struct sigaction action = {0};
    action.sa_handler = SIG_IGN;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGPIPE, &action, NULL) < 0) return 1;
    Options opt;
    if (parse_options(argc, argv, &opt) != 0) {
        show_usage();
        return 2;
    }
    size_t cells = opt.rows * opt.cols;
    size_t bytes = cells * sizeof(double);
    double *matrix[9] = {0};
    size_t buffers = opt.threads > 0 ? 9 : 5;
    for (size_t i = 0; i < buffers; ++i) {
        matrix[i] = map_bytes(bytes);
        if (matrix[i] == NULL) {
            put_error("mmap allocation failed");
            for (size_t j = 0; j < 9; ++j) unmap_bytes(matrix[j], bytes);
            return 1;
        }
    }
    if (opt.generate) generate_matrix(matrix[0], opt.rows, opt.cols);
    else if (read_matrix(opt.input_path, matrix[0], opt.rows, opt.cols) != 0) {
        put_error("cannot parse input matrix (check file and dimensions)");
        for (size_t i = 0; i < 9; ++i) unmap_bytes(matrix[i], bytes);
        return 1;
    }

    double *seq_er = NULL, *seq_di = NULL;
    double *par_er = NULL, *par_di = NULL;
    struct timespec t0, t1, t2, t3;
    int success = time_now(&t0) == 0;
    if (success) success = run_filter(matrix[0], matrix[1], matrix[2],
        opt.rows, opt.cols, opt.window / 2, opt.repeats, 0, 0, &seq_er) == 0;
    if (success) success = run_filter(matrix[0], matrix[3], matrix[4],
        opt.rows, opt.cols, opt.window / 2, opt.repeats, 0, 1, &seq_di) == 0;
    if (success) success = time_now(&t1) == 0;
    if (!success) {
        put_error("sequential calculation failed");
        for (size_t i = 0; i < 9; ++i) unmap_bytes(matrix[i], bytes);
        return 1;
    }
    double seq_ms = elapsed_ms(&t0, &t1);
    double par_ms = 0.0;
    int same = 1;
    if (opt.threads > 0) {
        success = time_now(&t2) == 0;
        if (success) success = run_filter(matrix[0], matrix[5], matrix[6],
            opt.rows, opt.cols, opt.window / 2, opt.repeats, opt.threads, 0, &par_er) == 0;
        if (success) success = run_filter(matrix[0], matrix[7], matrix[8],
            opt.rows, opt.cols, opt.window / 2, opt.repeats, opt.threads, 1, &par_di) == 0;
        if (success) success = time_now(&t3) == 0;
        if (!success) {
            put_error("pthread_create/pthread_join or clock failed");
            for (size_t i = 0; i < 9; ++i) unmap_bytes(matrix[i], bytes);
            return 1;
        }
        par_ms = elapsed_ms(&t2, &t3);
        same = compare_arrays(seq_er, par_er, cells) == 0 &&
               compare_arrays(seq_di, par_di, cells) == 0;
    }
    if (!same) {
        put_error("parallel output does not match sequential output");
        for (size_t i = 0; i < 9; ++i) unmap_bytes(matrix[i], bytes);
        return 1;
    }
    if (opt.save_results) {
        char path[4096];
        const double *er = opt.threads > 0 ? par_er : seq_er;
        const double *di = opt.threads > 0 ? par_di : seq_di;
        if (append_path(path, sizeof(path), opt.output_prefix, "_erosion.txt") != 0 ||
            write_matrix(path, er, opt.rows, opt.cols) != 0 ||
            append_path(path, sizeof(path), opt.output_prefix, "_dilation.txt") != 0 ||
            write_matrix(path, di, opt.rows, opt.cols) != 0) {
            put_error("cannot write output matrix file");
            for (size_t i = 0; i < 9; ++i) unmap_bytes(matrix[i], bytes);
            return 1;
        }
    }
    cpu_set_t available;
    int cpus = sched_getaffinity(0, sizeof(available), &available) == 0
                   ? CPU_COUNT(&available) : 0;
    put_text(STDOUT_FILENO, "rows="); put_unsigned(STDOUT_FILENO, opt.rows);
    put_text(STDOUT_FILENO, " cols="); put_unsigned(STDOUT_FILENO, opt.cols);
    put_text(STDOUT_FILENO, " window="); put_unsigned(STDOUT_FILENO, opt.window);
    put_text(STDOUT_FILENO, " repeats="); put_unsigned(STDOUT_FILENO, opt.repeats);
    put_text(STDOUT_FILENO, " available_cpus="); put_unsigned(STDOUT_FILENO, (uint64_t)cpus);
    put_text(STDOUT_FILENO, "\nthreads="); put_unsigned(STDOUT_FILENO, opt.threads);
    put_text(STDOUT_FILENO, "\nsequential_ms="); put_decimal(STDOUT_FILENO, seq_ms);
    if (opt.threads > 0) {
        put_text(STDOUT_FILENO, "\nparallel_ms="); put_decimal(STDOUT_FILENO, par_ms);
        put_text(STDOUT_FILENO, "\nspeedup=");
        put_decimal(STDOUT_FILENO, par_ms > 0 ? seq_ms / par_ms : 0);
        put_text(STDOUT_FILENO, "\nefficiency=");
        put_decimal(STDOUT_FILENO, par_ms > 0 ? seq_ms / par_ms / (double)opt.threads : 0);
        put_text(STDOUT_FILENO, "\nverification=PASS");
    }
    put_text(STDOUT_FILENO, "\n");
    for (size_t i = 0; i < 9; ++i) unmap_bytes(matrix[i], bytes);
    return output_status() == 0 ? 0 : 1;
}
