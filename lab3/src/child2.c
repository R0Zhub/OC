#include <fcntl.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <unistd.h>

#include "common.h"

int main(int argc, char *argv[])
{
    char name[NAME_SIZE];
    shared_t *sh;
    sem_t *s2;
    sem_t *sp;
    int code = 0;
    int prev_space = 0;
    int i;
    int j;

    if (argc < 2) {
        print_err("child2: no base name\n");
        return 1;
    }

    sh = open_shared(argv[1]);
    if (sh == NULL) {
        print_err("child2: cannot open shared memory\n");
        return 1;
    }

    make_name(name, argv[1], "_s2");
    s2 = sem_open(name, 0);
    make_name(name, argv[1], "_sp");
    sp = sem_open(name, 0);
    if (s2 == SEM_FAILED || sp == SEM_FAILED) {
        print_err("child2: cannot open semaphore\n");
        munmap(sh, sizeof(shared_t));
        return 1;
    }

    while (1) {
        if (wait_sem(s2) < 0) {
            print_err("child2: sem_wait failed\n");
            code = 1;
            break;
        }
        if (sh->end) {
            sem_post(sp);
            break;
        }
        j = 0;
        for (i = 0; i < sh->len; i++) {
            char c = sh->data[i];
            if (c == ' ') {
                if (prev_space) {
                    continue;
                }
                prev_space = 1;
            } else {
                prev_space = 0;
            }
            sh->data[j] = c;
            j++;
        }
        sh->len = j;
        sem_post(sp);
    }

    sem_close(s2);
    sem_close(sp);
    munmap(sh, sizeof(shared_t));
    return code;
}
