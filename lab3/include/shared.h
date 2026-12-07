#ifndef SHARED_H
#define SHARED_H

#include <stddef.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <sys/types.h>

#define DATA_SIZE 1024
#define NAME_SIZE 64


typedef struct {
    int length;
    int finished;
    int line_end;
    char data[DATA_SIZE];
} SharedData;

typedef struct {
    char shm_name[NAME_SIZE];
    char empty_name[NAME_SIZE];
    char ready_name[NAME_SIZE];

    int fd;
    SharedData *shared;
    sem_t *empty;
    sem_t *ready;
} Channel;

size_t strlen(const char *text);
void error_msg(const char *msg);
int write_all(int fd, const char *text, int size);
int read_line(char **line, int *capacity, int *length);
int is_vowel(char c);
int erase_vowels(char *str);

#endif