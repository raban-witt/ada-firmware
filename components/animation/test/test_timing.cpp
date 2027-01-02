#include <cstdint>
#include <limits>

#include <unity.h>

#include "animation/timing.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Duration;
using animation::Easing;
using animation::EasingCache;
using animation::Timestamp;

namespace timing = animation::timing;

void TestBeforeAndAtStart() {
  EasingCache cache{};
  TEST_ASSERT_FALSE(timing::IsFinished(100, 200, 99));
  TEST_ASSERT_FALSE(timing::IsFinished(100, 200, 100));
  TEST_ASSERT_EQUAL_UINT32(200, timing::Remaining(100, 200, 99));
  TEST_ASSERT_EQUAL_UINT32(200, timing::Remaining(100, 200, 100));
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(100, 99), 200, Easing::Linear, cache) == 0.0f
  );
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(100, 100), 200, Easing::Linear, cache) == 0.0f
  );
}

void TestRemainingUsesTimeIndependentOfEasing() {
  EasingCache cache{};
  const auto elapsed{timing::Elapsed(100, 200)};

  TEST_ASSERT_TRUE(
    timing::FactorAt(elapsed, 200, Easing::Linear, cache) == 0.5f
  );
  TEST_ASSERT_TRUE(
    timing::FactorAt(elapsed, 200, Easing::QuadIn, cache) == 0.25f
  );
  TEST_ASSERT_EQUAL_UINT32(100, timing::Remaining(100, 200, 200));
  TEST_ASSERT_EQUAL_UINT32(1, timing::Remaining(100, 200, 299));
  TEST_ASSERT_FALSE(timing::IsFinished(100, 200, 299));
}

void TestAtAndAfterEnd() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(timing::IsFinished(100, 200, 300));
  TEST_ASSERT_TRUE(timing::IsFinished(100, 200, 301));
  TEST_ASSERT_EQUAL_UINT32(0, timing::Remaining(100, 200, 300));
  TEST_ASSERT_EQUAL_UINT32(0, timing::Remaining(100, 200, 301));
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(100, 300), 200, Easing::Linear, cache) == 1.0f
  );
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(100, 301), 200, Easing::Linear, cache) == 1.0f
  );
}

void TestZeroDurationIsImmediateEvenBeforeStart() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(timing::IsFinished(100, 0, 99));
  TEST_ASSERT_EQUAL_UINT32(0, timing::Remaining(100, 0, 99));
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(100, 99), 0, Easing::Linear, cache) == 1.0f
  );
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(100, 100), 0, Easing::Linear, cache) == 1.0f
  );
}

void TestFactorPreservesOvershoot() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(100, 150), 200, Easing::BackIn, cache) < 0.0f
  );
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(100, 250), 200, Easing::BackOut, cache) > 1.0f
  );
  TEST_ASSERT_FALSE(timing::IsFinished(100, 200, 250));
}

void TestTimingAcrossZero() {
  EasingCache cache{};
  TEST_ASSERT_EQUAL_UINT32(100, timing::Remaining(-100, 200, 0));
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(-100, 0), 200, Easing::Linear, cache) == 0.5f
  );
  TEST_ASSERT_TRUE(timing::IsFinished(-100, 200, 100));
}

void TestExtremeTimestampsAndMaximumDuration() {
  constexpr auto first{std::numeric_limits<Timestamp>::min()};
  constexpr auto last{std::numeric_limits<Timestamp>::max()};
  constexpr auto duration{std::numeric_limits<Duration>::max()};
  EasingCache cache{};

  TEST_ASSERT_TRUE(timing::Elapsed(first, last) == std::numeric_limits<std::uint64_t>::max());
  TEST_ASSERT_EQUAL_UINT32(duration, timing::Remaining(first, duration, first));
  TEST_ASSERT_EQUAL_UINT32(1, timing::Remaining(first, duration, first + duration - 1));
  TEST_ASSERT_FALSE(timing::IsFinished(first, duration, first + duration - 1));
  TEST_ASSERT_TRUE(timing::IsFinished(first, duration, first + duration));
  TEST_ASSERT_TRUE(timing::IsFinished(first, duration, last));
  TEST_ASSERT_EQUAL_UINT32(0, timing::Remaining(first, duration, last));
  TEST_ASSERT_TRUE(
    timing::FactorAt(timing::Elapsed(first, last), duration, Easing::Linear, cache) == 1.0f
  );
}

}  // namespace

int RunTimingTests() {
  UNITY_BEGIN();

  RUN_TEST(TestBeforeAndAtStart);
  RUN_TEST(TestRemainingUsesTimeIndependentOfEasing);
  RUN_TEST(TestAtAndAfterEnd);
  RUN_TEST(TestZeroDurationIsImmediateEvenBeforeStart);
  RUN_TEST(TestFactorPreservesOvershoot);
  RUN_TEST(TestTimingAcrossZero);
  RUN_TEST(TestExtremeTimestampsAndMaximumDuration);

  return UNITY_END();
}

}  // namespace tests
