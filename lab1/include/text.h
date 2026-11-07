#ifndef TEXT_H
#define TEXT_H
#include <stddef.h>

/* Состояние сохраняется между порциями, а не между строками. */
size_t uppercase(const unsigned char *src, size_t size, unsigned char *dst,
                 unsigned char *pending, int eof);
size_t collapse_spaces(const unsigned char *src, size_t size,
                       unsigned char *dst, int *previous_space);
#endif
