#include <array>
#include <cstdint>
#include <string_view>

#include <unity.h>

#include "probe.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using probe::Decode;
using probe::Event;

constexpr std::array<std::uint8_t, 4> kPing{0xCD, 0xAB, 0x00, 0x00};
constexpr std::array<std::uint8_t, 17> kRed{
  0xCE, 0xAB, 0x00, 0x10, 0x3F, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0xB8, 0x0B,
  0x00, 0x20,
};

void TestProbeChannels() {
  constexpr std::array<std::string_view, 5> kNames{
    "red", "green", "blue", "white4", "white3",
  };
  for (std::size_t i{}; i < kNames.size(); ++i) {
    const auto state{probe::PulseState(kNames[i])};
    TEST_ASSERT_TRUE(state.has_value());
    TEST_ASSERT_TRUE(probe::IsSinglePulse(*state));
    const auto duties{athom::PulseProfile::Apply(*state)};
    for (std::size_t j{}; j < duties.size(); ++j) {
      TEST_ASSERT_EQUAL_UINT32(i == j ? 32 : 0, duties[j]);
    }
  }
}

void TestProbeRejectsUnknownActions() {
  TEST_ASSERT_FALSE(probe::PulseState("").has_value());
  TEST_ASSERT_FALSE(probe::PulseState("all").has_value());
  TEST_ASSERT_FALSE(probe::PulseState("radio").has_value());
}

void TestProbeRejectsMultipleOutputs() {
  TEST_ASSERT_FALSE(probe::IsSinglePulse({.red = 128, .green = 128}));
  TEST_ASSERT_FALSE(probe::IsSinglePulse({.blue = 128, .white = 128}));
  TEST_ASSERT_FALSE(
    probe::IsSinglePulse({.white = 256, .temperature = 4750})
  );
}

void TestProbeRejectsDarkAndExcessiveOutputs() {
  TEST_ASSERT_FALSE(probe::IsSinglePulse({}));
  TEST_ASSERT_FALSE(probe::IsSinglePulse({.red = 264}));
  TEST_ASSERT_FALSE(probe::IsSinglePulse({.red = 65535, .brightness = 8192}));
}

void TestProbeRecognizesController() {
  TEST_ASSERT_TRUE(Decode(kPing) == Event::Ping);
  TEST_ASSERT_TRUE(Decode(kRed) == Event::Red);
}

void TestProbeRejectsOtherPackets() {
  TEST_ASSERT_TRUE(Decode({}) == Event::Ignore);
  TEST_ASSERT_TRUE(Decode(std::span{kRed}.first<16>()) == Event::Ignore);
  for (std::size_t i{}; i < kRed.size(); ++i) {
    auto packet{kRed};
    packet[i] ^= 1;
    TEST_ASSERT_TRUE(Decode(packet) == Event::Ignore);
  }
  auto ping{kPing};
  ping[2] = 1;
  TEST_ASSERT_TRUE(Decode(ping) == Event::Ignore);
}

}  // namespace

int RunProbeTests() {
  UNITY_BEGIN();

  RUN_TEST(TestProbeChannels);
  RUN_TEST(TestProbeRejectsUnknownActions);
  RUN_TEST(TestProbeRejectsMultipleOutputs);
  RUN_TEST(TestProbeRejectsDarkAndExcessiveOutputs);
  RUN_TEST(TestProbeRecognizesController);
  RUN_TEST(TestProbeRejectsOtherPackets);

  return UNITY_END();
}

}  // namespace tests
