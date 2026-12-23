#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>
#include <stdint.h>

#define ALIGNMENT 16u
#define MIN_ORDER 6u
#define MAX_ORDERS (sizeof(size_t) * 8u)
#define BLOCK_MAGIC 0xB10CDA7Au
#define ALLOCATOR_FIRST_FIT 1u
#define ALLOCATOR_BUDDY 2u


typedef union BlockHeader BlockHeader;

typedef struct Allocator Allocator;

typedef Allocator *(*allocator_create_func)(void *real_memory, size_t memory_size);
typedef void *(*allocator_alloc_func)(Allocator *allocator, size_t block_size);
typedef void (*allocator_free_func)(Allocator *allocator, void *block);

union BlockHeader {
    struct {
        size_t size;
        size_t requested_size;
        BlockHeader *next;
        unsigned int order;
        unsigned int is_free;
        unsigned int magic;
    } data;
    long double alignment;
};

struct Allocator {
    long double alignment;
    void *base;
    size_t arena_size;
    unsigned int type;
    BlockHeader *free_list;
    BlockHeader *free_lists[MAX_ORDERS];
    unsigned int min_order;
    unsigned int max_order;
};

Allocator *create_first_fit_allocator(void *real_memory, size_t memory_size);
void *first_fit_alloc(Allocator *allocator, size_t block_size);
void first_fit_free(Allocator *allocator, void *block);

Allocator *create_buddy_allocator(void *real_memory, size_t memory_size);
void *buddy_alloc(Allocator *allocator, size_t block_size);
void buddy_free(Allocator *allocator, void *block);

size_t allocator_block_capacity(const void *block);
size_t allocator_block_reserved(const void *block);
size_t allocator_managed_size(const Allocator *allocator);
int allocator_is_fully_free(const Allocator *allocator);

int write_all(int fd, const char *text, size_t size);
void write_text(int fd, const char *text);
void write_unsigned(int fd, uint64_t value);
void write_percent(int fd, uint64_t numerator, uint64_t denominator);
void write_time(int fd, uint64_t nanoseconds);
int read_sizes(const char *file_name, size_t *sizes, size_t count);
uint32_t next_random(uint32_t *state);
void shuffle_indexes(size_t *indexes, size_t count, uint32_t *state);


#endif