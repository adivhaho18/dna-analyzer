#ifndef MEMTRACK_H
#define MEMTRACK_H

#include <stddef.h>

typedef struct {
    size_t current_bytes;
    size_t peak_bytes;
    size_t alloc_count;
    size_t free_count;
} MemStats;

void *mt_malloc(size_t size);
void *mt_calloc(size_t count, size_t size);
void *mt_realloc(void *ptr, size_t new_size);
void  mt_free(void *ptr);

MemStats mt_get_stats(void);
void     mt_reset_stats(void);

#endif /* MEMTRACK_H */
