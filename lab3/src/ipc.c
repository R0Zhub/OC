#define _POSIX_C_SOURCE 200809L

#include "ipc.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int append_text(char *output, size_t *used, size_t capacity, const char *text) {
    for (size_t i = 0; text[i] != '\0'; ++i) {
        if (*used + 1U >= capacity) {
            return -1;
        }
        output[(*used)++] = text[i];
    }
    output[*used] = '\0';
    return 0;
}

static int append_number(char *output, size_t *used, size_t capacity, uint64_t number) {
    char reversed[32];
    size_t count = 0;
    do {
        reversed[count++] = (char)('0' + (number % UINT64_C(10)));
        number /= UINT64_C(10);
    } while (number != UINT64_C(0));
    while (count > 0U) {
        --count;
        if (*used + 1U >= capacity) {
            return -1;
        }
        output[(*used)++] = reversed[count];
    }
    output[*used] = '\0';
    return 0;
}

static int build_name(char *output, size_t capacity, const char *prefix,
                      const char *suffix, unsigned int index) {
    size_t used = 0;
    output[0] = '\0';
    if (append_text(output, &used, capacity, prefix) != 0 ||
        append_text(output, &used, capacity, suffix) != 0) {
        return -1;
    }
    if (index < PIPELINE_STAGES && append_number(output, &used, capacity, index) != 0) {
        return -1;
    }
    return 0;
}

int make_unique_prefix(char *output, size_t capacity) {
    struct timespec now;
    size_t used = 0;
    if (clock_gettime(CLOCK_REALTIME, &now) != 0 || capacity == 0U) {
        return -1;
    }
    output[0] = '\0';
    if (append_text(output, &used, capacity, "/oslab3_") != 0 ||
        append_number(output, &used, capacity, (uint64_t)getuid()) != 0 ||
        append_text(output, &used, capacity, "_") != 0 ||
        append_number(output, &used, capacity, (uint64_t)getpid()) != 0 ||
        append_text(output, &used, capacity, "_") != 0 ||
        append_number(output, &used, capacity, (uint64_t)now.tv_nsec) != 0) {
        return -1;
    }
    return 0;
}

int ipc_init(Ipc *ipc, const char *prefix) {
    *ipc = (Ipc){.fd = -1, .shared = MAP_FAILED};
    for (unsigned int i = 0; i < PIPELINE_STAGES; ++i) {
        ipc->empty[i] = SEM_FAILED;
        ipc->ready[i] = SEM_FAILED;
    }
    if (prefix[0] != '/') {
        errno = EINVAL;
        return -1;
    }
    if (build_name(ipc->shm_name, sizeof(ipc->shm_name), prefix, "_memory", PIPELINE_STAGES) != 0) {
        return -1;
    }
    for (unsigned int i = 0; i < PIPELINE_STAGES; ++i) {
        if (build_name(ipc->empty_name[i], sizeof(ipc->empty_name[i]), prefix, "_empty", i) != 0 ||
            build_name(ipc->ready_name[i], sizeof(ipc->ready_name[i]), prefix, "_ready", i) != 0) {
            return -1;
        }
    }
    return 0;
}

int ipc_create(Ipc *ipc) {
    ipc->fd = shm_open(ipc->shm_name, O_CREAT | O_EXCL | O_RDWR, S_IRUSR | S_IWUSR);
    if (ipc->fd < 0) {
        return -1;
    }
    ipc->shm_owned = 1;
    if (ftruncate(ipc->fd, (off_t)sizeof(SharedMemory)) < 0) {
        return -1;
    }
    ipc->shared = mmap(NULL, sizeof(SharedMemory), PROT_READ | PROT_WRITE,
                       MAP_SHARED, ipc->fd, 0);
    if (ipc->shared == MAP_FAILED) {
        return -1;
    }
    for (unsigned int i = 0; i < PIPELINE_STAGES; ++i) {
        ipc->empty[i] = sem_open(ipc->empty_name[i], O_CREAT | O_EXCL,
                                 S_IRUSR | S_IWUSR, 1U);
        if (ipc->empty[i] == SEM_FAILED) {
            return -1;
        }
        ipc->empty_owned[i] = 1;
        ipc->ready[i] = sem_open(ipc->ready_name[i], O_CREAT | O_EXCL,
                                 S_IRUSR | S_IWUSR, 0U);
        if (ipc->ready[i] == SEM_FAILED) {
            return -1;
        }
        ipc->ready_owned[i] = 1;
    }
    return 0;
}

int ipc_attach(Ipc *ipc) {
    ipc->fd = shm_open(ipc->shm_name, O_RDWR, 0);
    if (ipc->fd < 0) {
        return -1;
    }
    struct stat info;
    if (fstat(ipc->fd, &info) < 0) return -1;
    if (info.st_size != (off_t)sizeof(SharedMemory)) {
        errno = EINVAL;
        return -1;
    }
    ipc->shared = mmap(NULL, sizeof(SharedMemory), PROT_READ | PROT_WRITE,
                       MAP_SHARED, ipc->fd, 0);
    if (ipc->shared == MAP_FAILED) {
        return -1;
    }
    for (unsigned int i = 0; i < PIPELINE_STAGES; ++i) {
        ipc->empty[i] = sem_open(ipc->empty_name[i], 0);
        if (ipc->empty[i] == SEM_FAILED) {
            return -1;
        }
        ipc->ready[i] = sem_open(ipc->ready_name[i], 0);
        if (ipc->ready[i] == SEM_FAILED) {
            return -1;
        }
    }
    return 0;
}

void ipc_close(Ipc *ipc) {
    for (unsigned int i = 0; i < PIPELINE_STAGES; ++i) {
        if (ipc->empty[i] != SEM_FAILED) {
            (void)sem_close(ipc->empty[i]);
            ipc->empty[i] = SEM_FAILED;
        }
        if (ipc->ready[i] != SEM_FAILED) {
            (void)sem_close(ipc->ready[i]);
            ipc->ready[i] = SEM_FAILED;
        }
    }
    if (ipc->shared != MAP_FAILED) {
        (void)munmap(ipc->shared, sizeof(SharedMemory));
        ipc->shared = MAP_FAILED;
    }
    if (ipc->fd >= 0) {
        (void)close(ipc->fd);
        ipc->fd = -1;
    }
}

void ipc_unlink(const Ipc *ipc) {
    for (unsigned int i = 0; i < PIPELINE_STAGES; ++i) {
        if (ipc->empty_owned[i]) (void)sem_unlink(ipc->empty_name[i]);
        if (ipc->ready_owned[i]) (void)sem_unlink(ipc->ready_name[i]);
    }
    if (ipc->shm_owned) (void)shm_unlink(ipc->shm_name);
}

int wait_semaphore(sem_t *sem) {
    for (;;) {
        if (sem_wait(sem) == 0) {
            return 0;
        }
        if (errno != EINTR) {
            return -1;
        }
    }
}
