#include "log_tail.h"

#include <string.h>

#define LOG_TAIL_MAGIC 0x4c6f6754u  // "LogT"

static uint32_t check_of(const log_tail_t *t)
{
    return t->magic ^ (t->written * 2654435761u) ^ ~t->synced;
}

static void seal(log_tail_t *t)
{
    t->check = check_of(t);
}

void log_tail_init(log_tail_t *t)
{
    t->magic = LOG_TAIL_MAGIC;
    t->written = 0;
    t->synced = 0;
    seal(t);
}

bool log_tail_valid(const log_tail_t *t)
{
    return t->magic == LOG_TAIL_MAGIC && t->check == check_of(t) &&
           (uint32_t) (t->written - t->synced) <= t->written;
}

void log_tail_append(log_tail_t *t, const char *data, size_t len)
{
    if (len > LOG_TAIL_SIZE) {
        // Only the end of it fits; the rest still counts as written
        t->written += (uint32_t) (len - LOG_TAIL_SIZE);
        data += len - LOG_TAIL_SIZE;
        len = LOG_TAIL_SIZE;
    }
    size_t pos = t->written % LOG_TAIL_SIZE;
    size_t first = LOG_TAIL_SIZE - pos;
    if (first > len) {
        first = len;
    }
    memcpy(t->buf + pos, data, first);
    memcpy(t->buf, data + first, len - first);
    t->written += (uint32_t) len;
    seal(t);
}

void log_tail_mark_synced(log_tail_t *t, uint32_t n)
{
    uint32_t unsynced = t->written - t->synced;
    t->synced += n < unsynced ? n : unsynced;
    seal(t);
}

size_t log_tail_unsynced(const log_tail_t *t, char *out, size_t max, uint32_t *lost)
{
    *lost = 0;
    if (!log_tail_valid(t)) {
        return 0;
    }
    uint32_t unsynced = t->written - t->synced;
    size_t n = unsynced < LOG_TAIL_SIZE ? unsynced : LOG_TAIL_SIZE;
    if (n > max) {
        n = max;
    }
    size_t start = (t->written - n) % LOG_TAIL_SIZE;
    size_t first = LOG_TAIL_SIZE - start;
    if (first > n) {
        first = n;
    }
    memcpy(out, t->buf + start, first);
    memcpy(out + first, t->buf, n - first);
    *lost = unsynced - (uint32_t) n;
    return n;
}

bool log_line_is_urgent(const char *line, size_t len)
{
    size_t i = 0;
    // An ANSI color code: ESC '[' ... 'm'
    if (len > 1 && line[0] == '\033' && line[1] == '[') {
        for (i = 2; i < len && line[i] != 'm'; i++) {
        }
        i++;
    }
    return i + 1 < len && (line[i] == 'W' || line[i] == 'E') && line[i + 1] == ' ';
}
