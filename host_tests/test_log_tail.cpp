// The log tail kept in RTC memory: what the next boot saves of the lines a
// hang or crash kept from reaching storage.

#include <gtest/gtest.h>

#include <cstring>
#include <string>

extern "C" {
#include "log_tail.h"
}

namespace
{

struct Unsynced {
    std::string text;
    uint32_t lost;
};

Unsynced unsynced(const log_tail_t &t, size_t max = LOG_TAIL_SIZE)
{
    std::string out(LOG_TAIL_SIZE, '\0');
    uint32_t lost = 12345;
    size_t n = log_tail_unsynced(&t, out.data(), max, &lost);
    out.resize(n);
    return {out, lost};
}

void append(log_tail_t &t, const std::string &s)
{
    log_tail_append(&t, s.data(), s.size());
}

TEST(LogTail, FreshTailIsValidAndEmpty)
{
    log_tail_t t;
    log_tail_init(&t);
    EXPECT_TRUE(log_tail_valid(&t));
    EXPECT_EQ(unsynced(t).text, "");
    EXPECT_EQ(unsynced(t).lost, 0u);
}

TEST(LogTail, LeftoverRamIsInvalid)
{
    log_tail_t t;
    memset(&t, 0xa5, sizeof(t));
    EXPECT_FALSE(log_tail_valid(&t));
    memset(&t, 0, sizeof(t));
    EXPECT_FALSE(log_tail_valid(&t));
    EXPECT_EQ(unsynced(t).text, "");
}

TEST(LogTail, TornHeaderIsInvalid)
{
    log_tail_t t;
    log_tail_init(&t);
    append(t, "I (1) a: one\n");
    t.written += 5;  // a reset between the count and the seal
    EXPECT_FALSE(log_tail_valid(&t));
}

TEST(LogTail, SyncingMoreThanWrittenIsCapped)
{
    log_tail_t t;
    log_tail_init(&t);
    append(t, "abc");
    log_tail_mark_synced(&t, 10);
    EXPECT_TRUE(log_tail_valid(&t));
    append(t, "def");
    EXPECT_EQ(unsynced(t).text, "def");
}

TEST(LogTail, ReturnsWhatWasNotSynced)
{
    log_tail_t t;
    log_tail_init(&t);
    append(t, "I (1) a: saved\n");
    log_tail_mark_synced(&t, 15);
    append(t, "I (2) a: lost in the hang\n");
    Unsynced u = unsynced(t);
    EXPECT_EQ(u.text, "I (2) a: lost in the hang\n");
    EXPECT_EQ(u.lost, 0u);
}

TEST(LogTail, EverythingSyncedLeavesNothing)
{
    log_tail_t t;
    log_tail_init(&t);
    append(t, "one\ntwo\n");
    log_tail_mark_synced(&t, 8);
    EXPECT_EQ(unsynced(t).text, "");
}

TEST(LogTail, WrapsAroundAndCountsWhatWasOverwritten)
{
    log_tail_t t;
    log_tail_init(&t);
    std::string all;
    for (int i = 0; all.size() < LOG_TAIL_SIZE + 1000; i++) {
        std::string line = "I (" + std::to_string(i) + ") tag: line\n";
        append(t, line);
        all += line;
    }
    Unsynced u = unsynced(t);
    EXPECT_EQ(u.text, all.substr(all.size() - LOG_TAIL_SIZE));
    EXPECT_EQ(u.lost, all.size() - LOG_TAIL_SIZE);
}

TEST(LogTail, UnsyncedAcrossTheWrapPoint)
{
    log_tail_t t;
    log_tail_init(&t);
    std::string pad(LOG_TAIL_SIZE - 4, 'p');
    append(t, pad);
    log_tail_mark_synced(&t, pad.size());
    append(t, "0123456789");
    EXPECT_EQ(unsynced(t).text, "0123456789");
}

TEST(LogTail, SmallOutputKeepsTheNewest)
{
    log_tail_t t;
    log_tail_init(&t);
    append(t, "oldest...newest");
    Unsynced u = unsynced(t, 6);
    EXPECT_EQ(u.text, "newest");
    EXPECT_EQ(u.lost, 9u);
}

TEST(LogTail, AppendLargerThanTheTailKeepsItsEnd)
{
    log_tail_t t;
    log_tail_init(&t);
    std::string big(LOG_TAIL_SIZE + 10, 'a');
    big.replace(big.size() - 3, 3, "end");
    append(t, big);
    Unsynced u = unsynced(t);
    EXPECT_EQ(u.text.size(), (size_t) LOG_TAIL_SIZE);
    EXPECT_EQ(u.text.substr(u.text.size() - 3), "end");
    EXPECT_EQ(u.lost, 10u);
}

TEST(LogLineUrgent, WarningsAndErrors)
{
    auto urgent = [](const std::string &s) { return log_line_is_urgent(s.data(), s.size()); };
    EXPECT_TRUE(urgent("W (123) utils: careful\n"));
    EXPECT_TRUE(urgent("E (123) utils: broke\n"));
    EXPECT_TRUE(urgent("\033[0;33mW (123) utils: careful\033[0m\n"));
    EXPECT_FALSE(urgent("I (123) utils: fine\n"));
    EXPECT_FALSE(urgent("D (123) utils: chatty\n"));
    EXPECT_FALSE(urgent("Wifi text without a level\n"));
    EXPECT_FALSE(urgent("W"));
    EXPECT_FALSE(urgent(""));
    EXPECT_FALSE(urgent("\033[0;33"));
}

}  // namespace
