#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// What heap_watch records at internal RAM's low point: for each task, the
// internal RAM its allocations hold and the sizes of its largest blocks.
//
// Kept free of ESP-IDF headers so the ranking and formatting are host-tested.

#define HEAP_WATCH_NAME_LEN 16
#define HEAP_WATCH_TOP_BLOCKS 4
#define HEAP_WATCH_LINE_MAX 128

typedef struct {
    char name[HEAP_WATCH_NAME_LEN];
    size_t bytes;
    size_t blocks;
    uint32_t top[HEAP_WATCH_TOP_BLOCKS];  // largest block sizes, biggest first; 0 = none
} heap_watch_task_t;

// Whether free internal RAM is low enough to snapshot again: below any
// snapshot so far (last_low 0 means none) by at least step bytes, so a slow
// slide doesn't snapshot on every sample.
bool heap_watch_is_new_low(size_t free, size_t last_low, size_t step);

// Count one of the task's blocks toward its largest.
void heap_watch_note_block(heap_watch_task_t *t, uint32_t size);

// Biggest holders first.
void heap_watch_rank(heap_watch_task_t *tasks, size_t n);

// "wifi 34512 B in 52 blocks (largest 16384 6144 4096 1664)"
void heap_watch_format_task(const heap_watch_task_t *t, char *out, size_t len);
