#define _POSIX_C_SOURCE 200809L

#include <unistd.h>
#include <sys/mman.h>
#include <time.h>
#include <stdint.h>
#include <stddef.h>
#include "allocator.h"

#define MEMORY_SIZE (16u * 1024u * 1024u + 4096u)
#define FIRST_COUNT 2048u
#define SECOND_COUNT 1024u
#define TOTAL_COUNT (FIRST_COUNT + SECOND_COUNT)
#define FREE_COUNT (FIRST_COUNT / 2u)
#define FINAL_COUNT (FIRST_COUNT / 2u + SECOND_COUNT)
#define REPETITIONS 50u
#define DEFAULT_FILE "./test_data/requests.txt"


typedef struct {
    uint64_t first_alloc_ns;
    uint64_t fragment_alloc_ns;
    uint64_t first_free_ns;
    uint64_t final_free_ns;
    uint64_t requested_size;
    uint64_t reserved_size;
    uint64_t capacity_size;
    uint64_t managed_size;
} BenchmarkResult;

static uint64_t get_time_value(const struct timespec *time_value) {
    return (uint64_t)time_value->tv_sec * 1000000000u + (uint64_t)time_value->tv_nsec;
}

static int get_time(struct timespec *time_value) {
    return clock_gettime(CLOCK_MONOTONIC, time_value);
}

static int run_benchmark(allocator_create_func create_allocator,
                         allocator_alloc_func allocate_block,
                         allocator_free_func free_block,
                         const size_t *sizes,
                         const size_t *first_free_order,
                         const size_t *final_free_order,
                         BenchmarkResult *result) {
    void *blocks[TOTAL_COUNT];
    struct timespec start, finish;
    void *memory;
    Allocator *allocator;
    uint64_t requested_size = 0;
    uint64_t reserved_size = 0;
    uint64_t capacity_size = 0;

    memory = mmap(NULL, MEMORY_SIZE, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) return -1;

    allocator = create_allocator(memory, MEMORY_SIZE);
    if (allocator == NULL) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }

    if (get_time(&start) != 0) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }

    for (size_t i = 0; i < FIRST_COUNT; i++) {
        blocks[i] = allocate_block(allocator, sizes[i]);
        if (blocks[i] == NULL) {
            munmap(memory, MEMORY_SIZE);
            return -1;
        }
    }

    if (get_time(&finish) != 0) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }
    result->first_alloc_ns = get_time_value(&finish) - get_time_value(&start);

    if (get_time(&start) != 0) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }

    for (size_t i = 0; i < FREE_COUNT; i++) {
        size_t index = first_free_order[i] * 2u;
        free_block(allocator, blocks[index]);
        blocks[index] = NULL;
    }

    if (get_time(&finish) != 0) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }
    result->first_free_ns = get_time_value(&finish) - get_time_value(&start);

    if (get_time(&start) != 0) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }

    for (size_t i = 0; i < SECOND_COUNT; i++) {
        size_t index = FIRST_COUNT + i;
        blocks[index] = allocate_block(allocator, sizes[index]);
        if (blocks[index] == NULL) {
            munmap(memory, MEMORY_SIZE);
            return -1;
        }
    }

    if (get_time(&finish) != 0) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }
    result->fragment_alloc_ns = get_time_value(&finish) - get_time_value(&start);

    for (size_t i = 0; i < FIRST_COUNT; i += 2u) {
        size_t index = i + 1u;
        requested_size += sizes[index];
        reserved_size += allocator_block_reserved(blocks[index]);
        capacity_size += allocator_block_capacity(blocks[index]);
    }

    for (size_t i = FIRST_COUNT; i < TOTAL_COUNT; i++) {
        requested_size += sizes[i];
        reserved_size += allocator_block_reserved(blocks[i]);
        capacity_size += allocator_block_capacity(blocks[i]);
    }

    if (get_time(&start) != 0) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }

    for (size_t i = 0; i < FINAL_COUNT; i++) {
        size_t index = final_free_order[i];
        free_block(allocator, blocks[index]);
        blocks[index] = NULL;
    }

    if (get_time(&finish) != 0) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }
    result->final_free_ns = get_time_value(&finish) - get_time_value(&start);

    result->requested_size = requested_size;
    result->reserved_size = reserved_size;
    result->capacity_size = capacity_size;
    result->managed_size = allocator_managed_size(allocator);

    if (!allocator_is_fully_free(allocator)) {
        munmap(memory, MEMORY_SIZE);
        return -1;
    }

    munmap(memory, MEMORY_SIZE);
    return 0;
}

