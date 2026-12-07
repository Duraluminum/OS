#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <semaphore.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include "shared.h"


int write_all(int fd, const char *text, int size) {
    int written = 0;
    while (written < size) {
        int res = (int)write(fd, text + written, size - written);
        if (res <= 0) return -1;

        written += res;
    }

    return 0;
}

void error_msg(const char *msg) {
    int size = 0;
    while (msg[size] != '\0') size++;

    write_all(STDERR_FILENO, msg, size);
}

int is_vowel(char c) {
    if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u') return 1;
    if (c == 'A' || c == 'E' || c == 'I' || c == 'O' || c == 'U') return 1;

    return 0;
}

int erase_vowels(char *str) {
    int pos = 0, w_pos = 0;
    char c;

    while ((c = str[pos]) != '\0') {
        if (!is_vowel(c)) {
            str[w_pos] = c;
            w_pos++;
        }

        pos++;
    }

    str[w_pos] = '\0';

    return w_pos;
}

int main(int argc, char *argv[]) {
    if (argc != 5) {
        error_msg("Error: invalid arguments in child2.c\n");
        return EXIT_FAILURE;
    }

    int shm_fd = shm_open(argv[1], O_RDWR, 0600);
    if (shm_fd == -1) {
        error_msg("Error: failed to open shared memory in child2.c\n");
        return EXIT_FAILURE;
    }

    SharedData *shared = (SharedData *)mmap(NULL, sizeof(SharedData),
        PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (shared == MAP_FAILED) {
        error_msg("Error: failed to map shared memory in child2.c\n");
        close(shm_fd);
        return EXIT_FAILURE;
    }

    sem_t *empty = sem_open(argv[2], 0);
    if (empty == SEM_FAILED) {
        error_msg("Error: failed to open empty semaphore in child2.c\n");
        munmap(shared, sizeof(SharedData));
        close(shm_fd);
        return EXIT_FAILURE;
    }

    sem_t *ready = sem_open(argv[3], 0);
    if (ready == SEM_FAILED) {
        error_msg("Error: failed to open ready semaphore in child2.c\n");
        sem_close(empty);
        munmap(shared, sizeof(SharedData));
        close(shm_fd);
        return EXIT_FAILURE;
    }

    int file = open(argv[4], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (file == -1) {
        error_msg("Error: failed to open output file in child2.c\n");
        sem_close(ready);
        sem_close(empty);
        munmap(shared, sizeof(SharedData));
        close(shm_fd);
        return EXIT_FAILURE;
    }

    if (dup2(file, STDOUT_FILENO) == -1) {
        error_msg("Error: dup2 failed in child2.c\n");
        close(file);
        sem_close(ready);
        sem_close(empty);
        munmap(shared, sizeof(SharedData));
        close(shm_fd);
        return EXIT_FAILURE;
    }
    close(file);

    int result = 0;
    while (1) {
        if (sem_wait(ready) == -1) {
            error_msg("Error: failed to wait for ready semaphore in child2.c\n");
            result = -1;
            break;
        }

        if (shared->finished) {
            sem_post(empty);
            break;
        }

        if (shared->length < 0 || shared->length >= DATA_SIZE) {
            error_msg("Error: invalid shared memory data size in child2.c\n");
            sem_post(empty);
            result = -1;
            break;
        }

        shared->data[shared->length] = '\0';
        int len = erase_vowels(shared->data);

        if (write_all(STDOUT_FILENO, shared->data, len) == -1) {
            error_msg("Error: failed to write result in child2.c\n");
            sem_post(empty);
            result = -1;
            break;
        }

        if (shared->line_end && write_all(STDOUT_FILENO, "\n", 1) == -1) {
            error_msg("Error: failed to write line break in child2.c\n");
            sem_post(empty);
            result = -1;
            break;
        }

        if (sem_post(empty) == -1) {
            error_msg("Error: failed to post empty semaphore in child2.c\n");
            result = -1;
            break;
        }
    }

    sem_close(ready);
    sem_close(empty);
    munmap(shared, sizeof(SharedData));
    close(shm_fd);

    if (result == -1)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}