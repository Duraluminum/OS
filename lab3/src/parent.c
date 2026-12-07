#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <semaphore.h>
#include <stdlib.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include "shared.h"


size_t strlen(const char *text) {
    size_t cnt = 0;
    for (size_t i = 0; text[i] != '\0'; i++)
        cnt++;

    return cnt;
}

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
    write_all(STDERR_FILENO, msg, (int)strlen(msg));
}

int read_line(char **line, int *capacity, int *length) {
    int pos = 0;

    if (*line == NULL) {
        *line = (char *)malloc(DATA_SIZE);
        if (*line == NULL) return -1;

        *capacity = DATA_SIZE;
    }

    while (1) {
        char c;
        int res = (int)read(STDIN_FILENO, &c, 1);

        if (res < 0) return -1;
        if (res == 0) {
            if (pos == 0) return 0;
            break;
        }
        if (c == '\n') break;

        if (pos >= *capacity - 1) {
            int new_capacity = *capacity * 2;
            char *new_line = (char *)realloc(*line, new_capacity);
            if (new_line == NULL) return -1;

            *line = new_line;
            *capacity = new_capacity;
        }

        (*line)[pos] = c;
        pos++;
    }

    (*line)[pos] = '\0';
    *length = pos;
    return 1;
}

static void add_text(char *name, int *position, const char *text) {
    int i = 0;
    while (text[i] != '\0') {
        name[*position] = text[i];
        (*position)++;
        i++;
    }
}

static void add_number(char *name, int *position, unsigned int number) {
    char digits[16];
    int count = 0;

    do {
        digits[count] = (char)('0' + number % 10);
        count++;
        number /= 10;
    } while (number > 0);

    for (int i = count - 1; i >= 0; i--) {
        name[*position] = digits[i];
        (*position)++;
    }
}

static void make_name(char *name, const char *type, pid_t pid, int index) {
    int position = 0;

    name[position] = '/';
    position++;
    add_text(name, &position, "lab3_");
    add_text(name, &position, type);
    name[position] = '_';
    position++;
    add_number(name, &position, (unsigned int)pid);
    name[position] = '_';
    position++;
    add_number(name, &position, (unsigned int)index);
    name[position] = '\0';
}

static void init_channel(Channel *channel) {
    channel->shm_name[0] = '\0';
    channel->empty_name[0] = '\0';
    channel->ready_name[0] = '\0';

    channel->fd = -1;
    channel->shared = MAP_FAILED;
    channel->empty = SEM_FAILED;
    channel->ready = SEM_FAILED;
}

static void close_channel(Channel *channel) {
    if (channel->ready != SEM_FAILED) {
        sem_close(channel->ready);
        channel->ready = SEM_FAILED;
    }
    if (channel->empty != SEM_FAILED) {
        sem_close(channel->empty);
        channel->empty = SEM_FAILED;
    }
    if (channel->shared != MAP_FAILED) {
        munmap(channel->shared, sizeof(SharedData));
        channel->shared = MAP_FAILED;
    }
    if (channel->fd != -1) {
        close(channel->fd);
        channel->fd = -1;
    }
}

static void cleanup_channel(Channel *channel) {
    close_channel(channel);

    if (channel->ready_name[0] != '\0')
        sem_unlink(channel->ready_name);
    if (channel->empty_name[0] != '\0')
        sem_unlink(channel->empty_name);
    if (channel->shm_name[0] != '\0')
        shm_unlink(channel->shm_name);
}

