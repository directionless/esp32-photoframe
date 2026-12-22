#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The newest log output, kept in memory that survives a reset (a panic, a
// watchdog, deep sleep) next to a count of how much of it reached storage. The
// next boot saves what never did: the lines just before a hang or a crash,
// which the file loses because they were still waiting to be written.
//
// Kept free of ESP-IDF headers so it is host-tested; debug_log.c places one in
// RTC memory.

#define LOG_TAIL_SIZE 3072

typedef struct {
    uint32_t magic;
    uint32_t written;  // bytes ever appended
    uint32_t synced;   // of those, bytes known to be on storage
    uint32_t check;    // ties the fields together, so leftover RAM reads as invalid
    char buf[LOG_TAIL_SIZE];
} log_tail_t;

// Start empty.
void log_tail_init(log_tail_t *t);

// Whether t holds a tail written by log_tail_init/append, rather than whatever
// RAM held at power-on or a header torn by a reset mid-update.
bool log_tail_valid(const log_tail_t *t);

void log_tail_append(log_tail_t *t, const char *data, size_t len);

// n more bytes reached storage (or were thrown away on purpose).
void log_tail_mark_synced(log_tail_t *t, uint32_t n);

// Copies the bytes that never reached storage, oldest first, into out (at most
// max, the newest kept when more are left). *lost gets the unsaved bytes that
// are gone: overwritten in the tail, or left out for lack of room. Returns the
// count copied; 0 for an invalid tail.
size_t log_tail_unsynced(const log_tail_t *t, char *out, size_t max, uint32_t *lost);

// A warning or an error ("W (123) tag: ...", maybe after a color code): worth
// writing to storage straight away.
bool log_line_is_urgent(const char *line, size_t len);
