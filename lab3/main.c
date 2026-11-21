#define _POSIX_C_SOURCE 200809L

#include "ipc.h"

#include <errno.h>
#include <poll.h>
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

typedef struct {
    pid_t pid[2];
    int reaped[2];
    int status[2];
} Children;

static void request_stop(int signum) {
    (void)signum;
    stopped = 1;
}

static int same_string(const char *left, const char *right) {
    size_t i = 0;
    while (left[i] != '\0' && right[i] != '\0') {
        if (left[i] != right[i]) {
            return 0;
        }
        ++i;
    }
    return left[i] == '\0' && right[i] == '\0';
}

static int install_signals(void) {
    struct sigaction action;
    action.sa_handler = request_stop;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    if (sigaction(SIGINT, &action, NULL) < 0 ||
        sigaction(SIGTERM, &action, NULL) < 0) {
        return -1;
    }
    action.sa_handler = SIG_IGN;
    return sigaction(SIGPIPE, &action, NULL);
}

static void exec_child(const char *name, const char *prefix) {
    char executable[4096];
    ssize_t used = readlink("/proc/self/exe", executable, sizeof(executable) - 1U);
    if (used <= 0 || (size_t)used == sizeof(executable) - 1U) {
        report_errno("child: readlink(/proc/self/exe) failed");
        _exit(127);
    }
    size_t offset = (size_t)used;
    while (offset > 0U && executable[offset - 1U] != '/') {
        --offset;
    }
    size_t length = str_length(name);
    if (offset == 0U || offset + length + 1U > sizeof(executable)) {
        report_error("child: executable path is invalid\n");
        _exit(127);
    }
    for (size_t i = 0; i < length; ++i) {
        executable[offset + i] = name[i];
    }
    executable[offset + length] = '\0';
    char *const argv[] = {executable, (char *)prefix, NULL};
    execve(executable, argv, environ);
    report_errno("child: execve failed");
    _exit(127);
}

static int spawn(Children *children, unsigned int index, const char *program,
                 const char *prefix, Ipc *ipc) {
    pid_t child = fork();
    if (child < 0) {
        return -1;
    }
    if (child == 0) {
        ipc_close(ipc);
        exec_child(program, prefix);
    }
    children->pid[index] = child;
    return 0;
}

static int poll_children(Children *children, int final_packet) {
    for (unsigned int i = 0; i < 2U; ++i) {
        if (children->pid[i] <= 0 || children->reaped[i]) {
            continue;
        }
        int status = 0;
        pid_t result = waitpid(children->pid[i], &status, WNOHANG);
        if (result == children->pid[i]) {
            children->reaped[i] = 1;
            children->status[i] = status;
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || !final_packet) {
                report_error("parent: child process terminated unexpectedly\n");
                return -1;
            }
        } else if (result < 0 && errno != EINTR) {
            report_errno("parent: waitpid(WNOHANG) failed");
            return -1;
        }
    }
    return 0;
}

static int wait_with_monitoring(sem_t *semaphore, Children *children, int final_packet) {
    for (;;) {
        if (stopped) {
            report_error("parent: interrupted by signal\n");
            return -1;
        }
        struct timespec until;
        if (clock_gettime(CLOCK_REALTIME, &until) < 0) {
            report_errno("parent: clock_gettime failed");
            return -1;
        }
        until.tv_sec += 1;
        if (sem_timedwait(semaphore, &until) == 0) {
            return 0;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno != ETIMEDOUT) {
            report_errno("parent: sem_timedwait failed");
            return -1;
        }
        if (poll_children(children, final_packet) < 0) {
            return -1;
        }
        if (final_packet && children->reaped[0] && children->reaped[1]) {
            report_error("parent: both children exited without delivering the last packet\n");
            return -1;
        }
    }
}

