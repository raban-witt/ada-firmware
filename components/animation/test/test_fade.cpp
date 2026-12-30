#include <initializer_list>
#include <utility>

#include <unity.h>

#include "animation/easing.hpp"
#include "animation/fade.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using animation::ResolveEasing;

constexpr animation::Fade kFade{
  .timeline = {.start = 1'000'000, .duration = 2'000'000},
  .from = 10000,
  .to = 50000,
};

void TestFadeBeforeStart() {
  TEST_ASSERT_EQUAL_UINT16(10000, kFade.ValueAt(999'999));
  TEST_ASSERT_FALSE(kFade.timeline.IsFinished(999'999));
}

void TestFadeAtStart() {
  TEST_ASSERT_EQUAL_UINT16(10000, kFade.ValueAt(1'000'000));
  TEST_ASSERT_FALSE(kFade.timeline.IsFinished(1'000'000));
}

void TestLinearFadeMidpoint() {
  TEST_ASSERT_EQUAL_UINT16(30000, kFade.ValueAt(2'000'000));
}

void TestFadeAtEnd() {
  TEST_ASSERT_FALSE(kFade.timeline.IsFinished(2'999'999));
  TEST_ASSERT_TRUE(kFade.timeline.IsFinished(3'000'000));
  TEST_ASSERT_EQUAL_UINT16(50000, kFade.ValueAt(3'000'000));
}

void TestFadeAfterEnd() {
  TEST_ASSERT_TRUE(kFade.timeline.IsFinished(4'000'000));
  TEST_ASSERT_EQUAL_UINT16(50000, kFade.ValueAt(4'000'000));
}

void TestZeroDurationFade() {
  constexpr animation::Fade fade{
    .from = 50000,
    .to = 10000,
  };

  TEST_ASSERT_TRUE(fade.timeline.IsFinished(0));
  TEST_ASSERT_EQUAL_UINT16(10000, fade.ValueAt(0));
}

void TestDescendingFade() {
  constexpr animation::Fade fade{
    .timeline = {.duration = 4'000'000},
    .from = 50000,
    .to = 10000,
  };

  TEST_ASSERT_EQUAL_UINT16(40000, fade.ValueAt(1'000'000));
}

void TestSharedCache() {
  auto quad{kFade};
  quad.timeline.easing = ResolveEasing(Easing::QuadIn);

  auto other{kFade};
  other.to = 30000;

  animation::EasingCache cache{};

  TEST_ASSERT_EQUAL_UINT16(30000, kFade.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(20000, other.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(20000, quad.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(12500, quad.ValueAt(1'500'000, cache));
}

void TestTwentyMinuteFade() {
  auto fade{kFade};
  fade.timeline.duration = 1'200'000'000;

  const auto end{fade.timeline.start + fade.timeline.duration};

  TEST_ASSERT_EQUAL_UINT16(20000, fade.ValueAt(fade.timeline.start + 300'000'000));
  TEST_ASSERT_EQUAL_UINT16(30000, fade.ValueAt(fade.timeline.start + 600'000'000));
  TEST_ASSERT_EQUAL_UINT16(40000, fade.ValueAt(fade.timeline.start + 900'000'000));
  TEST_ASSERT_FALSE(fade.timeline.IsFinished(end - 1));
  TEST_ASSERT_TRUE(fade.timeline.IsFinished(end));
  TEST_ASSERT_EQUAL_UINT16(50000, fade.ValueAt(end));
}

void TestLargeTimestamps() {
  auto fade{kFade};
  fade.timeline.start = animation::Timestamp{1} << 48;

  const auto midpoint{fade.timeline.start + fade.timeline.duration / 2};
  const auto later{midpoint + (animation::Timestamp{1} << 32)};

  TEST_ASSERT_EQUAL_UINT16(10000, fade.ValueAt(fade.timeline.start - 1));
  TEST_ASSERT_EQUAL_UINT16(30000, fade.ValueAt(midpoint));
  TEST_ASSERT_FALSE(fade.timeline.IsFinished(midpoint));
  TEST_ASSERT_TRUE(fade.timeline.IsFinished(later));
  TEST_ASSERT_EQUAL_UINT16(50000, fade.ValueAt(later));
}

int easing_calls{};

float CountingQuadIn(float p) noexcept {
  ++easing_calls;
  return p * p;
}

void TestCacheReuse() {
  auto first{kFade};
  first.timeline.easing = CountingQuadIn;

  auto second{first};
  second.from = 50000;
  second.to = 10000;

  animation::EasingCache cache{};
  easing_calls = 0;

  TEST_ASSERT_EQUAL_UINT16(20000, first.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(40000, second.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_INT(1, easing_calls);

  TEST_ASSERT_EQUAL_UINT16(32500, first.ValueAt(2'500'000, cache));
  TEST_ASSERT_EQUAL_INT(2, easing_calls);
}

void TestCacheDurationChange() {
  auto longer{kFade};
  longer.timeline.duration = 4'000'000;

  animation::EasingCache cache{};

  TEST_ASSERT_EQUAL_UINT16(30000, kFade.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(20000, longer.ValueAt(2'000'000, cache));
}

void TestCacheEasingChange() {
  auto quad{kFade};
  quad.timeline.easing = ResolveEasing(Easing::QuadIn);

  auto cubic{kFade};
  cubic.timeline.easing = ResolveEasing(Easing::CubicIn);

  animation::EasingCache cache{};

  TEST_ASSERT_EQUAL_UINT16(20000, quad.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(15000, cubic.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(20000, quad.ValueAt(2'000'000, cache));
}

void TestEasingEndpoints() {
  auto fade{kFade};
  const auto end{fade.timeline.start + fade.timeline.duration};

  for (int id{}; id < std::to_underlying(Easing::Count); ++id) {
    fade.timeline.easing = ResolveEasing(static_cast<Easing>(id));

    TEST_ASSERT_EQUAL_UINT16(fade.from, fade.ValueAt(fade.timeline.start));
    TEST_ASSERT_EQUAL_UINT16(fade.to, fade.ValueAt(end));
    TEST_ASSERT_EQUAL_UINT16(fade.to, fade.ValueAt(end + 1));
  }
}

void TestDescendingOvershoot() {
  auto fade{kFade};
  fade.from = 50000;
  fade.to = 10000;

  for (const auto easing : {Easing::BackIn, Easing::ElasticIn}) {
    fade.timeline.easing = ResolveEasing(easing);
    TEST_ASSERT_TRUE(fade.ValueAt(1'500'000) > fade.from);
  }

  for (const auto easing : {Easing::BackOut, Easing::ElasticOut}) {
    fade.timeline.easing = ResolveEasing(easing);
    TEST_ASSERT_TRUE(fade.ValueAt(2'500'000) < fade.to);
  }
}

}  // namespace

int RunFadeTests() {
  UNITY_BEGIN();

  RUN_TEST(TestFadeBeforeStart);
  RUN_TEST(TestFadeAtStart);
  RUN_TEST(TestLinearFadeMidpoint);
  RUN_TEST(TestFadeAtEnd);
  RUN_TEST(TestFadeAfterEnd);
  RUN_TEST(TestZeroDurationFade);
  RUN_TEST(TestDescendingFade);
  RUN_TEST(TestSharedCache);
  RUN_TEST(TestTwentyMinuteFade);
  RUN_TEST(TestLargeTimestamps);
  RUN_TEST(TestCacheReuse);
  RUN_TEST(TestCacheDurationChange);
  RUN_TEST(TestCacheEasingChange);
  RUN_TEST(TestEasingEndpoints);
  RUN_TEST(TestDescendingOvershoot);

  return UNITY_END();
}

}  // namespace tests
