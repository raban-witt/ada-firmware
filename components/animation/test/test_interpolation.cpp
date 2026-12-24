#include <initializer_list>

#include <unity.h>

#include "animation/easing.hpp"
#include "animation/interpolation.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using animation::Interpolate;
using animation::ResolveEasing;

void TestEndpoints() {
  TEST_ASSERT_EQUAL_UINT16(10000, Interpolate(10000, 50000, 0.0f));
  TEST_ASSERT_EQUAL_UINT16(50000, Interpolate(10000, 50000, 1.0f));
  TEST_ASSERT_EQUAL_UINT16(50000, Interpolate(50000, 10000, 0.0f));
  TEST_ASSERT_EQUAL_UINT16(10000, Interpolate(50000, 10000, 1.0f));
}

void TestBothDirections() {
  TEST_ASSERT_EQUAL_UINT16(20000, Interpolate(10000, 50000, 0.25f));
  TEST_ASSERT_EQUAL_UINT16(40000, Interpolate(50000, 10000, 0.25f));
}

void TestEqualEndpoints() {
  for (const float p : {-0.25f, 0.0f, 0.5f, 1.0f, 1.25f}) {
    TEST_ASSERT_EQUAL_UINT16(12345, Interpolate(12345, 12345, p));
  }
}

void TestRounding() {
  TEST_ASSERT_EQUAL_UINT16(100, Interpolate(100, 101, 0.25f));
  TEST_ASSERT_EQUAL_UINT16(101, Interpolate(100, 101, 0.5f));
  TEST_ASSERT_EQUAL_UINT16(101, Interpolate(100, 101, 0.75f));
  TEST_ASSERT_EQUAL_UINT16(101, Interpolate(101, 100, 0.5f));
  TEST_ASSERT_EQUAL_UINT16(100, Interpolate(101, 100, 0.75f));
}

void TestFullRange() {
  TEST_ASSERT_EQUAL_UINT16(0, Interpolate(0, 65535, 0.0f));
  TEST_ASSERT_EQUAL_UINT16(16384, Interpolate(0, 65535, 0.25f));
  TEST_ASSERT_EQUAL_UINT16(32768, Interpolate(0, 65535, 0.5f));
  TEST_ASSERT_EQUAL_UINT16(49151, Interpolate(0, 65535, 0.75f));
  TEST_ASSERT_EQUAL_UINT16(65535, Interpolate(0, 65535, 1.0f));
  TEST_ASSERT_EQUAL_UINT16(32768, Interpolate(65535, 0, 0.5f));
}

void TestExtrapolation() {
  TEST_ASSERT_EQUAL_UINT16(5000, Interpolate(10000, 50000, -0.125f));
  TEST_ASSERT_EQUAL_UINT16(55000, Interpolate(10000, 50000, 1.125f));
  TEST_ASSERT_EQUAL_UINT16(55000, Interpolate(50000, 10000, -0.125f));
  TEST_ASSERT_EQUAL_UINT16(5000, Interpolate(50000, 10000, 1.125f));
}

void TestClamping() {
  TEST_ASSERT_EQUAL_UINT16(0, Interpolate(10000, 50000, -0.5f));
  TEST_ASSERT_EQUAL_UINT16(65535, Interpolate(10000, 50000, 1.5f));
  TEST_ASSERT_EQUAL_UINT16(65535, Interpolate(50000, 10000, -0.5f));
  TEST_ASSERT_EQUAL_UINT16(0, Interpolate(50000, 10000, 1.5f));
}

void TestEasingOvershoot() {
  for (const auto easing : {Easing::BackIn, Easing::ElasticIn}) {
    const float p{ResolveEasing(easing)(0.25f)};
    const auto value{Interpolate(10000, 50000, p)};

    TEST_ASSERT_TRUE(value > 0 && value < 10000);
    TEST_ASSERT_EQUAL_UINT16(0, Interpolate(0, 65535, p));
  }

  for (const auto easing : {Easing::BackOut, Easing::ElasticOut}) {
    const float p{ResolveEasing(easing)(0.75f)};
    const auto value{Interpolate(10000, 50000, p)};

    TEST_ASSERT_TRUE(value > 50000 && value < 65535);
    TEST_ASSERT_EQUAL_UINT16(65535, Interpolate(0, 65535, p));
  }
}

}  // namespace

int RunInterpolationTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEndpoints);
  RUN_TEST(TestBothDirections);
  RUN_TEST(TestEqualEndpoints);
  RUN_TEST(TestRounding);
  RUN_TEST(TestFullRange);
  RUN_TEST(TestExtrapolation);
  RUN_TEST(TestClamping);
  RUN_TEST(TestEasingOvershoot);

  return UNITY_END();
}

}  // namespace tests
