#ifndef COMMON_H
#define COMMON_H

#include <semaphore.h>

#define BUF_SIZE 4096
#define NAME_SIZE 64

typedef struct {
    int len;
    int end;
    char data[BUF_SIZE];
} shared_t;

int str_len(const char *s);
void print_err(const char *msg);
int write_all(int fd, const char *buf, int n);
void make_base(char *out, int pid);
void make_name(char *out, const char *base, const char *suffix);
int wait_sem(sem_t *s);
shared_t *open_shared(const char *base);

#endif
