#define _POSIX_C_SOURCE 200809L

#include "io.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static void request_stop(int signum) {
    (void)signum;
    stopped = 1;
}

static int install_signals(void) {
    struct sigaction action = {0};
    sigemptyset(&action.sa_mask);
    action.sa_handler = request_stop;
    if (sigaction(SIGINT, &action, NULL) < 0 ||
        sigaction(SIGTERM, &action, NULL) < 0) return -1;
    action.sa_handler = SIG_IGN;
    return sigaction(SIGPIPE, &action, NULL);
}

static void close_pair(int fds[2]) {
    if (fds[0] >= 0) {
        (void)close(fds[0]);
        fds[0] = -1;
    }
    if (fds[1] >= 0) {
        (void)close(fds[1]);
        fds[1] = -1;
    }
}

static void close_all(int to_first[2], int between[2], int from_second[2]) {
    close_pair(to_first);
    close_pair(between);
    close_pair(from_second);
}

/* Дочерние программы лежат рядом с parent, независимо от текущего каталога. */
static void execute_child(const char *name) {
    char path[4096];
    ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (length <= 0 || (size_t)length == sizeof(path) - 1) {
        print_error("parent: cannot resolve /proc/self/exe\n");
        _exit(127);
    }

    size_t basename = (size_t)length;
    while (basename > 0 && path[basename - 1] != '/') {
        --basename;
    }
    if (basename == 0) {
        print_error("parent: cannot find executable directory\n");
        _exit(127);
    }
    size_t i = 0;
    while (name[i] != '\0') {
        if (basename + i + 1 >= sizeof(path)) {
            print_error("parent: executable path is too long\n");
            _exit(127);
        }
        path[basename + i] = name[i];
        ++i;
    }
    path[basename + i] = '\0';

    char *const arguments[] = {path, NULL};
    execve(path, arguments, environ);
    print_error("parent: execve() failed\n");
    _exit(127);
}

static void prepare_first_child(int to_first[2], int between[2], int from_second[2]) {
    if (dup2(to_first[0], STDIN_FILENO) < 0 ||
        dup2(between[1], STDOUT_FILENO) < 0) {
        print_error("child1: dup2() failed\n");
        _exit(127);
    }
    close_all(to_first, between, from_second);
    execute_child("child1");
}

static void prepare_second_child(int to_first[2], int between[2], int from_second[2]) {
    if (dup2(between[0], STDIN_FILENO) < 0 ||
        dup2(from_second[1], STDOUT_FILENO) < 0) {
        print_error("child2: dup2() failed\n");
        _exit(127);
    }
    close_all(to_first, between, from_second);
    execute_child("child2");
}

static int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL);
    return (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) ? -1 : 0;
}