static int create_channel(Channel *channel, pid_t pid, int index) {
    init_channel(channel);

    make_name(channel->shm_name, "shm", pid, index);
    make_name(channel->empty_name, "empty", pid, index);
    make_name(channel->ready_name, "ready", pid, index);

    channel->fd = shm_open(channel->shm_name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (channel->fd == -1) {
        error_msg("Error: failed to create shared memory\n");
        return -1;
    }

    if (ftruncate(channel->fd, (off_t)sizeof(SharedData)) == -1) {
        error_msg("Error: failed to set shared memory size\n");
        return -1;
    }

    channel->shared = (SharedData *)mmap(NULL, sizeof(SharedData),
        PROT_READ | PROT_WRITE, MAP_SHARED, channel->fd, 0);
    if (channel->shared == MAP_FAILED) {
        error_msg("Error: failed to map shared memory\n");
        return -1;
    }

    channel->shared->length = 0;
    channel->shared->finished = 0;
    channel->shared->line_end = 0;
    channel->shared->data[0] = '\0';

    channel->empty = sem_open(channel->empty_name, O_CREAT | O_EXCL, 0600, 1);
    if (channel->empty == SEM_FAILED) {
        error_msg("Error: failed to create empty semaphore\n");
        return -1;
    }

    channel->ready = sem_open(channel->ready_name, O_CREAT | O_EXCL, 0600, 0);
    if (channel->ready == SEM_FAILED) {
        error_msg("Error: failed to create ready semaphore\n");
        return -1;
    }

    return 0;
}

static int send_message(Channel *channel, const char *text, int length, int finished, int line_end) {
    if (sem_wait(channel->empty) == -1)
        return -1;

    channel->shared->length = length;
    channel->shared->finished = finished;
    channel->shared->line_end = line_end;

    for (int i = 0; i < length; i++)
        channel->shared->data[i] = text[i];
    channel->shared->data[length] = '\0';

    if (sem_post(channel->ready) == -1)
        return -1;

    return 0;
}

static int send_line(Channel *channel, const char *line, int length) {
    if (length == 0)
        return send_message(channel, "", 0, 0, 1);

    int position = 0;
    while (position < length) {
        int part_length = length - position;
        if (part_length > DATA_SIZE - 1)
            part_length = DATA_SIZE - 1;

        int line_end = position + part_length == length;
        if (send_message(channel, line + position, part_length, 0, line_end) == -1)
            return -1;

        position += part_length;
    }

    return 0;
}

static pid_t start_child(const char *program, Channel *channel, char *filename) {
    pid_t pid = fork();
    if (pid != 0)
        return pid;

    close_channel(channel);

    char *args[] = {
        (char *)program,
        channel->shm_name,
        channel->empty_name,
        channel->ready_name,
        filename,
        NULL
    };

    execv(program, args);
    error_msg("Error: failed to start child program\n");
    _exit(EXIT_FAILURE);
}

static int wait_child(pid_t pid) {
    int status;
    if (waitpid(pid, &status, 0) == -1)
        return -1;
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        return -1;

    return 0;
}

int main(void) {
    Channel channel1, channel2;
    init_channel(&channel1);
    init_channel(&channel2);

    char *file1 = NULL;
    char *file2 = NULL;
    char *line = NULL;
    int file1_capacity = 0, file2_capacity = 0, line_capacity = 0;
    int file1_length = 0, file2_length = 0, line_length = 0;

    if (read_line(&file1, &file1_capacity, &file1_length) != 1 || file1_length == 0) {
        error_msg("Error: failed to read 1st file name\n");
        free(file1);
        return EXIT_FAILURE;
    }

    if (read_line(&file2, &file2_capacity, &file2_length) != 1 || file2_length == 0) {
        error_msg("Error: failed to read 2nd file name\n");
        free(file1);
        free(file2);
        return EXIT_FAILURE;
    }

    if (strlen(file1) == strlen(file2)) {
        int same = 1;
        for (int i = 0; i < file1_length; i++) {
            if (file1[i] != file2[i]) {
                same = 0;
                break;
            }
        }
        if (same) {
            error_msg("Error: output file names must be different\n");
            free(file1);
            free(file2);
            return EXIT_FAILURE;
        }
    }

    pid_t server_pid = getpid();
    if (create_channel(&channel1, server_pid, 1) == -1) {
        cleanup_channel(&channel1);
        free(file1);
        free(file2);
        return EXIT_FAILURE;
    }

    if (create_channel(&channel2, server_pid, 2) == -1) {
        cleanup_channel(&channel1);
        cleanup_channel(&channel2);
        free(file1);
        free(file2);
        return EXIT_FAILURE;
    }

    pid_t child1 = start_child("./build/child1", &channel1, file1);
    if (child1 == -1) {
        error_msg("Error: failed to create child1\n");
        cleanup_channel(&channel1);
        cleanup_channel(&channel2);
        free(file1);
        free(file2);
        return EXIT_FAILURE;
    }

    pid_t child2 = start_child("./build/child2", &channel2, file2);
    if (child2 == -1) {
        error_msg("Error: failed to create child2\n");
        send_message(&channel1, "", 0, 1, 0);
        wait_child(child1);
        cleanup_channel(&channel1);
        cleanup_channel(&channel2);
        free(file1);
        free(file2);
        return EXIT_FAILURE;
    }

    srand((unsigned int)time(NULL) ^ (unsigned int)server_pid);

    int result;
    while (1) {
        result = read_line(&line, &line_capacity, &line_length);
        if (result == 0) break;
        if (result == -1) {
            error_msg("Error: failed to read input line\n");
            break;
        }

        int percent = rand() % 100;
        Channel *channel = percent < 80 ? &channel1 : &channel2;

        if (send_line(channel, line, line_length) == -1) {
            error_msg("Error: failed to send data to child\n");
            break;
        }
    }

    int finish1 = send_message(&channel1, "", 0, 1, 0);
    int finish2 = send_message(&channel2, "", 0, 1, 0);
    if (finish1 == -1 || finish2 == -1)
        error_msg("Error: failed to finish data exchange\n");

    int child1_result = wait_child(child1);
    int child2_result = wait_child(child2);
    if (child1_result == -1 || child2_result == -1)
        error_msg("Error: child process finished with an error\n");

    free(file1);
    free(file2);
    free(line);

    cleanup_channel(&channel1);
    cleanup_channel(&channel2);

    if (result == -1 || finish1 == -1 || finish2 == -1 ||
        child1_result == -1 || child2_result == -1)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}