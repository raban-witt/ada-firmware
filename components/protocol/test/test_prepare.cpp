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
using Payload = std::array<std::uint8_t, Prepare::kMaxPayloadLength>;

static_assert(protocol::Command<Prepare>);
static_assert(Prepare::kMaxPayloadLength == 64);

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

void TestPreparePacketLayout() {
  constexpr std::array<std::uint8_t, 45> expected{
    0xCD, 0xAB, 0, 0x22,
    0x78, 0x56, 0x34, 0x12, 0x01, 0xEF, 0xCD, 0xAB, 0x5B, 0x0D,
    0x22, 0x11, 0x44, 0x33, 0x88, 0x77, 0x66, 0x55, 1,
    2, 0, 0xF4, 1, 0, 0, 0,
    3, 0, 4, 0, 0xB8, 0x0B,
    0, 0, 0xFF, 0xFF, 1, 0, 0, 0, 0,
  };
  std::array<std::uint8_t, protocol::kMaxPacketLength<Prepare>> bytes{};
  bytes.fill(0xFF);
  const auto size{protocol::EncodePacket(bytes, 0xABCD, 0, MixedCue())};
  TEST_ASSERT_EQUAL_UINT32(expected.size(), size);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), bytes.data(), size);
  TEST_ASSERT_EQUAL_HEX8(0xFF, bytes[size]);
}

void TestPrepareAndDirectShareUpdate() {
  const auto cue{MixedCue()};
  Payload bytes{};
  const auto size{cue.Encode(bytes)};
  const auto payload{std::span{bytes}.first(size)};
  TEST_ASSERT_TRUE(Prepare::Decode(payload) == cue);
  const auto direct{
    protocol::LightUpdate::Decode(payload.subspan(protocol::CueKey::kLength))
  };
  TEST_ASSERT_TRUE(direct && direct->update == cue.update);
}

void TestPrepareAllMasks() {
  for (unsigned mask{1}; mask <= 63; ++mask) {
    Prepare cue{.key = {1, 2}};
    cue.update.Set(static_cast<Parameter>(mask), State{.red = 123});
    Payload bytes{};
    const auto size{cue.Encode(bytes)};
    TEST_ASSERT_TRUE(Prepare::Decode(std::span{bytes}.first(size)) == cue);
  }
}

void TestPrepareMaximum() {
  Prepare cue{.key = {1, 2}};
  cue.update.FromTo(Parameter::All, {}, {}, 1, Easing::Linear);
  Payload bytes{};
  TEST_ASSERT_EQUAL_UINT32(64, cue.Encode(bytes));
  TEST_ASSERT_TRUE(Prepare::Decode(bytes) == cue);
}

void TestPrepareRejectsWrongLength() {
  Payload bytes{};
  const auto size{MixedCue().Encode(bytes)};
  for (std::size_t n{}; n <= bytes.size(); ++n) {
    const auto decoded{Prepare::Decode(std::span{bytes}.first(n))};
    TEST_ASSERT_TRUE(decoded.has_value() == (n == size));
  }
}

void TestPrepareRejectsZeroIds() {
  for (const auto offset : {0, 4}) {
    Prepare cue{.key = {1, 1}};
    cue.update.Set(Parameter::Red, {.red = 42});
    std::array<std::uint8_t, 12> bytes{};
    TEST_ASSERT_EQUAL_UINT32(12, cue.Encode(bytes));
    bytes[offset] = 0;
    TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
  }
}

void TestPrepareDoesNotWritePartialPacket() {
  Payload bytes{};
  bytes.fill(0xAB);
  const auto before{bytes};
  auto cue{MixedCue()};
  TEST_ASSERT_EQUAL_UINT32(0, cue.Encode(std::span{bytes}.first(40)));
  cue.key = {};
  TEST_ASSERT_EQUAL_UINT32(0, cue.Encode(bytes));
  cue = Prepare{.key = {1, 1}};
  TEST_ASSERT_EQUAL_UINT32(0, cue.Encode(bytes));
  TEST_ASSERT_TRUE(bytes == before);
}

void TestPrepareRejectsMalformedUpdate() {
  Prepare cue{.key = {1, 1}};
  cue.update.To(Parameter::Red, {}, 1, Easing::Linear);
  std::array<std::uint8_t, 17> bytes{};
  TEST_ASSERT_EQUAL_UINT32(bytes.size(), cue.Encode(bytes));
  bytes[16] = 0xFF;
  TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
  bytes[16] = 0;
  bytes[12] = 0;
  TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
  bytes[12] = 1;
  bytes[9] = 0x80;
  TEST_ASSERT_FALSE(Prepare::Decode(bytes).has_value());
}

void TestPrepareRejectsUnsupportedInstructionsWithoutWriting() {
  Payload bytes{};
  bytes.fill(0xA5);
  const auto before{bytes};
  Prepare cue{.key = {1, 2}};
  cue.update.Live(Parameter::Brightness, {.signal_id = 7, .to = 8000}, 100);
  TEST_ASSERT_EQUAL_UINT32(0, cue.Encode(bytes));
  TEST_ASSERT_TRUE(bytes == before);

  cue.update.Set(Parameter::Red, {.red = 123});
  TEST_ASSERT_EQUAL_UINT32(0, cue.Encode(bytes));
  TEST_ASSERT_TRUE(bytes == before);

  cue.update.Hold(Parameter::Brightness);
  TEST_ASSERT_EQUAL_UINT32(0, cue.Encode(bytes));
  TEST_ASSERT_TRUE(bytes == before);
}

}  // namespace

int RunPrepareTests() {
  UNITY_BEGIN();

  RUN_TEST(TestPreparePacketLayout);
  RUN_TEST(TestPrepareAndDirectShareUpdate);
  RUN_TEST(TestPrepareAllMasks);
  RUN_TEST(TestPrepareMaximum);
  RUN_TEST(TestPrepareRejectsWrongLength);
  RUN_TEST(TestPrepareRejectsZeroIds);
  RUN_TEST(TestPrepareDoesNotWritePartialPacket);
  RUN_TEST(TestPrepareRejectsMalformedUpdate);

  RUN_TEST(TestPrepareRejectsUnsupportedInstructionsWithoutWriting);

  return UNITY_END();
}

}  // namespace tests
