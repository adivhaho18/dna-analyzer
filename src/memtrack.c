#include "memtrack.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    size_t size;
} BlockHeader;

static MemStats g_stats = {0, 0, 0, 0};

static void record_alloc(size_t size) {
    g_stats.current_bytes += size;
    if (g_stats.current_bytes > g_stats.peak_bytes) {
        g_stats.peak_bytes = g_stats.current_bytes;
    }
    g_stats.alloc_count++;
}

void *mt_malloc(size_t size) {
    if (size == 0) {
        size = 1;
    }
    BlockHeader *hdr = (BlockHeader *)malloc(sizeof(BlockHeader) + size);
    if (!hdr) {
        return NULL;
    }
    hdr->size = size;
    record_alloc(size);
    return (void *)(hdr + 1);
}

void *mt_calloc(size_t count, size_t size) {
    size_t total = count * size;
    if (count != 0 && total / count != size) {
        return NULL;
    }
    void *ptr = mt_malloc(total);
    if (ptr) {
        memset(ptr, 0, total);
    }
    return ptr;
}

void *mt_realloc(void *ptr, size_t new_size) {
    if (!ptr) {
        return mt_malloc(new_size);
    }
    if (new_size == 0) {
        mt_free(ptr);
        return NULL;
    }
    BlockHeader *old_hdr = ((BlockHeader *)ptr) - 1;
    size_t old_size = old_hdr->size;

    BlockHeader *new_hdr = (BlockHeader *)realloc(old_hdr, sizeof(BlockHeader) + new_size);
    if (!new_hdr) {
        return NULL;
    }
    new_hdr->size = new_size;
    if (new_size >= old_size) {
        g_stats.current_bytes += (new_size - old_size);
    } else {
        g_stats.current_bytes -= (old_size - new_size);
    }
    if (g_stats.current_bytes > g_stats.peak_bytes) {
        g_stats.peak_bytes = g_stats.current_bytes;
    }
    return (void *)(new_hdr + 1);
}

void mt_free(void *ptr) {
    if (!ptr) {
        return;
    }
    BlockHeader *hdr = ((BlockHeader *)ptr) - 1;
    if (g_stats.current_bytes >= hdr->size) {
        g_stats.current_bytes -= hdr->size;
    } else {
        g_stats.current_bytes = 0;
    }
    g_stats.free_count++;
    free(hdr);
}

MemStats mt_get_stats(void) {
    return g_stats;
}

void mt_reset_stats(void) {
    memset(&g_stats, 0, sizeof(g_stats));
}
