#pragma once

// Who holds internal RAM at its lowest point this wake. A build with
// CONFIG_HEAP_TASK_TRACKING and CONFIG_FREERTOS_USE_TRACE_FACILITY samples
// free internal RAM every 20 ms, and at each new low records how much each
// task's allocations hold and their largest blocks. Other builds do nothing.
//
// Internal RAM running out aborted Wi-Fi in #186; the "min" of the heap lines
// says how low it went, this says what it went to.

// Start sampling. Call once at boot, early: the sampler's timer and buffers
// are allocated here.
void heap_watch_start(void);

// Log the low point and its holders under tag, biggest first.
void heap_watch_log(const char *tag);
