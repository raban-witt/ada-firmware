#include <limits>

#include <unity.h>

#include "animation/timing.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Duration;
using animation::Easing;
using animation::EasingCache;
using animation::ResolveEasing;
using animation::Timing;
using animation::Timestamp;

constexpr Timing kTiming{.start = 100, .duration = 200};

void TestBeforeAndAtStart() {
  EasingCache cache{};
  TEST_ASSERT_FALSE(kTiming.IsFinished(99));
  TEST_ASSERT_FALSE(kTiming.IsFinished(100));
  TEST_ASSERT_EQUAL_UINT32(200, kTiming.Remaining(99));
  TEST_ASSERT_EQUAL_UINT32(200, kTiming.Remaining(100));
  TEST_ASSERT_TRUE(kTiming.FactorAt(99, cache) == 0.0f);
  TEST_ASSERT_TRUE(kTiming.FactorAt(100, cache) == 0.0f);
}

void TestRemainingUsesTimeIndependentOfEasing() {
  EasingCache cache{};
  auto quad{kTiming};
  quad.easing = ResolveEasing(Easing::QuadIn);

  TEST_ASSERT_TRUE(kTiming.FactorAt(200, cache) == 0.5f);
  TEST_ASSERT_TRUE(quad.FactorAt(200, cache) == 0.25f);
  TEST_ASSERT_EQUAL_UINT32(100, quad.Remaining(200));
  TEST_ASSERT_EQUAL_UINT32(1, quad.Remaining(299));
  TEST_ASSERT_FALSE(quad.IsFinished(299));
}

void TestAtAndAfterEnd() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(kTiming.IsFinished(300));
  TEST_ASSERT_TRUE(kTiming.IsFinished(301));
  TEST_ASSERT_EQUAL_UINT32(0, kTiming.Remaining(300));
  TEST_ASSERT_EQUAL_UINT32(0, kTiming.Remaining(301));
  TEST_ASSERT_TRUE(kTiming.FactorAt(300, cache) == 1.0f);
  TEST_ASSERT_TRUE(kTiming.FactorAt(301, cache) == 1.0f);
}

void TestZeroDurationIsImmediateEvenBeforeStart() {
  constexpr Timing instant{.start = 100};
  EasingCache cache{};
  TEST_ASSERT_TRUE(instant.IsFinished(99));
  TEST_ASSERT_EQUAL_UINT32(0, instant.Remaining(99));
  TEST_ASSERT_TRUE(instant.FactorAt(99, cache) == 1.0f);
  TEST_ASSERT_TRUE(instant.FactorAt(100, cache) == 1.0f);
}

void TestFactorPreservesOvershoot() {
  EasingCache cache{};
  auto timing{kTiming};
  timing.easing = ResolveEasing(Easing::BackIn);
  TEST_ASSERT_TRUE(timing.FactorAt(150, cache) < 0.0f);
  timing.easing = ResolveEasing(Easing::BackOut);
  TEST_ASSERT_TRUE(timing.FactorAt(250, cache) > 1.0f);
  TEST_ASSERT_FALSE(timing.IsFinished(250));
}

void TestTimingAcrossZero() {
  constexpr Timing timing{.start = -100, .duration = 200};
  EasingCache cache{};
  TEST_ASSERT_EQUAL_UINT32(100, timing.Remaining(0));
  TEST_ASSERT_TRUE(timing.FactorAt(0, cache) == 0.5f);
  TEST_ASSERT_TRUE(timing.IsFinished(100));
}

void TestExtremeTimestampsAndMaximumDuration() {
  constexpr auto first{std::numeric_limits<Timestamp>::min()};
  constexpr auto last{std::numeric_limits<Timestamp>::max()};
  constexpr auto duration{std::numeric_limits<Duration>::max()};
  constexpr Timing timing{.start = first, .duration = duration};
  EasingCache cache{};

  TEST_ASSERT_EQUAL_UINT32(duration, timing.Remaining(first));
  TEST_ASSERT_EQUAL_UINT32(1, timing.Remaining(first + duration - 1));
  TEST_ASSERT_FALSE(timing.IsFinished(first + duration - 1));
  TEST_ASSERT_TRUE(timing.IsFinished(first + duration));
  TEST_ASSERT_TRUE(timing.IsFinished(last));
  TEST_ASSERT_EQUAL_UINT32(0, timing.Remaining(last));
  TEST_ASSERT_TRUE(timing.FactorAt(last, cache) == 1.0f);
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