/* Пока есть вход, продолжаем читать выход: иначе три pipe могут заполниться. */
static int exchange_data(int to_child, int from_child) {
    unsigned char pending[BUFFER_SIZE];
    unsigned char output[BUFFER_SIZE];
    size_t pending_size = 0;
    size_t pending_offset = 0;
    int input_eof = 0;
    int output_eof = 0;
    int input_pipe_open = 1;

    while (!output_eof) {
        if (stopped) {
            if (input_pipe_open) (void)close(to_child);
            return -1;
        }
        if (input_eof && pending_offset == pending_size && input_pipe_open) {
            (void)close(to_child);
            input_pipe_open = 0;
        }

        struct pollfd fds[3];
        nfds_t count = 0;
        int input_index = -1;
        int output_index = -1;
        int send_index = -1;

        /* Выход проверяется на каждой итерации. */
        output_index = (int)count;
        fds[count++] = (struct pollfd){.fd = from_child, .events = POLLIN, .revents = 0};

        if (input_pipe_open && pending_offset < pending_size) {
            send_index = (int)count;
            fds[count++] = (struct pollfd){.fd = to_child, .events = POLLOUT, .revents = 0};
        } else if (!input_eof && input_pipe_open) {
            input_index = (int)count;
            fds[count++] = (struct pollfd){.fd = STDIN_FILENO, .events = POLLIN, .revents = 0};
        }

        int ready = poll(fds, count, 200);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            print_error("parent: poll() failed\n");
            if (input_pipe_open) {
                (void)close(to_child);
            }
            return -1;
        }

        if (fds[output_index].revents != 0) {
            ssize_t received = read(from_child, output, sizeof(output));
            if (received < 0) {
                if (errno != EINTR && errno != EAGAIN) {
                    print_error("parent: reading child2 output failed\n");
                    if (input_pipe_open) {
                        (void)close(to_child);
                    }
                    return -1;
                }
            } else if (received == 0) {
                output_eof = 1;
            } else if (write_all(STDOUT_FILENO, output, (size_t)received) < 0) {
                print_error("parent: writing result failed\n");
                if (input_pipe_open) {
                    (void)close(to_child);
                }
                return -1;
            }
        }

        if (send_index >= 0 && fds[send_index].revents != 0 && !output_eof) {
            ssize_t sent = write(to_child, pending + pending_offset,
                                 pending_size - pending_offset);
            if (sent < 0) {
                if (errno != EINTR && errno != EAGAIN) {
                    print_error("parent: writing to child1 failed\n");
                    (void)close(to_child);
                    return -1;
                }
            } else if (sent == 0) {
                print_error("parent: zero-byte pipe write\n");
                (void)close(to_child);
                return -1;
            } else {
                pending_offset += (size_t)sent;
            }
        }

        if (input_index >= 0 && fds[input_index].revents != 0 && !output_eof) {
            ssize_t received = read(STDIN_FILENO, pending, sizeof(pending));
            if (received < 0) {
                if (errno != EINTR && errno != EAGAIN) {
                    print_error("parent: reading stdin failed\n");
                    (void)close(to_child);
                    return -1;
                }
            } else if (received == 0) {
                input_eof = 1;
            } else {
                pending_size = (size_t)received;
                pending_offset = 0;
            }
        }
    }

    if (input_pipe_open) {
        (void)close(to_child);
    }
    if (!input_eof || pending_offset < pending_size) {
        print_error("parent: child closed output unexpectedly\n");
        return -1;
    }
    return 0;
}

static int wait_for(pid_t pid) {
    int status = 0;
    pid_t result;
    do {
        result = waitpid(pid, &status, 0);
    } while (result < 0 && errno == EINTR);
    return result == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(void) {
    /* Проверяем stdin/stdout до pipe: его концы не должны занять fd 0 или 1. */
    if (fcntl(STDIN_FILENO, F_GETFD) < 0 ||
        fcntl(STDOUT_FILENO, F_GETFD) < 0 || install_signals() < 0) {
        report_errno("parent: standard descriptors / sigaction");
        return 1;
    }
    int to_first[2] = {-1, -1};
    int between[2] = {-1, -1};
    int from_second[2] = {-1, -1};
    pid_t child1 = -1;
    pid_t child2 = -1;

    if (pipe(to_first) < 0 || pipe(between) < 0 || pipe(from_second) < 0) {
        print_error("parent: pipe() failed\n");
        close_all(to_first, between, from_second);
        return 1;
    }

    child1 = fork();
    if (child1 == 0) {
        prepare_first_child(to_first, between, from_second);
    }
    if (child1 < 0) {
        print_error("parent: fork() for child1 failed\n");
        close_all(to_first, between, from_second);
        return 1;
    }

    child2 = fork();
    if (child2 == 0) {
        prepare_second_child(to_first, between, from_second);
    }
    if (child2 < 0) {
        print_error("parent: fork() for child2 failed\n");
        close_all(to_first, between, from_second);
        (void)kill(child1, SIGKILL);
        (void)wait_for(child1);
        return 1;
    }

    (void)close(to_first[0]);
    (void)close(between[0]);
    (void)close(between[1]);
    (void)close(from_second[1]);
    to_first[0] = -1;
    between[0] = -1;
    between[1] = -1;
    from_second[1] = -1;

    if (set_nonblocking(to_first[1]) < 0) {
        report_errno("parent: fcntl");
        close_all(to_first, between, from_second);
        (void)kill(child1, SIGKILL);
        (void)kill(child2, SIGKILL);
        (void)wait_for(child1);
        (void)wait_for(child2);
        return 1;
    }

    int worked = exchange_data(to_first[1], from_second[0]);
    to_first[1] = -1; /* Дескриптор закрыт внутри exchange_data. */
    close_all(to_first, between, from_second);

    if (worked < 0) {
        (void)kill(child1, SIGKILL);
        (void)kill(child2, SIGKILL);
    }
    int first_ok = wait_for(child1);
    int second_ok = wait_for(child2);
    if (!first_ok || !second_ok) {
        print_error("parent: one or both children failed\n");
    }
    return (worked == 0 && first_ok && second_ok) ? 0 : 1;
}
