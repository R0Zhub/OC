#include "text.h"

/* ASCII a-z и русские а-я/ё в UTF-8; остальные байты сохраняются. */
size_t uppercase(const unsigned char *source, size_t count,
                        unsigned char *output, unsigned char *pending, int end) {
    size_t used = 0;
    for (size_t i = 0; i < count; ++i) {
        unsigned char ch = source[i];
        if (*pending != 0U) {
            if (ch >= 0x80U && ch <= 0xBFU) {
                if (*pending == 0xD0U && ch >= 0xB0U && ch <= 0xBFU) {
                    output[used++] = 0xD0U;
                    output[used++] = (unsigned char)(ch - 0x20U);
                } else if (*pending == 0xD1U && ch >= 0x80U && ch <= 0x8FU) {
                    output[used++] = 0xD0U;
                    output[used++] = (unsigned char)(ch + 0x20U);
                } else if (*pending == 0xD1U && ch == 0x91U) {
                    output[used++] = 0xD0U;
                    output[used++] = 0x81U;
                } else {
                    output[used++] = *pending;
                    output[used++] = ch;
                }
                *pending = 0U;
                continue;
            }
            output[used++] = *pending;
            *pending = 0U;
        }
        if (ch == 0xD0U || ch == 0xD1U) {
            *pending = ch;
        } else if (ch >= (unsigned char)'a' && ch <= (unsigned char)'z') {
            output[used++] = (unsigned char)(ch - (unsigned char)'a' + (unsigned char)'A');
        } else {
            output[used++] = ch;
        }
    }
    if (end && *pending != 0U) {
        output[used++] = *pending;
        *pending = 0U;
    }
    return used;
}

size_t collapse_spaces(const unsigned char *src, size_t size,
                       unsigned char *dst, int *previous_space) {
    size_t used = 0;
    for (size_t i = 0; i < size; ++i) {
        if (src[i] != ' ' || !*previous_space) {
            dst[used++] = src[i];
        }
        *previous_space = (src[i] == ' ');
    }
    return used;
}
