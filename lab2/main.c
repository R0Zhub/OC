#include <stdlib.h>
#include "filters.h"
#include "utils.h"

int main(int argc, char *argv[]) {
    if (argc != 5) {
        print_str("Запуск: ./lab2 <строки> <столбцы> <K> <потоки>\n");
        return 1;
    }

    int rows = atoi(argv[1]);           
    int cols = atoi(argv[2]);           
    int k = atoi(argv[3]);              
    int threads_count = atoi(argv[4]);  
    int i;

    
    double *matrix = create_matrix(rows, cols);
    
    double *ero = create_matrix(rows, cols);
    double *ero_tmp = create_matrix(rows, cols);
    
    double *dil = create_matrix(rows, cols);
    double *dil_tmp = create_matrix(rows, cols);
    double *tmp;

    double start, seq_time, par_time, speedup, efficiency;

    fill_matrix(matrix, rows, cols);

    
    copy_matrix(matrix, ero, rows, cols);
    copy_matrix(matrix, dil, rows, cols);

    start = get_time_ms();
    for (i = 0; i < k; i++) {
        erosion(ero, ero_tmp, rows, cols, 0, rows);
        dilation(dil, dil_tmp, rows, cols, 0, rows);

        
        
        tmp = ero;
        ero = ero_tmp;
        ero_tmp = tmp;

        tmp = dil;
        dil = dil_tmp;
        dil_tmp = tmp;
    }
    seq_time = get_time_ms() - start;

    
    copy_matrix(matrix, ero, rows, cols);
    copy_matrix(matrix, dil, rows, cols);

    start = get_time_ms();
    for (i = 0; i < k; i++) {
        step_parallel(ero, ero_tmp, dil, dil_tmp, rows, cols, threads_count);

        tmp = ero;
        ero = ero_tmp;
        ero_tmp = tmp;

        tmp = dil;
        dil = dil_tmp;
        dil_tmp = tmp;
    }
    par_time = get_time_ms() - start;

    speedup = seq_time / par_time;
    efficiency = speedup / threads_count;

    
    if (rows <= 10 && cols <= 10) {
        print_str("Исходная матрица:\n");
        print_matrix(matrix, rows, cols);
        print_str("Результат эрозии:\n");
        print_matrix(ero, rows, cols);
        print_str("Результат наращивания:\n");
        print_matrix(dil, rows, cols);
    }

    print_str("Размер матрицы: ");
    print_int(rows);
    print_str(" x ");
    print_int(cols);
    print_str("\nКоличество наложений K: ");
    print_int(k);
    print_str("\nКоличество потоков: ");
    print_int(threads_count);
    print_str("\nПоследовательная версия: ");
    print_double(seq_time);
    print_str(" мс\nПараллельная версия: ");
    print_double(par_time);
    print_str(" мс\nУскорение: ");
    print_double(speedup);
    print_str("\nЭффективность: ");
    print_double(efficiency);
    print_str("\n");

    free(matrix);
    free(ero);
    free(ero_tmp);
    free(dil);
    free(dil_tmp);
    return 0;
}
