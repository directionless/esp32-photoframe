// What the heap watch logs at internal RAM's low point: who holds it.

#include <gtest/gtest.h>

#include <cstring>
#include <string>

extern "C" {
#include "heap_watch_report.h"
}

namespace
{

heap_watch_task_t task(const char *name, size_t bytes, size_t blocks)
{
    heap_watch_task_t t;
    memset(&t, 0, sizeof(t));
    strncpy(t.name, name, sizeof(t.name) - 1);
    t.bytes = bytes;
    t.blocks = blocks;
    return t;
}

std::string format(const heap_watch_task_t &t, size_t len = HEAP_WATCH_LINE_MAX)
{
    char out[HEAP_WATCH_LINE_MAX];
    memset(out, 'x', sizeof(out));
    heap_watch_format_task(&t, out, len);
    return out;
}

TEST(HeapWatchNewLow, FirstSampleAlwaysSnapshots)
{
    EXPECT_TRUE(heap_watch_is_new_low(150000, 0, 2048));
}

TEST(HeapWatchNewLow, OnlyAStepBelowTheLastSnapshot)
{
    EXPECT_FALSE(heap_watch_is_new_low(100000, 100000, 2048));
    EXPECT_FALSE(heap_watch_is_new_low(98000, 100000, 2048));
    EXPECT_TRUE(heap_watch_is_new_low(97952, 100000, 2048));
    EXPECT_FALSE(heap_watch_is_new_low(120000, 100000, 2048));
}

TEST(HeapWatchBlocks, KeepsTheLargestBiggestFirst)
{
    heap_watch_task_t t = task("wifi", 0, 0);
    for (uint32_t size : {100u, 16384u, 40u, 6144u, 4096u, 6144u, 32u}) {
        heap_watch_note_block(&t, size);
    }
    EXPECT_EQ(t.top[0], 16384u);
    EXPECT_EQ(t.top[1], 6144u);
    EXPECT_EQ(t.top[2], 6144u);
    EXPECT_EQ(t.top[3], 4096u);
}

TEST(HeapWatchBlocks, FewerBlocksThanSlots)
{
    heap_watch_task_t t = task("main", 0, 0);
    heap_watch_note_block(&t, 10);
    heap_watch_note_block(&t, 30);
    EXPECT_EQ(t.top[0], 30u);
    EXPECT_EQ(t.top[1], 10u);
    EXPECT_EQ(t.top[2], 0u);
}

TEST(HeapWatchRank, BiggestHoldersFirst)
{
    heap_watch_task_t tasks[] = {task("main", 2000, 5), task("wifi", 34512, 52),
                                 task("httpd", 0, 0), task("tiT", 12000, 20)};
    heap_watch_rank(tasks, 4);
    EXPECT_STREQ(tasks[0].name, "wifi");
    EXPECT_STREQ(tasks[1].name, "tiT");
    EXPECT_STREQ(tasks[2].name, "main");
    EXPECT_STREQ(tasks[3].name, "httpd");
}

TEST(HeapWatchFormat, WithBlocks)
{
    heap_watch_task_t t = task("wifi", 34512, 52);
    t.top[0] = 16384;
    t.top[1] = 6144;
    t.top[2] = 4096;
    t.top[3] = 1664;
    EXPECT_EQ(format(t), "wifi 34512 B in 52 blocks (largest 16384 6144 4096 1664)");
}

TEST(HeapWatchFormat, OneBlock)
{
    heap_watch_task_t t = task("ota_check", 300, 1);
    t.top[0] = 300;
    EXPECT_EQ(format(t), "ota_check 300 B in 1 block (largest 300)");
}

TEST(HeapWatchFormat, NoBlockSizes)
{
    EXPECT_EQ(format(task("main", 512, 3)), "main 512 B in 3 blocks");
}

TEST(HeapWatchFormat, FullLengthNameIsBounded)
{
    heap_watch_task_t t = task("", 1, 1);
    memset(t.name, 'n', sizeof(t.name));  // no terminator
    EXPECT_EQ(format(t), std::string(HEAP_WATCH_NAME_LEN, 'n') + " 1 B in 1 block");
}

TEST(HeapWatchFormat, TruncatesToTheBuffer)
{
    heap_watch_task_t t = task("wifi", 34512, 52);
    t.top[0] = 16384;
    t.top[1] = 6144;
    EXPECT_EQ(format(t, 12), "wifi 34512 ");
    EXPECT_EQ(format(t, 31), "wifi 34512 B in 52 blocks (lar");
}

}  // namespace
