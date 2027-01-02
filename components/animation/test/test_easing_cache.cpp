#include <utility>

#include <unity.h>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using animation::EasingCache;

void TestCacheMatchesAllEasings() {
  EasingCache cache{};

  for (int id{}; id < std::to_underlying(Easing::Count); ++id) {
    const auto easing{static_cast<Easing>(id)};
    const auto expected{animation::ResolveEasing(easing)(0.25f)};

    TEST_ASSERT_TRUE(cache.Evaluate(1, 4, easing) == expected);
    TEST_ASSERT_TRUE(cache.Evaluate(1, 4, easing) == expected);
  }
}

void TestLinearProgress() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(cache.Evaluate(0, 4, Easing::Linear) == 0.0f);
  TEST_ASSERT_TRUE(cache.Evaluate(3, 4, Easing::Linear) == 0.75f);
  TEST_ASSERT_TRUE(cache.Evaluate(4, 4, Easing::Linear) == 1.0f);
}

void TestCacheRecomputesOnNumeratorChange() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(cache.Evaluate(0, 4, Easing::QuadIn) == 0.0f);
  TEST_ASSERT_TRUE(cache.Evaluate(3, 4, Easing::QuadIn) == 0.5625f);
}

void TestCacheRecomputesOnDenominatorChange() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(cache.Evaluate(2, 4, Easing::QuadIn) == 0.25f);
  TEST_ASSERT_TRUE(cache.Evaluate(2, 8, Easing::QuadIn) == 0.0625f);
}

void TestCacheRecomputesOnEasingChange() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(cache.Evaluate(1, 2, Easing::Linear) == 0.5f);
  TEST_ASSERT_TRUE(cache.Evaluate(1, 2, Easing::QuadIn) == 0.25f);
  TEST_ASSERT_TRUE(cache.Evaluate(1, 2, Easing::Linear) == 0.5f);
}

void TestCachePreservesOvershoot() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(cache.Evaluate(1, 4, Easing::BackIn) < 0.0f);
  TEST_ASSERT_TRUE(cache.Evaluate(3, 4, Easing::BackOut) > 1.0f);
}

}  // namespace

int RunEasingCacheTests() {
  UNITY_BEGIN();

  RUN_TEST(TestCacheMatchesAllEasings);
  RUN_TEST(TestLinearProgress);
  RUN_TEST(TestCacheRecomputesOnNumeratorChange);
  RUN_TEST(TestCacheRecomputesOnDenominatorChange);
  RUN_TEST(TestCacheRecomputesOnEasingChange);
  RUN_TEST(TestCachePreservesOvershoot);

  return UNITY_END();
}

}  // namespace tests
