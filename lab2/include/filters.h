#ifndef FILTERS_H
#define FILTERS_H


typedef struct {
    double *ero_src;  
    double *ero_dst;  
    double *dil_src;  
    double *dil_dst;  
    int rows;         
    int cols;        
    int from;         
    int to;           
} ThreadData;


void erosion(double *src, double *dst, int rows, int cols, int from, int to);


void dilation(double *src, double *dst, int rows, int cols, int from, int to);


void step_parallel(double *ero_src, double *ero_dst,
                   double *dil_src, double *dil_dst,
                   int rows, int cols, int threads_count);

#endif
