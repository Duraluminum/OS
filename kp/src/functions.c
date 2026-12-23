#include <unistd.h>
#include <fcntl.h>
#include <stdint.h>
#include <stddef.h>
#include "allocator.h"


static size_t text_length(const char *text) {
    size_t length = 0;

    while (text[length] != '\0')
        length++;

    return length;
}

int write_all(int fd, const char *text, size_t size) {
    size_t written = 0;

    while (written < size) {
        ssize_t result = write(fd, text + written, size - written);
        if (result <= 0) return -1;

        written += (size_t)result;
    }

    return 0;
}

void write_text(int fd, const char *text) {
    write_all(fd, text, text_length(text));
}

void write_unsigned(int fd, uint64_t value) {
    char digits[24];
    int count = 0;

    do {
        digits[count] = (char)('0' + value % 10u);
        count++;
        value /= 10u;
    } while (value > 0);

    for (int i = count - 1; i >= 0; i--)
        write_all(fd, &digits[i], 1);
}

void write_percent(int fd, uint64_t numerator, uint64_t denominator) {
    uint64_t value;

    if (denominator == 0) {
        write_text(fd, "0.00%");
        return;
    }

    value = numerator * 10000u / denominator;
    write_unsigned(fd, value / 100u);
    write_text(fd, ".");

    if (value % 100u < 10u)
        write_text(fd, "0");

    write_unsigned(fd, value % 100u);
    write_text(fd, "%");
}

void write_time(int fd, uint64_t nanoseconds) {
    uint64_t milliseconds = nanoseconds / 1000000u;
    uint64_t fraction = (nanoseconds / 1000u) % 1000u;

    write_unsigned(fd, milliseconds);
    write_text(fd, ".");

    if (fraction < 100u) write_text(fd, "0");
    if (fraction < 10u) write_text(fd, "0");

    write_unsigned(fd, fraction);
    write_text(fd, " ms");
}

static int save_size(size_t *sizes, size_t count, size_t *position, size_t value) {
    if (*position >= count || value == 0) return -1;

    sizes[*position] = value;
    (*position)++;
    return 0;
}

int read_sizes(const char *file_name, size_t *sizes, size_t count) {
    char buffer[4096];
    size_t position = 0;
    size_t value = 0;
    int has_digits = 0;
    int fd = open(file_name, O_RDONLY);

    if (fd == -1) return -1;

    while (1) {
        ssize_t bytes = read(fd, buffer, sizeof(buffer));
        if (bytes < 0) {
            close(fd);
            return -1;
        }
        if (bytes == 0) break;

        for (ssize_t i = 0; i < bytes; i++) {
            char c = buffer[i];

            if (c >= '0' && c <= '9') {
                size_t digit = (size_t)(c - '0');
                if (value > ((size_t)-1 - digit) / 10u) {
                    close(fd);
                    return -1;
                }

                value = value * 10u + digit;
                has_digits = 1;
            }
            else if (c == '\n' || c == ' ' || c == '\t' || c == '\r') {
                if (has_digits) {
                    if (save_size(sizes, count, &position, value) != 0) {
                        close(fd);
                        return -1;
                    }

                    value = 0;
                    has_digits = 0;
                }
            }
            else {
                close(fd);
                return -1;
            }
        }
    }

    if (has_digits && save_size(sizes, count, &position, value) != 0) {
        close(fd);
        return -1;
    }

    close(fd);
    return position == count ? 0 : -1;
}

uint32_t next_random(uint32_t *state) {
    uint32_t value = *state;

    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;

    *state = value;
    return value;
}

void shuffle_indexes(size_t *indexes, size_t count, uint32_t *state) {
    for (size_t i = count; i > 1; i--) {
        size_t j = (size_t)(next_random(state) % (uint32_t)i);
        size_t temp = indexes[i - 1];

        indexes[i - 1] = indexes[j];
        indexes[j] = temp;
    }
}

