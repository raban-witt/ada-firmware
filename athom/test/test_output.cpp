#include <cstdint>

#include <unity.h>

#include "athom/output.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using athom::Duties;
using athom::ReferenceProfile;

void CheckOutput(const light::State& state, const Duties& expected) {
  const auto actual{ReferenceProfile::Apply(state)};
  TEST_ASSERT_EQUAL_UINT32_ARRAY(expected.data(), actual.data(), actual.size());
}

void TestBreadboardTimer() {
  using Timer = light_pwm::Timer<light_pwm::kDutyResolution>;
  TEST_ASSERT_EQUAL_UINT32(14, Timer::kDutyResolution);
  TEST_ASSERT_EQUAL_UINT32(4882, Timer::kFrequencyHz);
  TEST_ASSERT_EQUAL_UINT32(light_pwm::kMaxDuty, Timer::kMaxDuty);
}

void TestAthomTimer() {
  TEST_ASSERT_EQUAL_UINT32(9765, ReferenceProfile::PwmTimer::kFrequencyHz);
  TEST_ASSERT_EQUAL_UINT32(13, ReferenceProfile::PwmTimer::kDutyResolution);
  TEST_ASSERT_EQUAL_UINT32(8191, athom::kMaxDuty);
}

void TestAthomDark() {
  CheckOutput({}, {});
  CheckOutput({.red = 65535, .blue = 65535, .brightness = 0}, {});
  CheckOutput({.white = 65535, .brightness = 0}, {});
  CheckOutput({.white = 1}, {});
}

void TestAthomRgb() {
  CheckOutput(
    {.red = 65535, .green = 65535, .blue = 65535},
    {8191, 8191, 8191, 0, 0}
  );
  CheckOutput(
    {.red = 65535, .green = 32768, .blue = 16384},
    {8191, 4096, 2048, 0, 0}
  );
}

void TestAthomWhiteEndpoints() {
  CheckOutput({.white = 65535, .temperature = 3000}, {0, 0, 0, 7781, 0});
  CheckOutput({.white = 65535, .temperature = 6500}, {0, 0, 0, 0, 7781});
}

void TestAthomWhiteMidpoint() {
  CheckOutput({.white = 65535, .temperature = 4750}, {0, 0, 0, 3890, 3891});
}

void TestAthomWhiteBudget() {
  std::uint32_t previous{};
  for (light::Kelvin kelvin{3000}; kelvin <= 6500; ++kelvin) {
    const auto duties{
      ReferenceProfile::Apply({.white = 65535, .temperature = kelvin})
    };
    TEST_ASSERT_EQUAL_UINT32(7781, duties[3] + duties[4]);
    TEST_ASSERT_TRUE(duties[4] >= previous);
    previous = duties[4];
  }
}

void TestAthomWhiteFadeIsMonotonic() {
  Duties previous{};
  for (light::Intensity level{}; level < 1024; ++level) {
    const auto duties{
      ReferenceProfile::Apply({.white = level, .temperature = 3500})
    };
    TEST_ASSERT_TRUE(duties[3] >= previous[3]);
    TEST_ASSERT_TRUE(duties[4] >= previous[4]);
    previous = duties;
  }
}

void TestAthomBrightness() {
  CheckOutput({.green = 65535, .brightness = 32768}, {0, 4096, 0, 0, 0});
  CheckOutput({.white = 65535, .brightness = 32768}, {0, 0, 0, 3891, 0});
  CheckOutput({.blue = 32768, .brightness = 32768}, {0, 0, 2048, 0, 0});
}

void TestAthomInterlock() {
  CheckOutput({.red = 65535, .white = 1}, {});
  CheckOutput({.green = 1, .white = 65535}, {});
  CheckOutput({.blue = 65535, .white = 65535, .temperature = 4750}, {});
  CheckOutput(
    {.red = 65535, .green = 65535, .blue = 65535, .white = 65535}, {}
  );
}

}  // namespace

int RunAthomOutputTests() {
  UNITY_BEGIN();

  RUN_TEST(TestBreadboardTimer);
  RUN_TEST(TestAthomTimer);
  RUN_TEST(TestAthomDark);
  RUN_TEST(TestAthomRgb);
  RUN_TEST(TestAthomWhiteEndpoints);
  RUN_TEST(TestAthomWhiteMidpoint);
  RUN_TEST(TestAthomWhiteBudget);
  RUN_TEST(TestAthomWhiteFadeIsMonotonic);
  RUN_TEST(TestAthomBrightness);
  RUN_TEST(TestAthomInterlock);

  return UNITY_END();
}

}  // namespace tests
