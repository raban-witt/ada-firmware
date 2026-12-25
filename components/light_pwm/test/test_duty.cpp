#include <array>
#include <cstdint>

#include <unity.h>

#include "light_pwm/duty.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using light::State;
using light_pwm::RgbCctDuties;
using light_pwm::RgbwDuties;

constexpr State kFull{
  .red = 65535,
  .green = 65535,
  .blue = 65535,
  .white = 65535,
};

void TestDefaultStateIsDark() {
  constexpr std::array<std::uint32_t, 4> kExpected{};
  const auto duties{RgbwDuties(State{})};

  TEST_ASSERT_EQUAL_UINT32_ARRAY(
    kExpected.data(), duties.data(), duties.size()
  );
}

void TestMaximumDuty() {
  constexpr std::array<std::uint32_t, 4> kExpected{16383, 16383, 16383, 16383};
  const auto duties{RgbwDuties(kFull)};

  TEST_ASSERT_EQUAL_UINT32_ARRAY(
    kExpected.data(), duties.data(), duties.size()
  );
}

void TestZeroBrightnessIsDark() {
  auto state{kFull};
  state.temperature = 4750;
  state.brightness = 0;

  constexpr std::array<std::uint32_t, 5> kExpected{};
  const auto duties{RgbCctDuties(state)};

  TEST_ASSERT_EQUAL_UINT32_ARRAY(
    kExpected.data(), duties.data(), duties.size()
  );
}

void TestBrightnessScalesAllChannels() {
  constexpr State kState{
    .red = 16384,
    .green = 32768,
    .blue = 49152,
    .white = 65535,
    .brightness = 32768,
  };
  constexpr std::array<std::uint32_t, 4> kExpected{2048, 4096, 6144, 8192};
  const auto duties{RgbwDuties(kState)};

  TEST_ASSERT_EQUAL_UINT32_ARRAY(
    kExpected.data(), duties.data(), duties.size()
  );
}

void TestDutyRoundsInTwoSteps() {
  // At quarter brightness, 9 and 10 round to 2 and 3 before PWM scaling.
  constexpr State kState{.red = 9, .green = 10, .brightness = 16384};
  const auto duties{RgbwDuties(kState)};

  TEST_ASSERT_EQUAL_UINT32(0, duties[0]);
  TEST_ASSERT_EQUAL_UINT32(1, duties[1]);
}

void TestRgbwIgnoresTemperature() {
  auto state{kFull};
  state.temperature = 3000;
  const auto warm{RgbwDuties(state)};
  state.temperature = 6500;
  const auto cold{RgbwDuties(state)};

  TEST_ASSERT_EQUAL_UINT32_ARRAY(warm.data(), cold.data(), warm.size());
}

void TestWarmWhiteLimit() {
  auto state{kFull};
  constexpr std::array<light::Kelvin, 3> kTemperatures{0, 2999, 3000};
  for (const auto temperature : kTemperatures) {
    state.temperature = temperature;
    const auto duties{RgbCctDuties(state)};

    TEST_ASSERT_EQUAL_UINT32(16383, duties[3]);
    TEST_ASSERT_EQUAL_UINT32(0, duties[4]);
  }
}

void TestColdWhiteLimit() {
  auto state{kFull};
  constexpr std::array<light::Kelvin, 3> kTemperatures{6500, 6501, 65535};
  for (const auto temperature : kTemperatures) {
    state.temperature = temperature;
    const auto duties{RgbCctDuties(state)};

    TEST_ASSERT_EQUAL_UINT32(0, duties[3]);
    TEST_ASSERT_EQUAL_UINT32(16383, duties[4]);
  }
}

void TestWhiteMidpointRoundsColdUp() {
  auto state{kFull};
  state.temperature = 4750;
  const auto duties{RgbCctDuties(state)};

  TEST_ASSERT_EQUAL_UINT32(8191, duties[3]);
  TEST_ASSERT_EQUAL_UINT32(8192, duties[4]);
}

void TestRgbCctChannelOrderAndMix() {
  constexpr State kState{
    .red = 8192,
    .green = 32768,
    .blue = 40960,
    .white = 65535,
    .temperature = 3875,
    .brightness = 32768,
  };
  constexpr std::array<std::uint32_t, 5> kExpected{
    1024, 4096, 5120, 6144, 2048,
  };
  const auto duties{RgbCctDuties(kState)};

  TEST_ASSERT_EQUAL_UINT32_ARRAY(
    kExpected.data(), duties.data(), duties.size()
  );
}

void TestWhiteSumIsConstant() {
  auto state{kFull};
  state.brightness = 23456;
  const auto white{RgbwDuties(state)[3]};

  for (int temperature{3000}; temperature <= 6500; ++temperature) {
    state.temperature = static_cast<light::Kelvin>(temperature);
    const auto duties{RgbCctDuties(state)};

    TEST_ASSERT_EQUAL_UINT32(white, duties[3] + duties[4]);
  }
}

}  // namespace

int RunDutyTests() {
  UNITY_BEGIN();

  RUN_TEST(TestDefaultStateIsDark);
  RUN_TEST(TestMaximumDuty);
  RUN_TEST(TestZeroBrightnessIsDark);
  RUN_TEST(TestBrightnessScalesAllChannels);
  RUN_TEST(TestDutyRoundsInTwoSteps);
  RUN_TEST(TestRgbwIgnoresTemperature);
  RUN_TEST(TestWarmWhiteLimit);
  RUN_TEST(TestColdWhiteLimit);
  RUN_TEST(TestWhiteMidpointRoundsColdUp);
  RUN_TEST(TestRgbCctChannelOrderAndMix);
  RUN_TEST(TestWhiteSumIsConstant);

  return UNITY_END();
}

}  // namespace tests