static int process_stream(Ipc *ipc, Children *children) {
    for (;;) {
        if (stopped || poll_children(children, 0) < 0) return -1;
        struct pollfd input_fd = {.fd = STDIN_FILENO, .events = POLLIN};
        int ready = poll(&input_fd, 1, 200);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0 || (input_fd.revents & POLLNVAL)) {
            report_error("parent: invalid stdin / poll failed\n");
            return -1;
        }
        if (ready == 0) continue;
        unsigned char input[PACKET_CAPACITY];
        ssize_t count = read(STDIN_FILENO, input, sizeof(input));
        if (count < 0 && errno == EINTR && !stopped) {
            continue;
        }
        if (stopped) {
            report_error("parent: interrupted by signal\n");
            return -1;
        }
        if (count < 0) {
            report_errno("parent: read(stdin) failed");
            return -1;
        }
        int end = (count == 0);
        if (wait_with_monitoring(ipc->empty[0], children, end) != 0) {
            return -1;
        }
        Packet *first = &ipc->shared->slot[0];
        for (ssize_t i = 0; i < count; ++i) {
            first->bytes[i] = input[i];
        }
        first->length = (size_t)count;
        first->end_of_input = end;
        if (sem_post(ipc->ready[0]) != 0) {
            report_errno("parent: sem_post(ready[0]) failed");
            return -1;
        }
        if (wait_with_monitoring(ipc->ready[2], children, end) != 0) {
            return -1;
        }
        Packet *last = &ipc->shared->slot[2];
        if (last->length > PACKET_CAPACITY + 2U || last->end_of_input != end) {
            report_error("parent: invalid response packet\n");
            return -1;
        }
        int output_ok = write_all(STDOUT_FILENO, last->bytes, last->length);
        if (sem_post(ipc->empty[2]) != 0) {
            report_errno("parent: sem_post(empty[2]) failed");
            return -1;
        }
        if (output_ok != 0) {
            report_errno("parent: write(stdout) failed");
            return -1;
        }
        if (end) {
            break;
        }
    }
    return 0;
}

static int wait_children(Children *children) {
    int failure = 0;
    for (unsigned int i = 0; i < 2U; ++i) {
        if (children->pid[i] <= 0) {
            continue;
        }
        if (!children->reaped[i]) {
            for (;;) {
                pid_t result = waitpid(children->pid[i], &children->status[i], 0);
                if (result == children->pid[i]) {
                    children->reaped[i] = 1;
                    break;
                }
                if (result < 0 && errno == EINTR) {
                    continue;
                }
                report_errno("parent: waitpid failed");
                failure = 1;
                break;
            }
        }
        if (!children->reaped[i] || !WIFEXITED(children->status[i]) ||
            WEXITSTATUS(children->status[i]) != 0) {
            failure = 1;
        }
    }
    return failure ? -1 : 0;
}

static void stop_children(Children *children) {
    for (unsigned int i = 0; i < 2U; ++i) {
        if (children->pid[i] > 0 && !children->reaped[i]) {
            (void)kill(children->pid[i], SIGKILL);
        }
    }
    (void)wait_children(children);
}

static void show_ipc(const Ipc *ipc) {
    report_error("[IPC] POSIX named shared memory: ");
    report_error(ipc->shm_name);
    report_error("\n");
    for (unsigned int i = 0; i < PIPELINE_STAGES; ++i) {
        report_error("[IPC] semaphore empty: ");
        report_error(ipc->empty_name[i]);
        report_error("\n[IPC] semaphore ready: ");
        report_error(ipc->ready_name[i]);
        report_error("\n");
    }
}

int main(int argc, char **argv) {
    if (fcntl(STDIN_FILENO, F_GETFD) < 0 ||
        fcntl(STDOUT_FILENO, F_GETFD) < 0) {
        report_errno("parent: standard descriptors");
        return 1;
    }
    int info = 0;
    if (argc == 2 && same_string(argv[1], "--show-ipc")) {
        info = 1;
    } else if (argc != 1) {
        report_error("Usage: ./bin/parent [--show-ipc]\n");
        return 2;
    }
    if (install_signals() != 0) {
        report_errno("parent: sigaction failed");
        return 1;
    }
    char prefix[IPC_NAME_LENGTH];
    if (make_unique_prefix(prefix, sizeof(prefix)) != 0) {
        report_errno("parent: failed to generate unique IPC prefix");
        return 1;
    }
    Ipc ipc;
    if (ipc_init(&ipc, prefix) != 0) {
        report_error("parent: IPC names are too long\n");
        return 1;
    }
    if (ipc_create(&ipc) != 0) {
        report_errno("parent: shm_open/ftruncate/mmap/sem_open failed");
        ipc_close(&ipc);
        ipc_unlink(&ipc);
        return 1;
    }
    if (info) {
        show_ipc(&ipc);
    }
    Children children = {{-1, -1}, {0, 0}, {0, 0}};
    int success = 0;
    if (spawn(&children, 0, "child1", prefix, &ipc) < 0 ||
        spawn(&children, 1, "child2", prefix, &ipc) < 0) {
        report_errno("parent: fork failed");
    } else if (process_stream(&ipc, &children) == 0) {
        success = (wait_children(&children) == 0);
    }
    if (!success) {
        stop_children(&children);
    }
    ipc_close(&ipc);
    ipc_unlink(&ipc);
    return success ? 0 : 1;
}
