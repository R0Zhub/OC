#include "lab.h"
#include <pthread.h>
#include <errno.h>
#include <unistd.h>
#include <stddef.h>

void transform_rows(const Work *work) {
    for (size_t row = work->from_row; row < work->to_row; ++row) {
        size_t top = row > work->radius ? row - work->radius : 0;
        size_t bottom = work->radius >= work->rows - 1 - row
                            ? work->rows - 1 : row + work->radius;
        for (size_t col = 0; col < work->cols; ++col) {
            size_t left = col > work->radius ? col - work->radius : 0;
            size_t right = work->radius >= work->cols - 1 - col
                               ? work->cols - 1 : col + work->radius;
            double selected = work->input[row * work->cols + col];
            for (size_t r = top; r <= bottom; ++r) {
                for (size_t c = left; c <= right; ++c) {
                    double candidate = work->input[r * work->cols + c];
                    if (work->dilation) {
                        if (candidate > selected) selected = candidate;
                    } else if (candidate < selected) selected = candidate;
                }
            }
            work->output[row * work->cols + col] = selected;
        }
    }
}

static void *thread_main(void *argument) {
    transform_rows((const Work *)argument);
    return NULL;
}

int run_filter(const double *input, double *a, double *b,
               size_t rows, size_t cols, size_t radius,
               size_t repeats, size_t threads, int dilation,
               double **result) {
    pthread_t *handles = NULL;
    Work *jobs = NULL;
    size_t handles_bytes = threads * sizeof(pthread_t);
    size_t jobs_bytes = threads * sizeof(Work);
    if (threads > 0) {
        handles = map_bytes(handles_bytes);
        jobs = map_bytes(jobs_bytes);
        if (!handles || !jobs) {
            unmap_bytes(handles, handles_bytes);
            unmap_bytes(jobs, jobs_bytes);
            return -1;
        }
    }
    const double *src = input;
    for (size_t iteration = 0; iteration < repeats; ++iteration) {
        double *dst = iteration % 2 == 0 ? a : b;
        if (threads == 0) {
            Work work = {src, dst, rows, cols, radius, 0, rows, dilation};
            transform_rows(&work);
        } else {
            size_t launched = 0;
            for (size_t i = 0; i < threads; ++i) {
                jobs[i] = (Work){src, dst, rows, cols, radius,
                                 i * rows / threads,
                                 (i + 1) * rows / threads, dilation};
                int code = pthread_create(&handles[i], NULL, thread_main, &jobs[i]);
                if (code != 0) { errno = code; break; }
                ++launched;
            }
            int failed = launched != threads;
            for (size_t i = 0; i < launched; ++i) {
                if (pthread_join(handles[i], NULL) != 0) {
                    
                    put_error("pthread_join failed");
                    _exit(1);
                }
            }
            if (failed) {
                unmap_bytes(handles, handles_bytes);
                unmap_bytes(jobs, jobs_bytes);
                return -1;
            }
        }
        src = dst;
    }
    *result = (double *)src;
    unmap_bytes(handles, handles_bytes);
    unmap_bytes(jobs, jobs_bytes);
    return 0;
}
