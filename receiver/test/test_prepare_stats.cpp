#include <array>
#include <chrono>
#include <cstdint>
#include <limits>
#include <string_view>

#include <unity.h>

#include "prepare_stats.hpp"
#include "stats_json.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using namespace std::chrono_literals;
using receiver::PrepareResult;
using receiver::ReplyError;

void TestPrepareDurations() {
  receiver::DurationStats stats{};
  receiver::Record(stats, 0us);
  receiver::Record(stats, 700us);
  receiver::Record(stats, 17us);
  receiver::Record(stats, -1us);
  TEST_ASSERT_EQUAL_UINT32(3, stats.count);
  TEST_ASSERT_TRUE(stats.total_us == 717);
  TEST_ASSERT_EQUAL_UINT32(700, stats.max_us);
}

void TestLongDurationRetainsTotal() {
  receiver::DurationStats stats{};
  receiver::Record(stats, 5'000'000'000us);
  receiver::Record(stats, 10us);
  TEST_ASSERT_TRUE(stats.total_us == 5'000'000'010ULL);
  TEST_ASSERT_EQUAL_UINT32(std::numeric_limits<std::uint32_t>::max(), stats.max_us);
}

void TestPrepareOutcomes() {
  receiver::PrepareStats stats{};
  receiver::RecordPrepare(stats, PrepareResult::Stored, 13us, 2us);
  receiver::RecordPrepare(stats, PrepareResult::Duplicate, 200us, 3us);
  receiver::RecordPrepare(stats, PrepareResult::Conflict, 10us, 1us);
  TEST_ASSERT_EQUAL_UINT32(1, stats.stored);
  TEST_ASSERT_EQUAL_UINT32(1, stats.duplicates);
  TEST_ASSERT_EQUAL_UINT32(1, stats.rejected);
  TEST_ASSERT_EQUAL_UINT32(3, stats.queue.count);
  TEST_ASSERT_TRUE(stats.queue.total_us == 223);
  TEST_ASSERT_EQUAL_UINT32(200, stats.queue.max_us);
  TEST_ASSERT_EQUAL_UINT32(3, stats.processing.count);
  TEST_ASSERT_TRUE(stats.processing.total_us == 6);
  TEST_ASSERT_EQUAL_UINT32(0, stats.ack.count);
}

void TestResponseFailuresAreDistinct() {
  receiver::PrepareStats stats{};
  receiver::RecordReply(stats, std::unexpected{ReplyError::Peer}, 1us);
  TEST_ASSERT_EQUAL_UINT32(1, stats.peer_errors);
  receiver::RecordReply(stats, std::unexpected{ReplyError::Send}, 2us);
  TEST_ASSERT_EQUAL_UINT32(1, stats.send_errors);
  receiver::RecordReply(stats, std::unexpected{ReplyError::Delivery}, 30ms);
  TEST_ASSERT_EQUAL_UINT32(1, stats.ack_failed);
  TEST_ASSERT_EQUAL_UINT32(0, stats.ack_sent);
  receiver::RecordReply(stats, {}, 2ms);
  TEST_ASSERT_EQUAL_UINT32(1, stats.ack_sent);
  TEST_ASSERT_EQUAL_UINT32(4, stats.ack.count);
  TEST_ASSERT_TRUE(stats.ack.total_us == 32'003);
  TEST_ASSERT_EQUAL_UINT32(30'000, stats.ack.max_us);
  TEST_ASSERT_EQUAL_UINT32(0, stats.processing.count);
}

void TestDuplicateAfterLostAck() {
  receiver::PrepareStats stats{};
  receiver::RecordPrepare(stats, PrepareResult::Stored, 5us, 3us);
  receiver::RecordReply(stats, std::unexpected{ReplyError::Delivery}, 31ms);
  receiver::RecordPrepare(stats, PrepareResult::Duplicate, 8us, 4us);
  receiver::RecordReply(stats, {}, 1700us);
  TEST_ASSERT_EQUAL_UINT32(1, stats.stored);
  TEST_ASSERT_EQUAL_UINT32(1, stats.duplicates);
  TEST_ASSERT_EQUAL_UINT32(1, stats.ack_failed);
  TEST_ASSERT_EQUAL_UINT32(1, stats.ack_sent);
  TEST_ASSERT_EQUAL_UINT32(2, stats.ack.count);
}

void TestRssiIncludesRetriesAndMissingMetadata() {
  receiver::PrepareStats stats{};
  receiver::RecordReception(stats, std::nullopt);
  TEST_ASSERT_EQUAL_UINT32(0, stats.rssi.count);
  receiver::RecordReception(stats, -71);
  TEST_ASSERT_EQUAL_INT(-71, stats.rssi.max_dbm);
  receiver::RecordReception(stats, -42);
  receiver::RecordReception(stats, -71);
  receiver::RecordReception(stats, -94);
  TEST_ASSERT_EQUAL_UINT32(5, stats.received);
  TEST_ASSERT_EQUAL_UINT32(4, stats.rssi.count);
  TEST_ASSERT_EQUAL_INT(-94, stats.rssi.min_dbm);
  TEST_ASSERT_EQUAL_INT(-42, stats.rssi.max_dbm);
  TEST_ASSERT_TRUE(stats.rssi.total_dbm == -278);
}

void TestNewRssiWindowKeepsCounters() {
  receiver::PrepareStats stats{};
  receiver::RecordReception(stats, -27);
  receiver::RecordPrepare(stats, PrepareResult::Stored, 13us, 2us);
  receiver::BeginRssiWindow(stats);
  TEST_ASSERT_EQUAL_UINT32(1, stats.received);
  TEST_ASSERT_EQUAL_UINT32(1, stats.stored);
  TEST_ASSERT_TRUE(stats.queue.total_us == 13);
  TEST_ASSERT_EQUAL_UINT32(0, stats.rssi.count);
  TEST_ASSERT_TRUE(stats.rssi.total_dbm == 0);
  receiver::RecordReception(stats, -83);
  TEST_ASSERT_EQUAL_INT(-83, stats.rssi.min_dbm);
  TEST_ASSERT_EQUAL_INT(-83, stats.rssi.max_dbm);
  receiver::BeginRssiWindow(stats);
  TEST_ASSERT_EQUAL_UINT32(2, stats.rssi.window);
}

void TestRssiZeroIsASample() {
  receiver::PrepareStats stats{};
  receiver::RecordReception(stats, 0);
  receiver::RecordReception(stats, -128);
  TEST_ASSERT_EQUAL_UINT32(2, stats.rssi.count);
  TEST_ASSERT_EQUAL_INT(0, stats.rssi.max_dbm);
  TEST_ASSERT_TRUE(stats.rssi.total_dbm == -128);
}

void TestStatsJson() {
  constexpr receiver::PrepareStats stats{
    1, 2, 3, 4, 5, 6, 7, 8, 9, {10, 11, 12}, {13, 14, 15}, {16, 5'000'000'000ULL, 18},
    {7, 1, -64, -64, -64}
  };
  constexpr std::string_view expected{
    R"({"prepare":{"received":1,"queue_dropped":2,"stored":3,"duplicates":4,)"
    R"("rejected":5,"peer_errors":6,"send_errors":7,"ack_failed":8,"ack_sent":9,)"
    R"("rssi":{"window":7,"count":1,"total_dbm":-64,"min_dbm":-64,"max_dbm":-64},)"
    R"("queue":{"count":10,"total_us":11,"max_us":12},)"
    R"("processing":{"count":13,"total_us":14,"max_us":15},)"
    R"("ack":{"count":16,"total_us":5000000000,"max_us":18}},)"
    R"("go":{"received":20,"queue_dropped":1,"rejected":2,"unknown":3,)"
    R"("duplicates":4,"output_full":5,"submitted":5,"applied":5,)"
    R"("repeated_applications":1,"processing":{"count":5,"total_us":90,"max_us":30},)"
    R"("application":{"count":5,"total_us":100,"max_us":40}}})" "\n"
  };
  receiver::StatsJson buffer{};
  constexpr receiver::GoStats go{
    20, 1, 2, 3, 4, 5, 5, 5, 1, {5, 90, 30}, {5, 100, 40}
  };
  TEST_ASSERT_TRUE(receiver::FormatStats(buffer, {stats, go}) == expected);
  const auto empty{receiver::FormatStats(buffer, {})};
  TEST_ASSERT_TRUE(empty.starts_with(R"({"prepare":{"received":0,)"));
  TEST_ASSERT_TRUE(empty.ends_with(R"("max_us":0}}})" "\n"));
}

void TestStatsJsonCapacity() {
  constexpr auto max{std::numeric_limits<std::uint32_t>::max()};
  constexpr receiver::DurationStats duration{
    max, std::numeric_limits<std::uint64_t>::max(), max
  };
  constexpr receiver::PrepareStats stats{
    max, max, max, max, max, max, max, max, max, duration, duration, duration,
    {max, max, std::numeric_limits<std::int64_t>::min(), -128, -128}
  };
  receiver::StatsJson buffer{};
  constexpr receiver::GoStats go{
    max, max, max, max, max, max, max, max, max, duration, duration
  };
  const auto json{receiver::FormatStats(buffer, {stats, go})};
  TEST_ASSERT_TRUE(json.ends_with("}}}\n"));
  TEST_ASSERT_TRUE(json.find("18446744073709551615") != std::string_view::npos);
}

}  // namespace

int RunPrepareStatsTests() {
  UNITY_BEGIN();
  RUN_TEST(TestPrepareDurations);
  RUN_TEST(TestLongDurationRetainsTotal);
  RUN_TEST(TestPrepareOutcomes);
  RUN_TEST(TestResponseFailuresAreDistinct);
  RUN_TEST(TestDuplicateAfterLostAck);
  RUN_TEST(TestRssiIncludesRetriesAndMissingMetadata);
  RUN_TEST(TestNewRssiWindowKeepsCounters);
  RUN_TEST(TestRssiZeroIsASample);
  RUN_TEST(TestStatsJson);
  RUN_TEST(TestStatsJsonCapacity);
  return UNITY_END();
}

}  // namespace tests
