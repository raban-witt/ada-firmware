#include <array>
#include <cstdint>

#include <unity.h>

#include "light/state.hpp"
#include "protocol/light_state.hpp"
#include "tests.hpp"

namespace tests {
namespace {

constexpr light::State kState{
  .red = 0x1234,
  .green = 0x5678,
  .blue = 0x9ABC,
  .white = 0xDEF0,
  .temperature = 3000,
  .brightness = 0xFEDC,
};

constexpr std::array<std::uint8_t, 12> kBytes{
  0x34,
  0x12,
  0x78,
  0x56,
  0xBC,
  0x9A,
  0xF0,
  0xDE,
  0xB8,
  0x0B,
  0xDC,
  0xFE
};

void TestEncodeLightState() {
  std::array<std::uint8_t, 12> bytes{};

  protocol::EncodeLightState(bytes, kState);

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kBytes.data(), bytes.data(), bytes.size());
}

void TestDecodeLightState() {
  const auto state{protocol::DecodeLightState(kBytes)};

  TEST_ASSERT_EQUAL_HEX16(kState.red, state.red);
  TEST_ASSERT_EQUAL_HEX16(kState.green, state.green);
  TEST_ASSERT_EQUAL_HEX16(kState.blue, state.blue);
  TEST_ASSERT_EQUAL_HEX16(kState.white, state.white);
  TEST_ASSERT_EQUAL_UINT16(kState.temperature, state.temperature);
  TEST_ASSERT_EQUAL_HEX16(kState.brightness, state.brightness);
}

}  // namespace

int RunLightStateTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEncodeLightState);
  RUN_TEST(TestDecodeLightState);

  return UNITY_END();
}

}  // namespace tests
