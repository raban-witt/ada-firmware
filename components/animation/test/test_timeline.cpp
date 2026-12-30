#include <limits>

#include <unity.h>

#include "animation/timeline.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Duration;
using animation::Easing;
using animation::EasingCache;
using animation::ResolveEasing;
using animation::Timeline;
using animation::Timestamp;

constexpr Timeline kTimeline{.start = 100, .duration = 200};

void TestBeforeAndAtStart() {
  EasingCache cache{};
  TEST_ASSERT_FALSE(kTimeline.IsFinished(99));
  TEST_ASSERT_FALSE(kTimeline.IsFinished(100));
  TEST_ASSERT_EQUAL_UINT32(200, kTimeline.Remaining(99));
  TEST_ASSERT_EQUAL_UINT32(200, kTimeline.Remaining(100));
  TEST_ASSERT_TRUE(kTimeline.FactorAt(99, cache) == 0.0f);
  TEST_ASSERT_TRUE(kTimeline.FactorAt(100, cache) == 0.0f);
}

void TestRemainingUsesTimeIndependentOfEasing() {
  EasingCache cache{};
  auto quad{kTimeline};
  quad.easing = ResolveEasing(Easing::QuadIn);

  TEST_ASSERT_TRUE(kTimeline.FactorAt(200, cache) == 0.5f);
  TEST_ASSERT_TRUE(quad.FactorAt(200, cache) == 0.25f);
  TEST_ASSERT_EQUAL_UINT32(100, quad.Remaining(200));
  TEST_ASSERT_EQUAL_UINT32(1, quad.Remaining(299));
  TEST_ASSERT_FALSE(quad.IsFinished(299));
}

void TestAtAndAfterEnd() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(kTimeline.IsFinished(300));
  TEST_ASSERT_TRUE(kTimeline.IsFinished(301));
  TEST_ASSERT_EQUAL_UINT32(0, kTimeline.Remaining(300));
  TEST_ASSERT_EQUAL_UINT32(0, kTimeline.Remaining(301));
  TEST_ASSERT_TRUE(kTimeline.FactorAt(300, cache) == 1.0f);
  TEST_ASSERT_TRUE(kTimeline.FactorAt(301, cache) == 1.0f);
}

void TestZeroDurationIsImmediateEvenBeforeStart() {
  constexpr Timeline instant{.start = 100};
  EasingCache cache{};
  TEST_ASSERT_TRUE(instant.IsFinished(99));
  TEST_ASSERT_EQUAL_UINT32(0, instant.Remaining(99));
  TEST_ASSERT_TRUE(instant.FactorAt(99, cache) == 1.0f);
  TEST_ASSERT_TRUE(instant.FactorAt(100, cache) == 1.0f);
}

void TestFactorPreservesOvershoot() {
  EasingCache cache{};
  auto timeline{kTimeline};
  timeline.easing = ResolveEasing(Easing::BackIn);
  TEST_ASSERT_TRUE(timeline.FactorAt(150, cache) < 0.0f);
  timeline.easing = ResolveEasing(Easing::BackOut);
  TEST_ASSERT_TRUE(timeline.FactorAt(250, cache) > 1.0f);
  TEST_ASSERT_FALSE(timeline.IsFinished(250));
}

void TestTimelineAcrossZero() {
  constexpr Timeline timeline{.start = -100, .duration = 200};
  EasingCache cache{};
  TEST_ASSERT_EQUAL_UINT32(100, timeline.Remaining(0));
  TEST_ASSERT_TRUE(timeline.FactorAt(0, cache) == 0.5f);
  TEST_ASSERT_TRUE(timeline.IsFinished(100));
}

void TestExtremeTimestampsAndMaximumDuration() {
  constexpr auto first{std::numeric_limits<Timestamp>::min()};
  constexpr auto last{std::numeric_limits<Timestamp>::max()};
  constexpr auto duration{std::numeric_limits<Duration>::max()};
  constexpr Timeline timeline{.start = first, .duration = duration};
  EasingCache cache{};

  TEST_ASSERT_EQUAL_UINT32(duration, timeline.Remaining(first));
  TEST_ASSERT_EQUAL_UINT32(1, timeline.Remaining(first + duration - 1));
  TEST_ASSERT_FALSE(timeline.IsFinished(first + duration - 1));
  TEST_ASSERT_TRUE(timeline.IsFinished(first + duration));
  TEST_ASSERT_TRUE(timeline.IsFinished(last));
  TEST_ASSERT_EQUAL_UINT32(0, timeline.Remaining(last));
  TEST_ASSERT_TRUE(timeline.FactorAt(last, cache) == 1.0f);
}

}  // namespace

int RunTimelineTests() {
  UNITY_BEGIN();

  RUN_TEST(TestBeforeAndAtStart);
  RUN_TEST(TestRemainingUsesTimeIndependentOfEasing);
  RUN_TEST(TestAtAndAfterEnd);
  RUN_TEST(TestZeroDurationIsImmediateEvenBeforeStart);
  RUN_TEST(TestFactorPreservesOvershoot);
  RUN_TEST(TestTimelineAcrossZero);
  RUN_TEST(TestExtremeTimestampsAndMaximumDuration);

  return UNITY_END();
}

}  // namespace tests
