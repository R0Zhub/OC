#ifndef LAB3_IPC_H
#define LAB3_IPC_H

#include "common.h"

#include <semaphore.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define IPC_NAME_LENGTH 128U
#define PIPELINE_STAGES 3U

typedef struct {
    size_t length;
    int end_of_input;
    unsigned char bytes[PACKET_CAPACITY + 2U];
} Packet;

typedef struct {
    Packet slot[PIPELINE_STAGES];
} SharedMemory;

typedef struct {
    int fd;
    int shm_owned;
    int empty_owned[PIPELINE_STAGES];
    int ready_owned[PIPELINE_STAGES];
    SharedMemory *shared;
    sem_t *empty[PIPELINE_STAGES];
    sem_t *ready[PIPELINE_STAGES];
    char shm_name[IPC_NAME_LENGTH];
    char empty_name[PIPELINE_STAGES][IPC_NAME_LENGTH];
    char ready_name[PIPELINE_STAGES][IPC_NAME_LENGTH];
} Ipc;

int make_unique_prefix(char *output, size_t capacity);
int ipc_init(Ipc *ipc, const char *prefix);
int ipc_create(Ipc *ipc);
int ipc_attach(Ipc *ipc);
void ipc_close(Ipc *ipc);
void ipc_unlink(const Ipc *ipc);
int wait_semaphore(sem_t *sem);

#endif
