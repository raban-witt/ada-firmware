#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <unity.h>

#include "animation/easing.hpp"
#include "control/instruction.hpp"
#include "control/timeline.hpp"
#include "light/parameter.hpp"
#include "light/update.hpp"
#include "protocol/direct.hpp"
#include "protocol/packet.hpp"
#include "protocol/prepare.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using light::Parameter;
using protocol::Prepare;

static_assert(!protocol::Command<Prepare>);

// CueKey followed by one red FromTo and one green Hold.
constexpr std::array<std::uint8_t, 22> kExpected{
  0x78, 0x56, 0x34, 0x12, 0x01, 0xEF, 0xCD, 0xAB,
  2, 0x01, 1, 0x06, 0x88, 0x77, 0x66, 0x55, 1,
  0x22, 0x11, 0x44, 0x33, 0x12,
};

constexpr auto kCue = [] {
  Prepare cue{.key = {0x12345678, 0xABCDEF01}};
  const auto fade = control::MakeTimeline({{
    .duration = 0x55667788,
    .from = 0x1122,
    .to = 0x3344,
    .easing = animation::Easing::QuadIn,
  }});
  if (!cue.update.Assign(Parameter::Red, fade) ||
      !cue.update.Assign(Parameter::Green, control::Hold{})) {
    return Prepare{};
  }
  return cue;
}();

void TestPrepareLayoutAndSharedUpdate() {
  std::array<std::uint8_t, kExpected.size() + 1> bytes{};
  bytes.fill(0xFF);
  TEST_ASSERT_TRUE(kCue.Encode(bytes) == kExpected.size());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), bytes.data(), kExpected.size());
  TEST_ASSERT_EQUAL_HEX8(0xFF, bytes.back());
  Prepare decoded{};
  TEST_ASSERT_TRUE(Prepare::DecodeInto(kExpected, decoded));
  TEST_ASSERT_TRUE(decoded == kCue);

  light::Update direct{};
  const auto payload{std::span{kExpected}.subspan<protocol::CueKey::kLength>()};
  TEST_ASSERT_TRUE(protocol::Direct::DecodeInto(payload, direct));
  TEST_ASSERT_TRUE(direct == kCue.update);
}

void TestPrepareAllMasks() {
  for (unsigned mask{1}; mask <= 63; ++mask) {
    Prepare cue{.key = {1, 2}};
    TEST_ASSERT_TRUE(cue.update.Assign(
      static_cast<Parameter>(mask), control::MakeTimeline({{.to = 123}})
    ));
    std::array<std::uint8_t, 39> bytes{};
    const auto size{cue.Encode(bytes)};
    TEST_ASSERT_TRUE(size.has_value());
    Prepare decoded{};
    const auto payload{std::span{bytes}.first(*size)};
    TEST_ASSERT_TRUE(Prepare::DecodeInto(payload, decoded));
    TEST_ASSERT_TRUE(decoded == cue);
  }
}

void TestPrepareMaximum() {
  Prepare cue{.key = {1, 2}};
  control::Timeline timeline{.count = control::kMaxActions};
  for (std::size_t i{}; i < timeline.count; ++i) {
    timeline.actions[i] = {
      .start = static_cast<animation::Duration>(i + 1),
      .duration = 1, .from = 0, .to = 42,
    };
  }
  TEST_ASSERT_TRUE(cue.update.Assign(Parameter::All, timeline));
  // Protocol buffers may exceed the ESP-NOW limit.
  std::array<std::uint8_t, 8 + 1 + 6 * (2 + 6 * 14)> bytes{};
  TEST_ASSERT_TRUE(cue.Encode(bytes) == bytes.size());
  Prepare decoded{};
  TEST_ASSERT_TRUE(Prepare::DecodeInto(bytes, decoded));
  TEST_ASSERT_TRUE(decoded == cue);
}

void TestPrepareRejectsWrongLength() {
  Prepare decoded{};
  std::array<std::uint8_t, kExpected.size() + 1> bytes{};
  TEST_ASSERT_TRUE(kCue.Encode(bytes) == kExpected.size());
  for (std::size_t n{}; n <= bytes.size(); ++n) {
    const bool valid{Prepare::DecodeInto(std::span{bytes}.first(n), decoded)};
    TEST_ASSERT_TRUE(valid == (n == kExpected.size()));
  }
}

void TestPrepareRejectsZeroIds() {
  Prepare decoded{};
  for (const auto offset : {0, 4}) {
    auto bytes{kExpected};
    for (int i{}; i < 4; ++i) {
      bytes[offset + i] = 0;
    }
    TEST_ASSERT_FALSE(Prepare::DecodeInto(bytes, decoded));
  }
}

void TestPrepareDoesNotWritePartialPacket() {
  auto bytes{kExpected};
  bytes.fill(0xAB);
  const auto before{bytes};
  for (std::size_t n{}; n < bytes.size(); ++n) {
    TEST_ASSERT_FALSE(kCue.Encode(std::span{bytes}.first(n)).has_value());
    TEST_ASSERT_TRUE(bytes == before);
  }
  auto cue{kCue};
  cue.key = {};
  TEST_ASSERT_FALSE(cue.Encode(bytes).has_value());
  TEST_ASSERT_TRUE(bytes == before);
  cue = Prepare{.key = {1, 1}};
  TEST_ASSERT_FALSE(cue.Encode(bytes).has_value());
  TEST_ASSERT_TRUE(bytes == before);
}

void TestPrepareRejectsMalformedUpdate() {
  Prepare decoded{};
  auto bytes{kExpected};
  bytes[16] = 0xFF;  // Invalid easing.
  TEST_ASSERT_FALSE(Prepare::DecodeInto(bytes, decoded));
  bytes = kExpected;
  bytes[10] = 0;  // Empty timeline.
  TEST_ASSERT_FALSE(Prepare::DecodeInto(bytes, decoded));
  bytes = kExpected;
  bytes[9] = 0x81;  // Unknown parameter.
  TEST_ASSERT_FALSE(Prepare::DecodeInto(bytes, decoded));
}

void TestPrepareAcceptsLiveAlongsideTimelineAndHold() {
  auto cue{kCue};
  const control::LiveTransition live{
    .mapping = {.signal_id = 7, .to = 8000}, .duration = 100
  };
  TEST_ASSERT_TRUE(cue.update.Assign(Parameter::Brightness, live));
  std::array<std::uint8_t, kExpected.size() + 16> bytes{};
  TEST_ASSERT_TRUE(cue.Encode(bytes) == bytes.size());
  Prepare decoded{};
  TEST_ASSERT_TRUE(Prepare::DecodeInto(bytes, decoded));
  TEST_ASSERT_TRUE(decoded == cue);
}

}  // namespace

int RunPrepareTests() {
  UNITY_BEGIN();

  RUN_TEST(TestPrepareLayoutAndSharedUpdate);
  RUN_TEST(TestPrepareAllMasks);
  RUN_TEST(TestPrepareMaximum);
  RUN_TEST(TestPrepareRejectsWrongLength);
  RUN_TEST(TestPrepareRejectsZeroIds);
  RUN_TEST(TestPrepareDoesNotWritePartialPacket);
  RUN_TEST(TestPrepareRejectsMalformedUpdate);
  RUN_TEST(TestPrepareAcceptsLiveAlongsideTimelineAndHold);

  return UNITY_END();
}

}  // namespace tests