static size_t align_size(size_t value) {
    size_t remainder = value % ALIGNMENT;

    if (remainder == 0) return value;
    if (value > (size_t)-1 - (ALIGNMENT - remainder)) return 0;

    return value + ALIGNMENT - remainder;
}

static void initialize_block(BlockHeader *block, size_t size, unsigned int order, int is_free) {
    block->data.size = size;
    block->data.requested_size = 0;
    block->data.next = NULL;
    block->data.order = order;
    block->data.is_free = is_free ? 1u : 0u;
    block->data.magic = BLOCK_MAGIC;
}

static Allocator *create_allocator(void *real_memory, size_t memory_size, unsigned int type) {
    Allocator *allocator;
    size_t usable_size;

    if (real_memory == NULL || memory_size <= sizeof(Allocator) + sizeof(BlockHeader))
        return NULL;

    allocator = (Allocator *)((char *)real_memory + memory_size - sizeof(Allocator));
    usable_size = (size_t)((char *)allocator - (char *)real_memory);
    usable_size -= usable_size % ALIGNMENT;

    allocator->alignment = 0.0L;
    allocator->base = real_memory;
    allocator->arena_size = usable_size;
    allocator->type = type;
    allocator->free_list = NULL;
    allocator->min_order = MIN_ORDER;
    allocator->max_order = 0;

    for (unsigned int i = 0; i < MAX_ORDERS; i++)
        allocator->free_lists[i] = NULL;

    return allocator;
}

static int block_is_inside(const Allocator *allocator, const void *block) {
    uintptr_t address;
    uintptr_t start;
    uintptr_t end;

    if (allocator == NULL || block == NULL) return 0;

    address = (uintptr_t)block;
    start = (uintptr_t)allocator->base + sizeof(BlockHeader);
    end = (uintptr_t)allocator->base + allocator->arena_size;

    return address >= start && address < end;
}

static void insert_first_fit_free_block(Allocator *allocator, BlockHeader *block) {
    BlockHeader *previous = NULL;
    BlockHeader *current = allocator->free_list;

    while (current != NULL && (uintptr_t)current < (uintptr_t)block) {
        previous = current;
        current = current->data.next;
    }

    block->data.next = current;

    if (previous == NULL)
        allocator->free_list = block;
    else
        previous->data.next = block;

    if (previous != NULL && (char *)previous + previous->data.size == (char *)block) {
        previous->data.size += block->data.size;
        previous->data.next = block->data.next;
        block = previous;
    }

    current = block->data.next;
    if (current != NULL && (char *)block + block->data.size == (char *)current) {
        block->data.size += current->data.size;
        block->data.next = current->data.next;
    }
}

Allocator *create_first_fit_allocator(void *real_memory, size_t memory_size) {
    Allocator *allocator = create_allocator(real_memory, memory_size, ALLOCATOR_FIRST_FIT);
    BlockHeader *first_block;

    if (allocator == NULL || allocator->arena_size <= sizeof(BlockHeader) + ALIGNMENT)
        return NULL;

    first_block = (BlockHeader *)real_memory;
    initialize_block(first_block, allocator->arena_size, 0, 1);
    allocator->free_list = first_block;

    return allocator;
}

void *first_fit_alloc(Allocator *allocator, size_t block_size) {
    BlockHeader *previous = NULL;
    BlockHeader *current;
    BlockHeader *block;
    size_t aligned_size;
    size_t needed_size;

    if (allocator == NULL || allocator->type != ALLOCATOR_FIRST_FIT || block_size == 0)
        return NULL;

    aligned_size = align_size(block_size);
    if (aligned_size == 0 || aligned_size > (size_t)-1 - sizeof(BlockHeader))
        return NULL;

    needed_size = sizeof(BlockHeader) + aligned_size;
    current = allocator->free_list;

    while (current != NULL && current->data.size < needed_size) {
        previous = current;
        current = current->data.next;
    }

    if (current == NULL) return NULL;

    block = current;
    if (previous == NULL)
        allocator->free_list = block->data.next;
    else
        previous->data.next = block->data.next;

    block->data.next = NULL;

    if (block->data.size - needed_size >= sizeof(BlockHeader) + ALIGNMENT) {
        BlockHeader *remainder = (BlockHeader *)((char *)block + needed_size);
        size_t remainder_size = block->data.size - needed_size;

        initialize_block(remainder, remainder_size, 0, 1);
        block->data.size = needed_size;
        insert_first_fit_free_block(allocator, remainder);
    }

    block->data.requested_size = block_size;
    block->data.is_free = 0;
    block->data.magic = BLOCK_MAGIC;

    return (char *)block + sizeof(BlockHeader);
}

