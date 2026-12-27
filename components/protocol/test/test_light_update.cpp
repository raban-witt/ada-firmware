#include <array>
#include <cstdint>

#include <unity.h>

#include "protocol/light_update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using light::Parameter;
using protocol::DecodeLightUpdate;
using protocol::EncodeLightUpdate;
using Bytes = std::array<std::uint8_t, protocol::kLightUpdateLength>;

static_assert(protocol::kLightUpdateLength == 56);

void TestLightUpdateClearsInactiveRecords() {
  light::Update update;
  update.Set(Parameter::Red, light::State{.red = 42});
  Bytes bytes{};
  bytes.fill(0xFF);
  EncodeLightUpdate(bytes, update);

  constexpr Bytes expected{1, 0, 0, 0, 42};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), bytes.data(), bytes.size());
}

void TestLightUpdateIgnoresInactiveRecords() {
  Bytes bytes{};
  bytes.fill(0xFF);
  bytes[0] = 0x20;
  bytes[1] = 0;
  // Only the final record (brightness) is active.
  for (unsigned i{47}; i < bytes.size(); ++i) {
    bytes[i] = 0;
  }
  bytes[49] = 42;

  light::Update expected;
  expected.Set(Parameter::Brightness, light::State{.brightness = 42});
  TEST_ASSERT_TRUE(DecodeLightUpdate(bytes) == expected);
}

void TestLightUpdateIgnoresUnusedStart() {
  Bytes bytes{1, 0, 0x34, 0x12, 42, 0, 1};
  const auto decoded{DecodeLightUpdate(bytes)};
  TEST_ASSERT_TRUE(decoded.has_value());
  TEST_ASSERT_FALSE(decoded->transition(Parameter::Red).from.has_value());

  Bytes canonical{};
  EncodeLightUpdate(canonical, *decoded);
  bytes[2] = 0;
  bytes[3] = 0;
  TEST_ASSERT_TRUE(canonical == bytes);
}

void TestLightUpdateDistinguishesZeroFromImplicitStart() {
  const Bytes bytes{3, 1, 0, 0, 42, 0, 1, 0, 0, 0, 0, 0, 0, 42, 0, 1};
  const auto decoded{DecodeLightUpdate(bytes)};
  TEST_ASSERT_TRUE(decoded.has_value());
  TEST_ASSERT_TRUE(decoded->transition(Parameter::Red).from == 0);
  TEST_ASSERT_FALSE(decoded->transition(Parameter::Green).from.has_value());

  Bytes encoded{};
  EncodeLightUpdate(encoded, *decoded);
  TEST_ASSERT_TRUE(encoded == bytes);
}

}  // namespace

int RunLightUpdateTests() {
  UNITY_BEGIN();

  RUN_TEST(TestLightUpdateClearsInactiveRecords);
  RUN_TEST(TestLightUpdateIgnoresInactiveRecords);
  RUN_TEST(TestLightUpdateIgnoresUnusedStart);
  RUN_TEST(TestLightUpdateDistinguishesZeroFromImplicitStart);

  return UNITY_END();
}

}  // namespace tests
