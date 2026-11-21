#include "ipc.h"
#include "text.h"

#include <stddef.h>

int main(int argc, char **argv) {
    if (argc != 2) {
        report_error("child2: expected IPC prefix argument\n");
        return 2;
    }
    Ipc ipc;
    if (ipc_init(&ipc, argv[1]) != 0 || ipc_attach(&ipc) != 0) {
        report_errno("child2: failed to attach shared memory and semaphores");
        ipc_close(&ipc);
        return 1;
    }
    int last_was_space = 0;
    int failure = 0;
    for (;;) {
        if (wait_semaphore(ipc.ready[1]) != 0 || wait_semaphore(ipc.empty[2]) != 0) {
            report_errno("child2: sem_wait failed");
            failure = 1;
            break;
        }
        Packet *input = &ipc.shared->slot[1];
        Packet *output = &ipc.shared->slot[2];
        if (input->length > PACKET_CAPACITY + 2U) {
            report_error("child2: shared packet length invalid\n");
            failure = 1;
            break;
        }
        size_t used = collapse_spaces(input->bytes, input->length,
                                      output->bytes, &last_was_space);
        output->length = used;
        output->end_of_input = input->end_of_input;
        int finish = input->end_of_input;
        if (sem_post(ipc.empty[1]) != 0 || sem_post(ipc.ready[2]) != 0) {
            report_errno("child2: sem_post failed");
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
