#include <array>
#include <cstdint>
#include <initializer_list>

#include <unity.h>

#include "animation/easing.hpp"
#include "light/parameter.hpp"
#include "protocol/fade.hpp"
#include "protocol/light_command.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using protocol::LightFadeTo;

constexpr LightFadeTo kCommand{
  .mask = light::Parameter::Red | light::Parameter::Brightness,
  .to =
    {
      .red = 0x1234,
      .green = 0x5678,
      .blue = 0x9ABC,
      .white = 0xDEF0,
      .temperature = 3000,
      .brightness = 0x8000,
    },
  .duration = 0x12345678,
  .easing = Easing::SineInOut,
};

constexpr std::array<std::uint8_t, 18> kPayload{
  0x21,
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
  0x00,
  0x80,
  0x78,
  0x56,
  0x34,
  0x12,
  0x0F
};

void TestEncodeFadeTo() {
  LightFadeTo::Payload bytes{};
  bytes.fill(0xAA);
  kCommand.Encode(bytes);

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kPayload.data(), bytes.data(), kPayload.size());
}

void TestDecodeFadeTo() {
  const auto command{LightFadeTo::Decode(kPayload)};

  TEST_ASSERT_TRUE(command.has_value());
  TEST_ASSERT_TRUE(command->mask == kCommand.mask);
  TEST_ASSERT_TRUE(command->to == kCommand.to);
  TEST_ASSERT_EQUAL_HEX32(kCommand.duration, command->duration);
  TEST_ASSERT_TRUE(command->easing == kCommand.easing);
}

void TestFadeToDurationLimits() {
  auto command{kCommand};
  LightFadeTo::Payload bytes{};

  for (const auto duration : {0xFFFFFFFFu, 0u}) {
    command.duration = duration;
    command.Encode(bytes);
    TEST_ASSERT_TRUE(LightFadeTo::Decode(bytes) == command);
  }
}

void TestFadeToAllEasings() {
  auto command{kCommand};

  for (unsigned id{}; id <= 0x23; ++id) {
    command.easing = static_cast<Easing>(id);
    LightFadeTo::Payload bytes{};
    command.Encode(bytes);

    TEST_ASSERT_EQUAL_HEX8(id, bytes[17]);
    TEST_ASSERT_TRUE(LightFadeTo::Decode(bytes) == command);
  }
}

void TestFadeToRejectsInvalidEasings() {
  auto bytes{kPayload};

  for (unsigned id{0x24}; id <= 0xFF; ++id) {
    bytes[17] = static_cast<std::uint8_t>(id);
    TEST_ASSERT_FALSE(LightFadeTo::Decode(bytes).has_value());
  }
}

void TestFadeToRejectsInvalidMasks() {
  auto bytes{kPayload};

  for (const auto mask : {0x00, 0x41, 0x81, 0xFF}) {
    bytes[0] = static_cast<std::uint8_t>(mask);
    TEST_ASSERT_FALSE(LightFadeTo::Decode(bytes).has_value());
  }
}

void TestFadeToRejectsInvalidLengths() {
  constexpr std::array<std::uint8_t, 17> kShort{0x01};
  constexpr std::array<std::uint8_t, 19> kLong{0x01};

  TEST_ASSERT_FALSE(LightFadeTo::Decode({}).has_value());
  TEST_ASSERT_FALSE(LightFadeTo::Decode(kShort).has_value());
  TEST_ASSERT_FALSE(LightFadeTo::Decode(kLong).has_value());
}

void TestFadeToUpdate() {
  constexpr auto update{protocol::ToUpdate(kCommand)};
  TEST_ASSERT_TRUE(update.mask() == kCommand.mask);
  constexpr light::Transition red{
    .duration = kCommand.duration,
    .to = kCommand.to.red,
    .easing = kCommand.easing,
  };
  TEST_ASSERT_TRUE(update.transition(light::Parameter::Red) == red);
}

}  // namespace

int RunFadeToTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEncodeFadeTo);
  RUN_TEST(TestDecodeFadeTo);
  RUN_TEST(TestFadeToDurationLimits);
  RUN_TEST(TestFadeToAllEasings);
  RUN_TEST(TestFadeToRejectsInvalidEasings);
  RUN_TEST(TestFadeToRejectsInvalidMasks);
  RUN_TEST(TestFadeToRejectsInvalidLengths);

  RUN_TEST(TestFadeToUpdate);

  return UNITY_END();
}

}  // namespace tests
