#include <chrono>
#include <cstdint>
#include <type_traits>

#include <unity.h>

#include "tests.hpp"
#include "timing/time.hpp"

namespace tests {
namespace {

using namespace std::chrono_literals;

using timing::Duration;
using timing::LocalTime;

static_assert(LocalTime::clock::is_steady);
static_assert(std::is_same_v<decltype(timing::Now()), LocalTime>);
static_assert(sizeof(LocalTime) == sizeof(std::int64_t));
static_assert(std::is_trivially_copyable_v<LocalTime>);
static_assert(!std::is_constructible_v<LocalTime, std::int64_t>);

void TestMicrosecondUnits() {
  const LocalTime time{2s + 30ms + 5us};
  TEST_ASSERT_TRUE(time.time_since_epoch().count() == 2'030'005);
}

void TestLocalDeadline() {
  const LocalTime received{3s};
  const auto deadline{received + 2ms};
  const auto processed{received + 750us};
  TEST_ASSERT_TRUE(deadline - processed == 1250us);
  TEST_ASSERT_TRUE(deadline - (received + 3ms) == -1ms);
}

void TestLongUptime() {
  const LocalTime start{48h};
  const LocalTime end{48h + 1us};
  TEST_ASSERT_TRUE(start.time_since_epoch().count() == 172'800'000'000LL);
  TEST_ASSERT_TRUE(end - start == Duration{1});
}

void TestNowIsNondecreasing() {
  const auto first{timing::Now()};
  const auto second{timing::Now()};
  TEST_ASSERT_TRUE(second >= first);
}

}  // namespace

int RunTimeTests() {
  UNITY_BEGIN();

  RUN_TEST(TestMicrosecondUnits);
  RUN_TEST(TestLocalDeadline);
  RUN_TEST(TestLongUptime);
  RUN_TEST(TestNowIsNondecreasing);

  return UNITY_END();
}

}  // namespace tests