void first_fit_free(Allocator *allocator, void *block) {
    BlockHeader *header;

    if (allocator == NULL || allocator->type != ALLOCATOR_FIRST_FIT || !block_is_inside(allocator, block))
        return;

    header = (BlockHeader *)((char *)block - sizeof(BlockHeader));
    if (header->data.magic != BLOCK_MAGIC || header->data.is_free)
        return;

    header->data.requested_size = 0;
    header->data.is_free = 1;
    header->data.next = NULL;

    insert_first_fit_free_block(allocator, header);
}

static unsigned int get_order(size_t size) {
    unsigned int order = 0;
    size_t block_size = 1;

    while (block_size < size && order < MAX_ORDERS - 1u) {
        block_size <<= 1;
        order++;
    }

    return order;
}

static void insert_buddy_free_block(Allocator *allocator, BlockHeader *block, unsigned int order) {
    block->data.order = order;
    block->data.is_free = 1;
    block->data.requested_size = 0;
    block->data.next = allocator->free_lists[order];
    allocator->free_lists[order] = block;
}

static int remove_buddy_free_block(Allocator *allocator, unsigned int order, BlockHeader *block) {
    BlockHeader *previous = NULL;
    BlockHeader *current = allocator->free_lists[order];

    while (current != NULL) {
        if (current == block) {
            if (current->data.magic != BLOCK_MAGIC || !current->data.is_free ||
                current->data.order != order)
                return 0;

            if (previous == NULL)
                allocator->free_lists[order] = current->data.next;
            else
                previous->data.next = current->data.next;

            current->data.next = NULL;
            return 1;
        }

        previous = current;
        current = current->data.next;
    }

    return 0;
}

Allocator *create_buddy_allocator(void *real_memory, size_t memory_size) {
    Allocator *allocator = create_allocator(real_memory, memory_size, ALLOCATOR_BUDDY);
    size_t block_size = 1;
    BlockHeader *first_block;

    if (allocator == NULL) return NULL;

    while (block_size <= allocator->arena_size / 2u)
        block_size <<= 1;

    allocator->arena_size = block_size;
    allocator->max_order = get_order(block_size);

    if (allocator->max_order < allocator->min_order || allocator->max_order >= MAX_ORDERS)
        return NULL;

    first_block = (BlockHeader *)real_memory;
    initialize_block(first_block, block_size, allocator->max_order, 1);
    allocator->free_lists[allocator->max_order] = first_block;

    return allocator;
}

void *buddy_alloc(Allocator *allocator, size_t block_size) {
    size_t aligned_size;
    size_t needed_size;
    unsigned int target_order;
    unsigned int order;
    BlockHeader *block = NULL;

    if (allocator == NULL || allocator->type != ALLOCATOR_BUDDY || block_size == 0)
        return NULL;

    aligned_size = align_size(block_size);
    if (aligned_size == 0 || aligned_size > (size_t)-1 - sizeof(BlockHeader))
        return NULL;

    needed_size = sizeof(BlockHeader) + aligned_size;
    target_order = get_order(needed_size);
    if (target_order < allocator->min_order)
        target_order = allocator->min_order;
    if (target_order > allocator->max_order)
        return NULL;

    for (order = target_order; order <= allocator->max_order; order++) {
        if (allocator->free_lists[order] != NULL) {
            block = allocator->free_lists[order];
            allocator->free_lists[order] = block->data.next;
            block->data.next = NULL;
            break;
        }
    }

    if (block == NULL) return NULL;

    while (order > target_order) {
        BlockHeader *buddy;
        size_t half_size;

        order--;
        half_size = (size_t)1 << order;
        block->data.size = half_size;
        block->data.order = order;

        buddy = (BlockHeader *)((char *)block + half_size);
        initialize_block(buddy, half_size, order, 1);
        insert_buddy_free_block(allocator, buddy, order);
    }

    block->data.size = (size_t)1 << target_order;
    block->data.order = target_order;
    block->data.requested_size = block_size;
    block->data.is_free = 0;
    block->data.magic = BLOCK_MAGIC;

    return (char *)block + sizeof(BlockHeader);
}

