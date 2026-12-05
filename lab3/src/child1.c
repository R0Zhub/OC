#include <fcntl.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <unistd.h>

#include "common.h"

int main(int argc, char *argv[])
{
    char name[NAME_SIZE];
    shared_t *sh;
    sem_t *s1;
    sem_t *s2;
    int code = 0;
    int i;

    if (argc < 2) {
        print_err("child1: no base name\n");
        return 1;
    }

    sh = open_shared(argv[1]);
    if (sh == NULL) {
        print_err("child1: cannot open shared memory\n");
        return 1;
    }

    make_name(name, argv[1], "_s1");
    s1 = sem_open(name, 0);
    make_name(name, argv[1], "_s2");
    s2 = sem_open(name, 0);
    if (s1 == SEM_FAILED || s2 == SEM_FAILED) {
        print_err("child1: cannot open semaphore\n");
        munmap(sh, sizeof(shared_t));
        return 1;
    }

    while (1) {
        if (wait_sem(s1) < 0) {
            print_err("child1: sem_wait failed\n");
            code = 1;
            break;
        }
        if (sh->end) {
            sem_post(s2);
            break;
        }
        for (i = 0; i < sh->len; i++) {
            if (sh->data[i] >= 'a' && sh->data[i] <= 'z') {
                sh->data[i] = sh->data[i] - 'a' + 'A';
            }
        }
        sem_post(s2);
    }

    sem_close(s1);
    sem_close(s2);
    munmap(sh, sizeof(shared_t));
    return code;
}
