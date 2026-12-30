#include <unity.h>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using animation::EasingCache;
using animation::ResolveEasing;

int calls{};

float CountingQuadIn(float progress) noexcept {
  ++calls;
  return progress * progress;
}

void TestCacheReusesIdenticalInputs() {
  EasingCache cache{};
  calls = 0;
  // Binary fractions are exact. A linear result would be 0.5.
  TEST_ASSERT_TRUE(cache.Evaluate(2, 4, CountingQuadIn) == 0.25f);
  TEST_ASSERT_TRUE(cache.Evaluate(2, 4, CountingQuadIn) == 0.25f);
  TEST_ASSERT_EQUAL_INT(1, calls);
}

void TestCacheRecomputesOnNumeratorChange() {
  EasingCache cache{};
  calls = 0;
  TEST_ASSERT_TRUE(cache.Evaluate(0, 4, CountingQuadIn) == 0.0f);
  TEST_ASSERT_TRUE(cache.Evaluate(3, 4, CountingQuadIn) == 0.5625f);
  TEST_ASSERT_EQUAL_INT(2, calls);
}

void TestCacheRecomputesOnDenominatorChange() {
  EasingCache cache{};
  calls = 0;
  TEST_ASSERT_TRUE(cache.Evaluate(2, 4, CountingQuadIn) == 0.25f);
  TEST_ASSERT_TRUE(cache.Evaluate(2, 8, CountingQuadIn) == 0.0625f);
  TEST_ASSERT_EQUAL_INT(2, calls);
}

void TestCacheRecomputesOnEasingChange() {
  EasingCache cache{};
  const auto linear{ResolveEasing(Easing::Linear)};
  const auto quad{ResolveEasing(Easing::QuadIn)};
  TEST_ASSERT_TRUE(cache.Evaluate(1, 2, linear) == 0.5f);
  TEST_ASSERT_TRUE(cache.Evaluate(1, 2, quad) == 0.25f);
  TEST_ASSERT_TRUE(cache.Evaluate(1, 2, linear) == 0.5f);
}

void TestCachePreservesOvershoot() {
  EasingCache cache{};
  TEST_ASSERT_TRUE(cache.Evaluate(1, 4, ResolveEasing(Easing::BackIn)) < 0.0f);
  TEST_ASSERT_TRUE(cache.Evaluate(3, 4, ResolveEasing(Easing::BackOut)) > 1.0f);
}

}  // namespace

int RunEasingCacheTests() {
  UNITY_BEGIN();

  RUN_TEST(TestCacheReusesIdenticalInputs);
  RUN_TEST(TestCacheRecomputesOnNumeratorChange);
  RUN_TEST(TestCacheRecomputesOnDenominatorChange);
  RUN_TEST(TestCacheRecomputesOnEasingChange);
  RUN_TEST(TestCachePreservesOvershoot);

  return UNITY_END();
}

}  // namespace tests
