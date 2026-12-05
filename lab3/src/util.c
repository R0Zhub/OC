#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "common.h"

int str_len(const char *s)
{
    int n = 0;
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

void print_err(const char *msg)
{
    write(2, msg, str_len(msg));
}

int write_all(int fd, const char *buf, int n)
{
    int done = 0;
    while (done < n) {
        int w = write(fd, buf + done, n - done);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        done += w;
    }
    return 0;
}

void make_base(char *out, int pid)
{
    const char *prefix = "/lab3_";
    char digits[16];
    int count = 0;
    int i = 0;
    int j;

    while (prefix[i] != '\0') {
        out[i] = prefix[i];
        i++;
    }
    if (pid == 0) {
        digits[count++] = '0';
    }
    while (pid > 0) {
        digits[count++] = '0' + pid % 10;
        pid = pid / 10;
    }
    for (j = count - 1; j >= 0; j--) {
        out[i++] = digits[j];
    }
    out[i] = '\0';
}

void make_name(char *out, const char *base, const char *suffix)
{
    int i = 0;
    int j = 0;
    while (base[i] != '\0') {
        out[i] = base[i];
        i++;
    }
    while (suffix[j] != '\0') {
        out[i++] = suffix[j++];
    }
    out[i] = '\0';
}

int wait_sem(sem_t *s)
{
    while (sem_wait(s) < 0) {
        if (errno != EINTR) {
            return -1;
        }
    }
    return 0;
}

shared_t *open_shared(const char *base)
{
    char name[NAME_SIZE];
    int fd;
    void *p;

    make_name(name, base, "_shm");
    fd = shm_open(name, O_RDWR, 0600);
    if (fd < 0) {
        return NULL;
    }
    p = mmap(NULL, sizeof(shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) {
        return NULL;
    }
    return (shared_t *)p;
}
