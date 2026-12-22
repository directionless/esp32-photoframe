#include "heap_watch_report.h"

#include <stdio.h>

bool heap_watch_is_new_low(size_t free, size_t last_low, size_t step)
{
    return last_low == 0 || free + step <= last_low;
}

void heap_watch_note_block(heap_watch_task_t *t, uint32_t size)
{
    for (int i = 0; i < HEAP_WATCH_TOP_BLOCKS; i++) {
        if (size > t->top[i]) {
            for (int j = HEAP_WATCH_TOP_BLOCKS - 1; j > i; j--) {
                t->top[j] = t->top[j - 1];
            }
            t->top[i] = size;
            return;
        }
    }
}

void heap_watch_rank(heap_watch_task_t *tasks, size_t n)
{
    for (size_t i = 1; i < n; i++) {
        heap_watch_task_t t = tasks[i];
        size_t j = i;
        while (j > 0 && tasks[j - 1].bytes < t.bytes) {
            tasks[j] = tasks[j - 1];
            j--;
        }
        tasks[j] = t;
    }
}

void heap_watch_format_task(const heap_watch_task_t *t, char *out, size_t len)
{
    if (len == 0) {
        return;
    }
    int n = snprintf(out, len, "%.*s %u B in %u block%s", HEAP_WATCH_NAME_LEN, t->name,
                     (unsigned) t->bytes, (unsigned) t->blocks, t->blocks == 1 ? "" : "s");
    if (n < 0 || (size_t) n >= len || t->top[0] == 0) {
        return;
    }
    size_t pos = (size_t) n;
    for (int i = 0; i < HEAP_WATCH_TOP_BLOCKS && t->top[i] != 0; i++) {
        n = snprintf(out + pos, len - pos, "%s%u", i == 0 ? " (largest " : " ",
                     (unsigned) t->top[i]);
        if (n < 0 || (size_t) n >= len - pos) {
            return;
        }
        pos += (size_t) n;
    }
    snprintf(out + pos, len - pos, ")");
}
