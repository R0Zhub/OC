#ifndef UTILS_H
#define UTILS_H


void print_str(char *s);


void print_int(int x);


void print_double(double x);


void print_matrix(double *m, int rows, int cols);


double *create_matrix(int rows, int cols);


void fill_matrix(double *m, int rows, int cols);


void copy_matrix(double *from, double *to, int rows, int cols);


double get_time_ms();

#endif
