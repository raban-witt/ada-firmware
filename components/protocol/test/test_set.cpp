#include <array>
#include <cstdint>

#include <unity.h>

#include "light/parameter.hpp"
#include "protocol/light_command.hpp"
#include "protocol/set.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using light::Parameter;
using protocol::LightSet;

constexpr LightSet kCommand{
  .mask = Parameter::Red | Parameter::Brightness,
  .state = {
    .red = 0xFFFF,
    .green = 0x1234,
    .blue = 0,
    .white = 0x5678,
    .temperature = 3000,
    .brightness = 0x8000,
  },
};

constexpr std::array<std::uint8_t, 13> kPayload{
  0x21,
  0xFF,
  0xFF,
  0x34,
  0x12,
  0x00,
  0x00,
  0x78,
  0x56,
  0xB8,
  0x0B,
  0x00,
  0x80
};

void TestEncodeLightSet() {
  LightSet::Payload bytes{};
  bytes.fill(0xAA);

  kCommand.Encode(bytes);

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kPayload.data(), bytes.data(), kPayload.size());
}

void TestDecodeLightSet() {
  const auto command{LightSet::Decode(kPayload)};

  TEST_ASSERT_TRUE(command.has_value());
  TEST_ASSERT_TRUE(command->mask == kCommand.mask);
  TEST_ASSERT_TRUE(command->state == kCommand.state);
}

void TestLightSetRoundTripForAllValidMasks() {
  auto command{kCommand};

  for (unsigned mask{1}; mask <= 0x3F; ++mask) {
    command.mask = static_cast<Parameter>(mask);
    LightSet::Payload bytes{};
    command.Encode(bytes);

    TEST_ASSERT_EQUAL_HEX8(mask, bytes[0]);
    TEST_ASSERT_TRUE(LightSet::Decode(bytes) == command);
  }
}

void TestLightSetRejectsInvalidMasks() {
  auto bytes{kPayload};
  bytes[0] = 0;
  TEST_ASSERT_FALSE(LightSet::Decode(bytes).has_value());

  for (unsigned mask{0x40}; mask <= 0xFF; ++mask) {
    bytes[0] = static_cast<std::uint8_t>(mask);
    TEST_ASSERT_FALSE(LightSet::Decode(bytes).has_value());
  }
}

void TestLightSetRejectsShortPayload() {
  constexpr std::array<std::uint8_t, 12> kShort{0x01};

  TEST_ASSERT_FALSE(LightSet::Decode({}).has_value());
  TEST_ASSERT_FALSE(LightSet::Decode(kShort).has_value());
}

void TestLightSetRejectsLongPayload() {
  constexpr std::array<std::uint8_t, 14> kLong{0x01};

  TEST_ASSERT_FALSE(LightSet::Decode(kLong).has_value());
}

void TestSetToUpdate() {
  constexpr auto update{protocol::ToUpdate(kCommand)};
  TEST_ASSERT_TRUE(update.mask() == kCommand.mask);
  constexpr light::Transition red{.to = kCommand.state.red};
  TEST_ASSERT_TRUE(update.transition(light::Parameter::Red) == red);
  TEST_ASSERT_TRUE(
    update.transition(light::Parameter::Brightness).to ==
    kCommand.state.brightness
  );
}

}  // namespace

int RunLightSetTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEncodeLightSet);
  RUN_TEST(TestDecodeLightSet);
  RUN_TEST(TestLightSetRoundTripForAllValidMasks);
  RUN_TEST(TestLightSetRejectsInvalidMasks);
  RUN_TEST(TestLightSetRejectsShortPayload);
  RUN_TEST(TestLightSetRejectsLongPayload);

  RUN_TEST(TestSetToUpdate);

  return UNITY_END();
}

}  // namespace tests