static void print_result(const char *name, const BenchmarkResult *result) {
    uint64_t allocation_average = result->fragment_alloc_ns / SECOND_COUNT;
    uint64_t freeing_average = (result->first_free_ns + result->final_free_ns) / TOTAL_COUNT;

    write_text(STDOUT_FILENO, name);
    write_text(STDOUT_FILENO, "\n");

    write_text(STDOUT_FILENO, "Initial allocation (2048 blocks): ");
    write_time(STDOUT_FILENO, result->first_alloc_ns);
    write_text(STDOUT_FILENO, "\n");

    write_text(STDOUT_FILENO, "Allocation in fragmented memory (1024 blocks): ");
    write_time(STDOUT_FILENO, result->fragment_alloc_ns);
    write_text(STDOUT_FILENO, "\n");

    write_text(STDOUT_FILENO, "Average fragmented allocation: ");
    write_unsigned(STDOUT_FILENO, allocation_average);
    write_text(STDOUT_FILENO, " ns/block\n");

    write_text(STDOUT_FILENO, "Freeing (3072 blocks): ");
    write_time(STDOUT_FILENO, result->first_free_ns + result->final_free_ns);
    write_text(STDOUT_FILENO, "\n");

    write_text(STDOUT_FILENO, "Average freeing: ");
    write_unsigned(STDOUT_FILENO, freeing_average);
    write_text(STDOUT_FILENO, " ns/block\n");

    write_text(STDOUT_FILENO, "Requested bytes: ");
    write_unsigned(STDOUT_FILENO, result->requested_size);
    write_text(STDOUT_FILENO, "\nReserved bytes: ");
    write_unsigned(STDOUT_FILENO, result->reserved_size);
    write_text(STDOUT_FILENO, "\nCapacity bytes: ");
    write_unsigned(STDOUT_FILENO, result->capacity_size);
    write_text(STDOUT_FILENO, "\nMemory usage factor: ");
    write_percent(STDOUT_FILENO, result->requested_size, result->reserved_size);
    write_text(STDOUT_FILENO, "\nManaged area usage: ");
    write_percent(STDOUT_FILENO, result->reserved_size, result->managed_size);
    write_text(STDOUT_FILENO, "\nAll blocks were returned and merged: yes\n");
}

static void average_results(BenchmarkResult *average, const BenchmarkResult *current) {
    average->first_alloc_ns += current->first_alloc_ns;
    average->fragment_alloc_ns += current->fragment_alloc_ns;
    average->first_free_ns += current->first_free_ns;
    average->final_free_ns += current->final_free_ns;
    average->requested_size = current->requested_size;
    average->reserved_size = current->reserved_size;
    average->capacity_size = current->capacity_size;
    average->managed_size = current->managed_size;
}

static int run_repeated(const char *name,
                        allocator_create_func create_allocator,
                        allocator_alloc_func allocate_block,
                        allocator_free_func free_block,
                        const size_t *sizes,
                        const size_t *first_free_order,
                        const size_t *final_free_order,
                        BenchmarkResult *average) {
    BenchmarkResult current;

    average->first_alloc_ns = 0;
    average->fragment_alloc_ns = 0;
    average->first_free_ns = 0;
    average->final_free_ns = 0;
    average->requested_size = 0;
    average->reserved_size = 0;
    average->capacity_size = 0;
    average->managed_size = 0;

    for (size_t i = 0; i < REPETITIONS; i++) {
        if (run_benchmark(create_allocator, allocate_block, free_block, sizes,
                          first_free_order, final_free_order, &current) != 0) {
            write_text(STDERR_FILENO, "Error: allocator test failed\n");
            return -1;
        }

        average_results(average, &current);
    }

    average->first_alloc_ns /= REPETITIONS;
    average->fragment_alloc_ns /= REPETITIONS;
    average->first_free_ns /= REPETITIONS;
    average->final_free_ns /= REPETITIONS;

    write_text(STDOUT_FILENO, "\nAverage over ");
    write_unsigned(STDOUT_FILENO, REPETITIONS);
    write_text(STDOUT_FILENO, " runs: ");
    print_result(name, average);

    return 0;
}

int main(int argc, char *argv[]) {
    size_t sizes[TOTAL_COUNT];
    size_t first_free_order[FREE_COUNT];
    size_t final_free_order[FINAL_COUNT];
    BenchmarkResult first_fit_result;
    BenchmarkResult buddy_result;
    const char *file_name = DEFAULT_FILE;
    uint32_t random_state = 150019u;

    if (argc > 2) {
        write_text(STDERR_FILENO, "Usage: ./build/kp.out [requests_file]\n");
        return 1;
    }

    if (argc == 2)
        file_name = argv[1];

    if (read_sizes(file_name, sizes, TOTAL_COUNT) != 0) {
        write_text(STDERR_FILENO, "Error: failed to read request sizes\n");
        return 1;
    }

    for (size_t i = 0; i < FREE_COUNT; i++)
        first_free_order[i] = i;

    for (size_t i = 0; i < FIRST_COUNT / 2u; i++)
        final_free_order[i] = i * 2u + 1u;

    for (size_t i = 0; i < SECOND_COUNT; i++)
        final_free_order[FIRST_COUNT / 2u + i] = FIRST_COUNT + i;

    shuffle_indexes(first_free_order, FREE_COUNT, &random_state);
    shuffle_indexes(final_free_order, FINAL_COUNT, &random_state);

    write_text(STDOUT_FILENO, "Memory allocator comparison, variant 15\n");
    write_text(STDOUT_FILENO, "Requests: ");
    write_unsigned(STDOUT_FILENO, TOTAL_COUNT);
    write_text(STDOUT_FILENO, ", repetitions: ");
    write_unsigned(STDOUT_FILENO, REPETITIONS);
    write_text(STDOUT_FILENO, "\n\n");

    if (run_repeated("First Fit", create_first_fit_allocator, first_fit_alloc, first_fit_free,
                     sizes, first_free_order, final_free_order, &first_fit_result) != 0)
        return 1;

    if (run_repeated("Buddy System", create_buddy_allocator, buddy_alloc, buddy_free,
                     sizes, first_free_order, final_free_order, &buddy_result) != 0)
        return 1;

    return 0;
}