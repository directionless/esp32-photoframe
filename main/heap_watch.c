#include "heap_watch.h"

#include "sdkconfig.h"

#if CONFIG_HEAP_TASK_TRACKING && CONFIG_FREERTOS_USE_TRACE_FACILITY

#include <string.h>

#include "esp_heap_caps.h"
#include "esp_heap_task_info.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "heap_watch_report.h"

#define SAMPLE_PERIOD_US 20000
#define SNAPSHOT_STEP 2048  // bytes below the last snapshot before another
#define MAX_TASKS 40
#define MAX_BLOCKS 1024
#define INTERNAL_CAPS (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)

static const char *TAG = "heap_watch";

// All in PSRAM where there is any: this is about internal RAM running out
static heap_task_totals_t *s_totals;
static heap_task_block_t *s_blocks;
static TaskStatus_t *s_live;
static heap_watch_task_t *s_snap;
static size_t s_snap_count;
static size_t s_unattributed;  // internal RAM in use that no task's blocks account for
static size_t s_low_free;
static size_t s_low_largest;
static int64_t s_low_at_us;
static bool s_blocks_truncated;
static SemaphoreHandle_t s_lock;

static void *psram_first(size_t size)
{
    return heap_caps_calloc_prefer(1, size, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT);
}

static void name_of(TaskHandle_t task, UBaseType_t n_live, char *out)
{
    const char *name = "(ended task)";
    if (task == NULL) {
        name = "(no task)";  // before the scheduler, or from an ISR
    } else {
        for (UBaseType_t i = 0; i < n_live; i++) {
            if (s_live[i].xHandle == task) {
                name = s_live[i].pcTaskName;
                break;
            }
        }
    }
    strncpy(out, name, HEAP_WATCH_NAME_LEN);  // may fill it without a terminator
}

// Caller holds s_lock
static void snapshot(size_t free)
{
    // Handles of live tasks; a block's task may have ended, and its handle
    // must not be read through
    UBaseType_t n_live = uxTaskGetSystemState(s_live, MAX_TASKS, NULL);

    size_t n_totals = 0;
    heap_task_info_params_t params = {0};
    params.caps[0] = MALLOC_CAP_INTERNAL;
    params.mask[0] = MALLOC_CAP_INTERNAL;
    // caps[1] and mask[1] left 0: every other region, PSRAM
    params.totals = s_totals;
    params.num_totals = &n_totals;
    params.max_totals = MAX_TASKS;
    params.blocks = s_blocks;
    params.max_blocks = MAX_BLOCKS;
    size_t n_blocks = heap_caps_get_per_task_info(&params);

    size_t attributed = 0;
    s_snap_count = 0;
    for (size_t i = 0; i < n_totals && s_snap_count < MAX_TASKS; i++) {
        if (s_totals[i].size[0] == 0) {
            continue;
        }
        heap_watch_task_t *t = &s_snap[s_snap_count++];
        memset(t, 0, sizeof(*t));
        name_of(s_totals[i].task, n_live, t->name);
        t->bytes = s_totals[i].size[0];
        t->blocks = s_totals[i].count[0];
        attributed += t->bytes;
        for (size_t b = 0; b < n_blocks; b++) {
            if (s_blocks[b].task == s_totals[i].task && esp_ptr_internal(s_blocks[b].address)) {
                heap_watch_note_block(t, s_blocks[b].size);
            }
        }
    }
    heap_watch_rank(s_snap, s_snap_count);

    size_t used = heap_caps_get_total_size(INTERNAL_CAPS) - free;
    s_unattributed = used > attributed ? used - attributed : 0;
    s_blocks_truncated = n_blocks >= MAX_BLOCKS;
    s_low_free = free;
    s_low_largest = heap_caps_get_largest_free_block(INTERNAL_CAPS);
    s_low_at_us = esp_timer_get_time();
}

static void sample(void *arg)
{
    size_t free = heap_caps_get_free_size(INTERNAL_CAPS);
    if (heap_watch_is_new_low(free, s_low_free, SNAPSHOT_STEP) && xSemaphoreTake(s_lock, 0)) {
        snapshot(free);
        xSemaphoreGive(s_lock);
    }
}

void heap_watch_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_totals = psram_first(MAX_TASKS * sizeof(*s_totals));
    s_blocks = psram_first(MAX_BLOCKS * sizeof(*s_blocks));
    s_live = psram_first(MAX_TASKS * sizeof(*s_live));
    s_snap = psram_first(MAX_TASKS * sizeof(*s_snap));
    if (!s_lock || !s_totals || !s_blocks || !s_live || !s_snap) {
        ESP_LOGW(TAG, "Not watching internal RAM: out of memory");
        return;
    }
    esp_timer_create_args_t args = {
        .callback = sample,
        .name = "heap_watch",
    };
    esp_timer_handle_t timer;
    if (esp_timer_create(&args, &timer) != ESP_OK ||
        esp_timer_start_periodic(timer, SAMPLE_PERIOD_US) != ESP_OK) {
        ESP_LOGW(TAG, "Not watching internal RAM: no timer");
        return;
    }
    ESP_LOGI(TAG, "Watching internal RAM every %d ms", SAMPLE_PERIOD_US / 1000);
}

void heap_watch_log(const char *tag)
{
    if (!s_lock || xSemaphoreTake(s_lock, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return;
    }
    if (s_low_free == 0) {
        xSemaphoreGive(s_lock);
        return;
    }
    ESP_LOGI(tag,
             "Internal RAM low point: %u free, %u largest, at %lld ms (lowest ever %u, between "
             "samples); held by:",
             (unsigned) s_low_free, (unsigned) s_low_largest, (long long) (s_low_at_us / 1000),
             (unsigned) heap_caps_get_minimum_free_size(INTERNAL_CAPS));
    char line[HEAP_WATCH_LINE_MAX];
    for (size_t i = 0; i < s_snap_count; i++) {
        heap_watch_format_task(&s_snap[i], line, sizeof(line));
        ESP_LOGI(tag, "  %s", line);
    }
    ESP_LOGI(tag, "  not in any task's blocks: %u B (allocator overhead, static allocations)%s",
             (unsigned) s_unattributed, s_blocks_truncated ? "; block list truncated" : "");
    xSemaphoreGive(s_lock);
}

#else

void heap_watch_start(void) {}

void heap_watch_log(const char *tag)
{
    (void) tag;
}

#endif