void buddy_free(Allocator *allocator, void *block) {
    BlockHeader *header;
    unsigned int order;

    if (allocator == NULL || allocator->type != ALLOCATOR_BUDDY || !block_is_inside(allocator, block))
        return;

    header = (BlockHeader *)((char *)block - sizeof(BlockHeader));
    if (header->data.magic != BLOCK_MAGIC || header->data.is_free)
        return;

    order = header->data.order;
    if (order < allocator->min_order || order > allocator->max_order)
        return;

    header->data.requested_size = 0;
    header->data.is_free = 1;
    header->data.next = NULL;

    while (order < allocator->max_order) {
        size_t offset = (size_t)((char *)header - (char *)allocator->base);
        size_t buddy_offset = offset ^ ((size_t)1 << order);
        BlockHeader *buddy;

        if (buddy_offset >= allocator->arena_size)
            break;

        buddy = (BlockHeader *)((char *)allocator->base + buddy_offset);
        if (!remove_buddy_free_block(allocator, order, buddy))
            break;

        if ((uintptr_t)buddy < (uintptr_t)header)
            header = buddy;

        order++;
        header->data.size = (size_t)1 << order;
        header->data.order = order;
        header->data.is_free = 1;
        header->data.requested_size = 0;
        header->data.magic = BLOCK_MAGIC;
    }

    insert_buddy_free_block(allocator, header, order);
}

size_t allocator_block_capacity(const void *block) {
    const BlockHeader *header;

    if (block == NULL) return 0;

    header = (const BlockHeader *)((const char *)block - sizeof(BlockHeader));
    if (header->data.magic != BLOCK_MAGIC || header->data.is_free)
        return 0;

    return header->data.size - sizeof(BlockHeader);
}

size_t allocator_block_reserved(const void *block) {
    const BlockHeader *header;

    if (block == NULL) return 0;

    header = (const BlockHeader *)((const char *)block - sizeof(BlockHeader));
    if (header->data.magic != BLOCK_MAGIC || header->data.is_free)
        return 0;

    return header->data.size;
}

size_t allocator_managed_size(const Allocator *allocator) {
    if (allocator == NULL) return 0;
    return allocator->arena_size;
}

int allocator_is_fully_free(const Allocator *allocator) {
    if (allocator == NULL) return 0;

    if (allocator->type == ALLOCATOR_FIRST_FIT) {
        const BlockHeader *block = allocator->free_list;

        return block != NULL && block->data.next == NULL && block->data.is_free &&
               block->data.magic == BLOCK_MAGIC && block->data.size == allocator->arena_size &&
               (void *)block == allocator->base;
    }

    if (allocator->type == ALLOCATOR_BUDDY) {
        const BlockHeader *block = allocator->free_lists[allocator->max_order];

        if (block == NULL || block->data.next != NULL || !block->data.is_free ||
            block->data.magic != BLOCK_MAGIC || block->data.order != allocator->max_order ||
            block->data.size != allocator->arena_size || (void *)block != allocator->base)
            return 0;

        for (unsigned int i = allocator->min_order; i < allocator->max_order; i++) {
            if (allocator->free_lists[i] != NULL) return 0;
        }

        return 1;
    }

    return 0;
}