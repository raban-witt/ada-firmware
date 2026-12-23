#include <unity.h>

#include "animation/fade.hpp"
#include "tests.hpp"

namespace tests {
namespace {

constexpr animation::Fade kFade{
  .start = 1'000'000,
  .duration = 2'000'000,
  .from = 10000,
  .to = 50000,
};

void TestFadeBeforeStart() {
  TEST_ASSERT_EQUAL_UINT16(10000, kFade.ValueAt(999'999));
  TEST_ASSERT_FALSE(kFade.IsFinished(999'999));
}

void TestFadeAtStart() {
  TEST_ASSERT_EQUAL_UINT16(10000, kFade.ValueAt(1'000'000));
  TEST_ASSERT_FALSE(kFade.IsFinished(1'000'000));
}

void TestLinearFadeMidpoint() {
  TEST_ASSERT_EQUAL_UINT16(30000, kFade.ValueAt(2'000'000));
}

void TestFadeAtEnd() {
  TEST_ASSERT_FALSE(kFade.IsFinished(2'999'999));
  TEST_ASSERT_TRUE(kFade.IsFinished(3'000'000));
  TEST_ASSERT_EQUAL_UINT16(50000, kFade.ValueAt(3'000'000));
}

void TestFadeAfterEnd() {
  TEST_ASSERT_TRUE(kFade.IsFinished(4'000'000));
  TEST_ASSERT_EQUAL_UINT16(50000, kFade.ValueAt(4'000'000));
}

void TestZeroDurationFade() {
  constexpr animation::Fade fade{
    .from = 50000,
    .to = 10000,
  };

  TEST_ASSERT_TRUE(fade.IsFinished(0));
  TEST_ASSERT_EQUAL_UINT16(10000, fade.ValueAt(0));
}

void TestDescendingFade() {
  constexpr animation::Fade fade{
    .duration = 4'000'000,
    .from = 50000,
    .to = 10000,
  };

  TEST_ASSERT_EQUAL_UINT16(40000, fade.ValueAt(1'000'000));
}

void TestSharedCache() {
  auto quad{kFade};
  quad.easing = animation::ResolveEasing(animation::Easing::QuadIn);

  auto other{kFade};
  other.to = 30000;

  animation::EasingCache cache{};

  TEST_ASSERT_EQUAL_UINT16(30000, kFade.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(20000, other.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(20000, quad.ValueAt(2'000'000, cache));
  TEST_ASSERT_EQUAL_UINT16(12500, quad.ValueAt(1'500'000, cache));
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

  return UNITY_END();
}

}  // namespace tests
