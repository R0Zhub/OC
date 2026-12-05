#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "common.h"

static pid_t start_child(const char *path, const char *base)
{
    pid_t pid = fork();
    if (pid == 0) {
        char *args[3];
        args[0] = (char *)path;
        args[1] = (char *)base;
        args[2] = NULL;
        execv(path, args);
        _exit(127);
    }
    return pid;
}

static int check_child(pid_t *pid)
{
    int status;
    if (*pid > 0 && waitpid(*pid, &status, WNOHANG) == *pid) {
        *pid = 0;
        if (!(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
            return -1;
        }
    }
    return 0;
}

static int wait_result(sem_t *sp, pid_t *c1, pid_t *c2)
{
    struct timespec ts;

    while (1) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += 100000000;
        if (ts.tv_nsec >= 1000000000) {
            ts.tv_nsec -= 1000000000;
            ts.tv_sec += 1;
        }
        if (sem_timedwait(sp, &ts) == 0) {
            return 0;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno != ETIMEDOUT) {
            return -1;
        }
        if (check_child(c1) < 0 || check_child(c2) < 0) {
            return -1;
        }
    }
}

int main(void)
{
    char base[NAME_SIZE];
    char n_shm[NAME_SIZE];
    char n_s1[NAME_SIZE];
    char n_s2[NAME_SIZE];
    char n_sp[NAME_SIZE];
    shared_t *sh = NULL;
    sem_t *s1 = SEM_FAILED;
    sem_t *s2 = SEM_FAILED;
    sem_t *sp = SEM_FAILED;
    int fd = -1;
    int shm_created = 0;
    int s1_created = 0;
    int s2_created = 0;
    int sp_created = 0;
    pid_t c1 = -1;
    pid_t c2 = -1;
    int code = 0;

    make_base(base, getpid());
    make_name(n_shm, base, "_shm");
    make_name(n_s1, base, "_s1");
    make_name(n_s2, base, "_s2");
    make_name(n_sp, base, "_sp");

    fd = shm_open(n_shm, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) {
        print_err("parent: shm_open failed\n");
        return 1;
    }
    shm_created = 1;

    if (ftruncate(fd, sizeof(shared_t)) < 0) {
        print_err("parent: ftruncate failed\n");
        code = 1;
        goto cleanup;
    }

    {
        void *p = mmap(NULL, sizeof(shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (p == MAP_FAILED) {
            print_err("parent: mmap failed\n");
            code = 1;
            goto cleanup;
        }
        sh = (shared_t *)p;
    }
    close(fd);
    fd = -1;
    sh->len = 0;
    sh->end = 0;

    s1 = sem_open(n_s1, O_CREAT | O_EXCL, 0600, 0);
    if (s1 == SEM_FAILED) {
        print_err("parent: sem_open failed\n");
        code = 1;
        goto cleanup;
    }
    s1_created = 1;

    s2 = sem_open(n_s2, O_CREAT | O_EXCL, 0600, 0);
    if (s2 == SEM_FAILED) {
        print_err("parent: sem_open failed\n");
        code = 1;
        goto cleanup;
    }
    s2_created = 1;

    sp = sem_open(n_sp, O_CREAT | O_EXCL, 0600, 0);
    if (sp == SEM_FAILED) {
        print_err("parent: sem_open failed\n");
        code = 1;
        goto cleanup;
    }
    sp_created = 1;

    c1 = start_child("./child1", base);
    if (c1 < 0) {
        print_err("parent: fork failed\n");
        code = 1;
        goto cleanup;
    }
    c2 = start_child("./child2", base);
    if (c2 < 0) {
        print_err("parent: fork failed\n");
        code = 1;
        goto cleanup;
    }

    while (1) {
        int n = read(0, sh->data, BUF_SIZE);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            print_err("parent: read failed\n");
            code = 1;
            break;
        }
        if (n == 0) {
            sh->end = 1;
            sh->len = 0;
            sem_post(s1);
            if (wait_result(sp, &c1, &c2) < 0) {
                print_err("parent: child process failed\n");
                code = 1;
            }
            break;
        }
        sh->end = 0;
        sh->len = n;
        sem_post(s1);
        if (wait_result(sp, &c1, &c2) < 0) {
            print_err("parent: child process failed\n");
            code = 1;
            break;
        }
        if (write_all(1, sh->data, sh->len) < 0) {
            print_err("parent: write failed\n");
            code = 1;
            break;
        }
    }

cleanup:
    if (code != 0) {
        if (c1 > 0) {
            kill(c1, SIGTERM);
        }
        if (c2 > 0) {
            kill(c2, SIGTERM);
        }
    }
    if (c1 > 0) {
        waitpid(c1, NULL, 0);
    }
    if (c2 > 0) {
        waitpid(c2, NULL, 0);
    }
    if (fd >= 0) {
        close(fd);
    }
    if (sh != NULL) {
        munmap(sh, sizeof(shared_t));
    }
    if (s1 != SEM_FAILED) {
        sem_close(s1);
    }
    if (s2 != SEM_FAILED) {
        sem_close(s2);
    }
    if (sp != SEM_FAILED) {
        sem_close(sp);
    }
    if (s1_created) {
        sem_unlink(n_s1);
    }
    if (s2_created) {
        sem_unlink(n_s2);
    }
    if (sp_created) {
        sem_unlink(n_sp);
    }
    if (shm_created) {
        shm_unlink(n_shm);
    }
    return code;
}
