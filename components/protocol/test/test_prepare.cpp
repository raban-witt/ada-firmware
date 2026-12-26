#include <array>
#include <cstdint>
#include <span>

#include <unity.h>

#include "protocol/packet.hpp"
#include "protocol/prepare.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using light::Parameter;
using light::State;
using protocol::Prepare;
using Payload = std::array<std::uint8_t, Prepare::kPayloadLength>;

static_assert(protocol::Command<Prepare>);
static_assert(Prepare::kPayloadLength == 64);

constexpr Prepare MixedCue() {
  Prepare cue{.key = {0x12345678, 0xABCDEF01}};
  cue.update.FromTo(
    Parameter::Red,
    State{.red = 0x1122},
    State{.red = 0x3344},
    0x55667788,
    Easing::QuadIn
  );
  cue.update.To(Parameter::Green, State{.green = 2}, 500, Easing::Linear);
  cue.update.Set(Parameter::Blue, State{.blue = 3});
  cue.update.Set(Parameter::White, State{.white = 4});
  cue.update.Set(Parameter::Temperature, State{.temperature = 3000});
  cue.update.FromTo(
    Parameter::Brightness,
    State{.brightness = 0},
    State{.brightness = 65535},
    1,
    Easing::Linear
  );
  return cue;
}

constexpr Payload RedOnly() {
  Prepare cue{.key = {1, 1}};
  cue.update.Set(Parameter::Red, State{.red = 42});
  Payload bytes{};
  cue.Encode(bytes);
  return bytes;
}

void TestPreparePacketLayout() {
  constexpr std::array<std::uint8_t, 68> expected{
    0xCD, 0xAB, 0, 0x20,
    0x78, 0x56, 0x34, 0x12, 0x01, 0xEF, 0xCD, 0xAB, 0x3F, 0x21,
    0x22, 0x11, 0x44, 0x33, 0x88, 0x77, 0x66, 0x55, 1,
    0, 0, 2, 0, 0xF4, 1, 0, 0, 0,
    0, 0, 3, 0, 0, 0, 0, 0, 0,
    0, 0, 4, 0, 0, 0, 0, 0, 0,
    0, 0, 0xB8, 0x0B, 0, 0, 0, 0, 0,
    0, 0, 0xFF, 0xFF, 1, 0, 0, 0, 0,
  };
  std::array<std::uint8_t, 68> bytes{};
  bytes.fill(0xFF);
  const auto size{protocol::EncodePacket(bytes, 0xABCD, 0, MixedCue())};
  TEST_ASSERT_EQUAL_UINT32(68, size);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), bytes.data(), bytes.size());
}

void TestPrepareRoundTrip() {
  const auto cue{MixedCue()};
  Payload bytes{};
  cue.Encode(bytes);
  TEST_ASSERT_TRUE(Prepare::Decode(bytes) == cue);
}

void TestPrepareAllMasks() {
  for (unsigned mask{1}; mask <= 63; ++mask) {
    Prepare cue{.key = {1, 2}};
    cue.update.Set(static_cast<Parameter>(mask), State{.red = 123});
    Payload bytes{};
    bytes.fill(0xFF);
    cue.Encode(bytes);
    TEST_ASSERT_TRUE(Prepare::Decode(bytes) == cue);
  }
}

void TestPrepareNormalizesZeroDuration() {
  auto bytes{RedOnly()};
  bytes[9] = 1;
  bytes[10] = 7;
  bytes[18] = 1;
  const auto decoded{Prepare::Decode(bytes)};
  TEST_ASSERT_TRUE(decoded.has_value());
  TEST_ASSERT_TRUE(decoded == Prepare::Decode(RedOnly()));
}

void TestPrepareRejectsWrongLength() {
  std::array<std::uint8_t, 65> bytes{};
  auto data{std::span{bytes}};
  MixedCue().Encode(data.first<64>());
  TEST_ASSERT_FALSE(Prepare::Decode(data.first<63>()).has_value());
  TEST_ASSERT_FALSE(Prepare::Decode(data).has_value());
}

void TestPrepareRejectsZeroIds() {
  for (const auto offset : {0, 4}) {
    auto bytes{RedOnly()};
    bytes[offset] = 0;
    TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
  }
}

void TestPrepareRejectsInvalidMasks() {
  auto bytes{RedOnly()};
  bytes[8] = 0;
  TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
  bytes[8] = 0x81;
  TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
  bytes[8] = 1;
  bytes[9] = 2;
  TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
}

void TestPrepareRejectsInvalidActiveEasing() {
  auto bytes{RedOnly()};
  bytes[18] = 0xFF;
  TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
}

}  // namespace

int RunPrepareTests() {
  UNITY_BEGIN();

  RUN_TEST(TestPreparePacketLayout);
  RUN_TEST(TestPrepareRoundTrip);
  RUN_TEST(TestPrepareAllMasks);
  RUN_TEST(TestPrepareNormalizesZeroDuration);
  RUN_TEST(TestPrepareRejectsWrongLength);
  RUN_TEST(TestPrepareRejectsZeroIds);
  RUN_TEST(TestPrepareRejectsInvalidMasks);
  RUN_TEST(TestPrepareRejectsInvalidActiveEasing);

  return UNITY_END();
}

}  // namespace tests
