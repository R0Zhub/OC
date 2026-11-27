#include <unistd.h>
#include <stdlib.h>
#include <time.h>
#include "utils.h"


void print_str(char *s) {
    int len = 0;
    while (s[len] != '\0') {
        len++;
    }
    write(1, s, len);  
}


void print_int(int x) {
    char buf[20];
    int i = 0;

    if (x == 0) {
        print_str("0");
        return;
    }

    
    while (x > 0) {
        buf[i] = '0' + x % 10;
        x = x / 10;
        i++;
    }

    
    while (i > 0) {
        i--;
        write(1, &buf[i], 1);
    }
}


void print_double(double x) {
    int whole;
    int frac;

    x = x + 0.0005;                    
    whole = (int)x;                    
    frac = (int)((x - whole) * 1000);  

    print_int(whole);
    print_str(".");
    if (frac < 100) {
        print_str("0");
    }
    if (frac < 10) {
        print_str("0");
    }
    print_int(frac);
}


void print_matrix(double *m, int rows, int cols) {
    int i, j;
    for (i = 0; i < rows; i++) {
        for (j = 0; j < cols; j++) {
            print_double(m[i * cols + j]);
            print_str("\t");
        }
        print_str("\n");
    }
}


double *create_matrix(int rows, int cols) {
    double *m = malloc(rows * cols * sizeof(double));
    int i;
    for (i = 0; i < rows * cols; i++) {
        m[i] = 0;
    }
    return m;
}


void fill_matrix(double *m, int rows, int cols) {
    int i;
    for (i = 0; i < rows * cols; i++) {
        m[i] = (rand() % 100000) / 1000.0;
    }
}


void copy_matrix(double *from, double *to, int rows, int cols) {
    int i;
    for (i = 0; i < rows * cols; i++) {
        to[i] = from[i];
    }
}


double get_time_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1000000.0;
}
