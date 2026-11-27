#include <pthread.h>
#include <stdlib.h>
#include "filters.h"


void erosion(double *src, double *dst, int rows, int cols, int from, int to) {
    int i, j, di, dj;
    for (i = from; i < to; i++) {
        for (j = 0; j < cols; j++) {
            double min = src[i * cols + j];
            for (di = -1; di <= 1; di++) {
                for (dj = -1; dj <= 1; dj++) {
                    int ni = i + di;
                    int nj = j + dj;
                    
                    if (ni >= 0 && ni < rows && nj >= 0 && nj < cols) {
                        if (src[ni * cols + nj] < min) {
                            min = src[ni * cols + nj];
                        }
                    }
                }
            }
            dst[i * cols + j] = min;
        }
    }
}


void dilation(double *src, double *dst, int rows, int cols, int from, int to) {
    int i, j, di, dj;
    for (i = from; i < to; i++) {
        for (j = 0; j < cols; j++) {
            double max = src[i * cols + j];
            for (di = -1; di <= 1; di++) {
                for (dj = -1; dj <= 1; dj++) {
                    int ni = i + di;
                    int nj = j + dj;
                    
                    if (ni >= 0 && ni < rows && nj >= 0 && nj < cols) {
                        if (src[ni * cols + nj] > max) {
                            max = src[ni * cols + nj];
                        }
                    }
                }
            }
            dst[i * cols + j] = max;
        }
    }
}


void *thread_func(void *arg) {
    ThreadData *d = (ThreadData *)arg;
    erosion(d->ero_src, d->ero_dst, d->rows, d->cols, d->from, d->to);
    dilation(d->dil_src, d->dil_dst, d->rows, d->cols, d->from, d->to);
    return NULL;
}


void step_parallel(double *ero_src, double *ero_dst,
                   double *dil_src, double *dil_dst,
                   int rows, int cols, int threads_count) {
    pthread_t *threads = malloc(threads_count * sizeof(pthread_t));
    ThreadData *data = malloc(threads_count * sizeof(ThreadData));
    int i;

    
    for (i = 0; i < threads_count; i++) {
        data[i].ero_src = ero_src;
        data[i].ero_dst = ero_dst;
        data[i].dil_src = dil_src;
        data[i].dil_dst = dil_dst;
        data[i].rows = rows;
        data[i].cols = cols;
        data[i].from = i * rows / threads_count;
        data[i].to = (i + 1) * rows / threads_count;
        pthread_create(&threads[i], NULL, thread_func, &data[i]);
    }

    
    for (i = 0; i < threads_count; i++) {
        pthread_join(threads[i], NULL);
    }

    free(threads);
    free(data);
}
