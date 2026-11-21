#include "ipc.h"
#include "text.h"

#include <stddef.h>

int main(int argc, char **argv) {
    if (argc != 2) {
        report_error("child1: expected IPC prefix argument\n");
        return 2;
    }
    Ipc ipc;
    if (ipc_init(&ipc, argv[1]) != 0 || ipc_attach(&ipc) != 0) {
        report_errno("child1: failed to attach shared memory and semaphores");
        ipc_close(&ipc);
        return 1;
    }
    unsigned char pending = 0U;
    int failure = 0;
    for (;;) {
        if (wait_semaphore(ipc.ready[0]) != 0 || wait_semaphore(ipc.empty[1]) != 0) {
            report_errno("child1: sem_wait failed");
            failure = 1;
            break;
        }
        Packet *input = &ipc.shared->slot[0];
        Packet *output = &ipc.shared->slot[1];
        if (input->length > PACKET_CAPACITY) {
            report_error("child1: shared packet length invalid\n");
            failure = 1;
            break;
        }
        output->length = uppercase(input->bytes, input->length, output->bytes,
                                   &pending, input->end_of_input);
        output->end_of_input = input->end_of_input;
        int finish = input->end_of_input;
        if (sem_post(ipc.empty[0]) != 0 || sem_post(ipc.ready[1]) != 0) {
            report_errno("child1: sem_post failed");
            failure = 1;
            break;
        }
        if (finish) {
            break;
        }
    }
    ipc_close(&ipc);
    return failure;
}
