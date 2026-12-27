#include <array>
#include <cstdint>
#include <span>

#include <unity.h>

#include "animation/easing.hpp"
#include "light/parameter.hpp"
#include "protocol/fade.hpp"
#include "protocol/light_command.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::LightFadeFromTo;
using protocol::LightFadeTo;

constexpr LightFadeFromTo kCommand{
  .mask = light::Parameter::All,
  .from =
    {
      .red = 1,
      .green = 2,
      .blue = 3,
      .white = 4,
      .temperature = 3000,
      .brightness = 0,
    },
  .to =
    {
      .red = 0x1122,
      .green = 0x3344,
      .blue = 0x5566,
      .white = 0x7788,
      .temperature = 5700,
      .brightness = 0xFFFF,
    },
  .duration = 2'000'000,
  .easing = animation::Easing::ElasticInOut,
};

constexpr std::array<std::uint8_t, 30> kPayload{
  0x3F, 0x22, 0x11, 0x44, 0x33, 0x66, 0x55, 0x88, 0x77, 0x44,
  0x16, 0xFF, 0xFF, 0x80, 0x84, 0x1E, 0x00, 0x1E, 0x01, 0x00,
  0x02, 0x00, 0x03, 0x00, 0x04, 0x00, 0xB8, 0x0B, 0x00, 0x00
};

void TestEncodeFadeFromTo() {
  LightFadeFromTo::Payload bytes{};
  bytes.fill(0xAA);
  kCommand.Encode(bytes);

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kPayload.data(), bytes.data(), kPayload.size());
}

void TestDecodeFadeFromTo() {
  const auto command{LightFadeFromTo::Decode(kPayload)};

  TEST_ASSERT_TRUE(command.has_value());
  TEST_ASSERT_TRUE(command->from == kCommand.from);
  TEST_ASSERT_TRUE(command->to == kCommand.to);
  TEST_ASSERT_TRUE(command->mask == kCommand.mask);
  TEST_ASSERT_EQUAL_UINT32(kCommand.duration, command->duration);
  TEST_ASSERT_TRUE(command->easing == kCommand.easing);
}

void TestFadeFromToPrefix() {
  constexpr LightFadeTo kPrefix{
    .mask = kCommand.mask,
    .to = kCommand.to,
    .duration = kCommand.duration,
    .easing = kCommand.easing,
  };

  const auto prefix{std::span{kPayload}.first<18>()};

  TEST_ASSERT_TRUE(LightFadeTo::Decode(prefix) == kPrefix);
  TEST_ASSERT_FALSE(LightFadeFromTo::Decode(prefix).has_value());
  TEST_ASSERT_FALSE(LightFadeTo::Decode(kPayload).has_value());
}

void TestFadeFromToPartialMaskRoundTrip() {
  auto command{kCommand};
  command.mask = light::Parameter::Brightness;
  command.duration = 0;

  LightFadeFromTo::Payload bytes{};
  command.Encode(bytes);

  TEST_ASSERT_TRUE(LightFadeFromTo::Decode(bytes) == command);
}

void TestFadeFromToRejectsInvalidMask() {
  auto bytes{kPayload};
  bytes[0] = 0;

  TEST_ASSERT_FALSE(LightFadeFromTo::Decode(bytes).has_value());
}

void TestFadeFromToRejectsInvalidEasing() {
  auto bytes{kPayload};
  bytes[17] = 0x24;

  TEST_ASSERT_FALSE(LightFadeFromTo::Decode(bytes).has_value());
}

void TestFadeFromToRejectsInvalidLengths() {
  constexpr std::array<std::uint8_t, 29> kShort{0x01};
  constexpr std::array<std::uint8_t, 31> kLong{0x01};

  TEST_ASSERT_FALSE(LightFadeFromTo::Decode({}).has_value());
  TEST_ASSERT_FALSE(LightFadeFromTo::Decode(kShort).has_value());
  TEST_ASSERT_FALSE(LightFadeFromTo::Decode(kLong).has_value());
}

void TestFadeFromToUpdate() {
  constexpr auto update{protocol::ToUpdate(kCommand)};
  TEST_ASSERT_TRUE(update.mask() == kCommand.mask);
  constexpr light::Transition brightness{
    .duration = kCommand.duration,
    .from = kCommand.from.brightness,
    .to = kCommand.to.brightness,
    .easing = kCommand.easing,
  };
  TEST_ASSERT_TRUE(
    update.transition(light::Parameter::Brightness) == brightness
  );
}

}  // namespace

int RunFadeFromToTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEncodeFadeFromTo);
  RUN_TEST(TestDecodeFadeFromTo);
  RUN_TEST(TestFadeFromToPrefix);
  RUN_TEST(TestFadeFromToPartialMaskRoundTrip);
  RUN_TEST(TestFadeFromToRejectsInvalidMask);
  RUN_TEST(TestFadeFromToRejectsInvalidEasing);
  RUN_TEST(TestFadeFromToRejectsInvalidLengths);

  RUN_TEST(TestFadeFromToUpdate);

  return UNITY_END();
}

}  // namespace tests
