#include <cstdio>
#include <utility>

#include <unity.h>

#include "light/parameter.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using light::Contains;
using light::IsValidMask;
using light::Parameter;

void TestParameterBits() {
  TEST_ASSERT_EQUAL_HEX8(0x00, std::to_underlying(Parameter::None));
  TEST_ASSERT_EQUAL_HEX8(0x01, std::to_underlying(Parameter::Red));
  TEST_ASSERT_EQUAL_HEX8(0x02, std::to_underlying(Parameter::Green));
  TEST_ASSERT_EQUAL_HEX8(0x04, std::to_underlying(Parameter::Blue));
  TEST_ASSERT_EQUAL_HEX8(0x08, std::to_underlying(Parameter::White));
  TEST_ASSERT_EQUAL_HEX8(0x10, std::to_underlying(Parameter::Temperature));
  TEST_ASSERT_EQUAL_HEX8(0x20, std::to_underlying(Parameter::Brightness));
}

void TestIndividualParameterIndices() {
  TEST_ASSERT_EQUAL_UINT32(0, light::IndexOf(Parameter::Red));
  TEST_ASSERT_EQUAL_UINT32(1, light::IndexOf(Parameter::Green));
  TEST_ASSERT_EQUAL_UINT32(2, light::IndexOf(Parameter::Blue));
  TEST_ASSERT_EQUAL_UINT32(3, light::IndexOf(Parameter::White));
  TEST_ASSERT_EQUAL_UINT32(4, light::IndexOf(Parameter::Temperature));
  TEST_ASSERT_EQUAL_UINT32(5, light::IndexOf(Parameter::Brightness));
}

void TestCombinedMasks() {
  TEST_ASSERT_EQUAL_HEX8(0x07, std::to_underlying(Parameter::Rgb));
  TEST_ASSERT_EQUAL_HEX8(0x0F, std::to_underlying(Parameter::Rgbw));
  TEST_ASSERT_EQUAL_HEX8(0x3F, std::to_underlying(Parameter::All));
}

void TestMaskUnion() {
  const auto mask{Parameter::Red | Parameter::Blue | Parameter::Brightness};

  TEST_ASSERT_EQUAL_HEX8(0x25, std::to_underlying(mask));
  TEST_ASSERT_TRUE((mask | Parameter::Red) == mask);
  TEST_ASSERT_TRUE((mask | Parameter::None) == mask);
}

void TestMaskIntersection() {
  const auto mask{Parameter::Red | Parameter::White | Parameter::Brightness};

  TEST_ASSERT_TRUE((mask & Parameter::Rgb) == Parameter::Red);
  TEST_ASSERT_TRUE((mask & Parameter::Green) == Parameter::None);
  TEST_ASSERT_TRUE((mask & Parameter::All) == mask);
}

void TestContainsAllRequestedBits() {
  const auto mask{Parameter::Rgb | Parameter::Brightness};

  TEST_ASSERT_TRUE(Contains(mask, Parameter::Brightness));
  TEST_ASSERT_TRUE(Contains(mask, Parameter::Red | Parameter::Blue));
  TEST_ASSERT_TRUE(Contains(mask, mask));
  TEST_ASSERT_FALSE(Contains(mask, Parameter::White));
  TEST_ASSERT_FALSE(Contains(mask, Parameter::Rgbw));
}

void TestEmptyMask() {
  TEST_ASSERT_TRUE(Contains(Parameter::None, Parameter::None));
  TEST_ASSERT_TRUE(Contains(Parameter::Red, Parameter::None));
  TEST_ASSERT_FALSE(Contains(Parameter::None, Parameter::Red));
  TEST_ASSERT_FALSE(IsValidMask(Parameter::None));
}

void TestAllMaskValues() {
  for (int value{}; value < 256; ++value) {
    const auto mask{static_cast<Parameter>(value)};
    const bool expected{value >= 0x01 && value <= 0x3F};

    if (IsValidMask(mask) != expected) {
      char message[40]{};
      std::snprintf(
        message, sizeof(message), "Unexpected validity for mask 0x%02X",
        static_cast<unsigned>(value)
      );
      TEST_FAIL_MESSAGE(message);
    }
  }
}

}  // namespace

int RunParameterTests() {
  UNITY_BEGIN();

  RUN_TEST(TestParameterBits);
  RUN_TEST(TestIndividualParameterIndices);
  RUN_TEST(TestCombinedMasks);
  RUN_TEST(TestMaskUnion);
  RUN_TEST(TestMaskIntersection);
  RUN_TEST(TestContainsAllRequestedBits);
  RUN_TEST(TestEmptyMask);
  RUN_TEST(TestAllMaskValues);

  return UNITY_END();
}

}  // namespace tests
