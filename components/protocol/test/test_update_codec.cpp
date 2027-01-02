#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>

#include <unity.h>

#include "animation/easing.hpp"
#include "control/instruction.hpp"
#include "control/timeline.hpp"
#include "light/parameter.hpp"
#include "light/update.hpp"
#include "protocol/update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using control::MakeTimeline;
using light::Parameter;
using protocol::UpdateCodec;
using Input = std::span<const std::uint8_t>;

// Independent wire fixture. Instructions are assigned in reverse order.
constexpr std::array<std::uint8_t, 37> kMixed{
  3,
  0x01, 2,  // Red timeline
  0, 0x34, 0x12,
  7, 0x78, 0x56, 0x34, 0x12, 4, 3, 2, 1, 5, 0, 0, 0xCD, 0xAB,
  0x22,  // Blue hold
  0x53, 7,  // Brightness live, signal 7
  2, 1, 4, 3, 6, 5, 8, 7, 1, 12, 11, 10, 9, 2,
};

constexpr control::LiveTransition kLive{
  .mapping = {
    .signal_id = 7,
    .input_min = 0x0102,
    .input_max = 0x0304,
    .from = 0x0506,
    .to = 0x0708,
    .easing = Easing::QuadIn,
  },
  .duration = 0x090A0B0C,
  .easing = Easing::QuadOut,
};

constexpr bool AssignMixed(light::Update& update) {
  constexpr auto timeline = MakeTimeline({
    {.to = 0x1234},
    {
      .start = 0x12345678,
      .duration = 0x01020304,
      .from = 0,
      .to = 0xABCD,
      .easing = Easing::CubicOut,
    },
  });
  return update.Assign(Parameter::Brightness, kLive) &&
         update.Assign(Parameter::Blue, control::Hold{}) &&
         update.Assign(Parameter::Red, timeline);
}

constexpr bool CheckMixedWireFormat() {
  light::Update update{};
  std::array<std::uint8_t, kMixed.size()> bytes{};
  if (!AssignMixed(update) ||
      UpdateCodec::EncodedLength(update) != bytes.size() ||
      UpdateCodec::Encode(bytes, update) != bytes.size() || bytes != kMixed) {
    return false;
  }

  light::Update decoded{};
  return UpdateCodec::DecodeInto(kMixed, decoded) && decoded == update;
}

static_assert(CheckMixedWireFormat());

void TestMixedWireFormat() {
  TEST_ASSERT_TRUE(CheckMixedWireFormat());
}

void TestAllActionFlags() {
  constexpr std::array<std::size_t, 8> kLengths{3, 7, 8, 12, 0, 0, 10, 14};
  for (unsigned flags{}; flags < 256; ++flags) {
    // Start and duration are nonzero whenever present.
    const std::array<std::uint8_t, 17> bytes{
      1, 0x01, 1, static_cast<std::uint8_t>(flags), 1, 0, 0, 0, 1,
    };
    light::Update update{};
    const auto consumed{UpdateCodec::DecodePrefixInto(bytes, update)};
    if (flags >= kLengths.size() || kLengths[flags] == 0) {
      TEST_ASSERT_FALSE(consumed.has_value());
      continue;
    }

    TEST_ASSERT_TRUE(consumed.has_value());
    const auto length{3 + kLengths[flags]};
    TEST_ASSERT_EQUAL_UINT32(length, *consumed);
    std::array<std::uint8_t, 17> encoded{};
    const auto written{UpdateCodec::Encode(encoded, update)};
    TEST_ASSERT_TRUE(written == length);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes.data(), encoded.data(), length);
  }
}

void TestZeroDurationNormalizesToSet() {
  light::Update update{};
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Brightness,
    MakeTimeline({{.from = 42, .to = 0x4321, .easing = Easing::QuadIn}})
  ));

  constexpr std::array<std::uint8_t, 6> expected{1, 0x51, 1, 0, 0x21, 0x43};
  std::array<std::uint8_t, 7> bytes{};
  bytes.back() = 0xAA;
  TEST_ASSERT_TRUE(UpdateCodec::Encode(bytes, update) == expected.size());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), bytes.data(), expected.size());
  TEST_ASSERT_EQUAL_HEX8(0xAA, bytes.back());
}

void TestNoPartialWrites() {
  light::Update update{};
  auto bytes{kMixed};
  bytes.fill(0xA5);
  const auto before{bytes};

  TEST_ASSERT_EQUAL_UINT32(0, UpdateCodec::EncodedLength(update));
  TEST_ASSERT_FALSE(UpdateCodec::Encode(bytes, update).has_value());
  TEST_ASSERT_TRUE(bytes == before);

  TEST_ASSERT_TRUE(AssignMixed(update));
  for (std::size_t n{}; n < bytes.size(); ++n) {
    const auto output{std::span{bytes}.first(n)};
    TEST_ASSERT_FALSE(UpdateCodec::Encode(output, update).has_value());
    TEST_ASSERT_TRUE(bytes == before);
  }
}

void CheckAllTruncations(Input bytes) {
  light::Update update{};
  for (std::size_t n{}; n < bytes.size(); ++n) {
    TEST_ASSERT_FALSE(UpdateCodec::DecodePrefixInto(bytes.first(n), update));
  }
}

void TestTruncatedMixedUpdate() {
  CheckAllTruncations(kMixed);
}

void TestConsecutiveUpdates() {
  constexpr std::array<std::uint8_t, 5> bytes{1, 0x52, 2, 0x02, 0x12};
  light::Update update{};
  TEST_ASSERT_FALSE(UpdateCodec::DecodeInto(bytes, update));

  const auto first{UpdateCodec::DecodePrefixInto(bytes, update)};
  TEST_ASSERT_TRUE(first == 2);
  TEST_ASSERT_TRUE(update.mask() == Parameter::Brightness);

  const auto rest{Input{bytes}.subspan(*first)};
  TEST_ASSERT_TRUE(UpdateCodec::DecodePrefixInto(rest, update) == 3);
  TEST_ASSERT_TRUE(update.mask() == (Parameter::Red | Parameter::Green));
}

void TestReuseAfterPartialDecodeFailure() {
  // A valid Red Hold followed by a truncated Green timeline.
  constexpr std::array<std::uint8_t, 4> invalid{2, 0x02, 0x11, 1};
  constexpr std::array<std::uint8_t, 2> valid{1, 0x02};
  light::Update update{};
  TEST_ASSERT_TRUE(AssignMixed(update));
  TEST_ASSERT_FALSE(UpdateCodec::DecodePrefixInto(invalid, update));

  // Red must be accepted again. No previous parameter may survive.
  TEST_ASSERT_TRUE(UpdateCodec::DecodeInto(valid, update));
  light::Update expected{};
  TEST_ASSERT_TRUE(expected.Assign(Parameter::Red, control::Hold{}));
  TEST_ASSERT_TRUE(update == expected);
}

void TestUnorderedInstructionsEncodeInWireOrder() {
  constexpr std::array<std::uint8_t, 3> input{2, 0x52, 0x02};
  constexpr std::array<std::uint8_t, 3> expected{2, 0x02, 0x52};
  light::Update update{};
  TEST_ASSERT_TRUE(UpdateCodec::DecodeInto(input, update));
  auto bytes{input};
  const auto size{UpdateCodec::Encode(bytes, update)};
  TEST_ASSERT_TRUE(size == bytes.size());
  TEST_ASSERT_TRUE(bytes == expected);
}

bool Rejects(std::initializer_list<std::uint8_t> bytes) {
  light::Update update{};
  const Input input{bytes.begin(), bytes.size()};
  return !UpdateCodec::DecodePrefixInto(input, update);
}

void TestInvalidCountsAndDescriptors() {
  TEST_ASSERT_TRUE(Rejects({}));
  TEST_ASSERT_TRUE(Rejects({0}));
  TEST_ASSERT_TRUE(Rejects({7, 2, 0x12, 0x22, 0x32, 0x42, 0x52, 2}));
  TEST_ASSERT_TRUE(Rejects({1, 0x62}));
  TEST_ASSERT_TRUE(Rejects({1, 0x00}));
  TEST_ASSERT_TRUE(Rejects({1, 0x04}));
  TEST_ASSERT_TRUE(Rejects({2, 0x02, 0x01, 1, 0, 42, 0}));
  TEST_ASSERT_TRUE(Rejects({1, 0x01, 0}));
  TEST_ASSERT_TRUE(Rejects({1, 0x01, 7}));
}

void TestInvalidActions() {
  // Redundant start, redundant duration, invalid easing.
  TEST_ASSERT_TRUE(Rejects({1, 1, 1, 1, 0, 0, 0, 0, 42, 0}));
  TEST_ASSERT_TRUE(Rejects({1, 1, 1, 2, 0, 0, 0, 0, 0, 42, 0}));
  TEST_ASSERT_TRUE(Rejects({1, 1, 1, 2, 1, 0, 0, 0, 0xFF, 42, 0}));

  // A set at time zero overlaps the preceding fade.
  TEST_ASSERT_TRUE(Rejects({1, 1, 2, 2, 1, 0, 0, 0, 0, 42, 0, 0, 0, 0}));

  // Start plus duration exceeds the range of Duration.
  TEST_ASSERT_TRUE(Rejects({
    1, 1, 1, 3, 0xFF, 0xFF, 0xFF, 0xFF, 1, 0, 0, 0, 0, 42, 0,
  }));
}

void TestLiveValidation() {
  // Only transition easing must be linear when duration is zero.
  constexpr std::array<std::uint8_t, 17> valid{
    1, 0x13, 7, 1, 0, 2, 0, 3, 0, 4, 0, 1, 0, 0, 0, 0, 0,
  };
  light::Update update{};
  TEST_ASSERT_TRUE(UpdateCodec::DecodeInto(valid, update));

  auto bytes{valid};
  bytes[16] = 1;
  TEST_ASSERT_FALSE(UpdateCodec::DecodePrefixInto(bytes, update));

  bytes = valid;
  bytes[5] = 1;  // Empty input range.
  TEST_ASSERT_FALSE(UpdateCodec::DecodePrefixInto(bytes, update));

  bytes = valid;
  bytes[11] = 0xFF;
  TEST_ASSERT_FALSE(UpdateCodec::DecodePrefixInto(bytes, update));

  bytes = valid;
  bytes[12] = 1;
  bytes[16] = 0xFF;
  TEST_ASSERT_FALSE(UpdateCodec::DecodePrefixInto(bytes, update));
}

void TestMaximumUpdate() {
  // Codec limit independent of the smaller ESP-NOW packet budget.
  static std::array<std::uint8_t, 517> bytes{};
  light::Update update{};
  control::Timeline timeline{.count = 6};
  for (unsigned i{}; i < timeline.count; ++i) {
    timeline.actions[i] = {.start = i + 1, .duration = 1, .from = 0, .to = 42};
  }
  TEST_ASSERT_TRUE(update.Assign(Parameter::All, timeline));
  TEST_ASSERT_EQUAL_UINT32(bytes.size(), UpdateCodec::EncodedLength(update));
  TEST_ASSERT_TRUE(UpdateCodec::Encode(bytes, update) == bytes.size());

  light::Update decoded{};
  TEST_ASSERT_TRUE(UpdateCodec::DecodeInto(bytes, decoded));
  TEST_ASSERT_TRUE(decoded == update);
  CheckAllTruncations(bytes);
}

void TestAllInstructionCombinations() {
  // Two bits per channel select absent, timeline, hold or live.
  constexpr std::array<std::size_t, 4> kLengths{0, 5, 1, 16};
  constexpr auto timeline = MakeTimeline({{.to = 42}});
  for (unsigned bits{1}; bits < 4096; ++bits) {
    light::Update update{};
    std::size_t length{1};
    for (unsigned i{}; i < 6; ++i) {
      const auto parameter{static_cast<Parameter>(1u << i)};
      const auto op{(bits >> (2 * i)) & 3u};
      length += kLengths[op];
      switch (op) {
        case 1:
          TEST_ASSERT_TRUE(update.Assign(parameter, timeline));
          break;
        case 2:
          TEST_ASSERT_TRUE(update.Assign(parameter, control::Hold{}));
          break;
        case 3:
          TEST_ASSERT_TRUE(update.Assign(parameter, kLive));
          break;
      }
    }

    std::array<std::uint8_t, 97> bytes{};
    TEST_ASSERT_TRUE(UpdateCodec::Encode(bytes, update) == length);
    light::Update decoded{};
    const auto payload{Input{bytes}.first(length)};
    TEST_ASSERT_TRUE(UpdateCodec::DecodeInto(payload, decoded));
    TEST_ASSERT_TRUE(decoded == update);
  }
}

}  // namespace

int RunUpdateCodecTests() {
  UNITY_BEGIN();

  RUN_TEST(TestMixedWireFormat);
  RUN_TEST(TestAllActionFlags);
  RUN_TEST(TestZeroDurationNormalizesToSet);
  RUN_TEST(TestNoPartialWrites);
  RUN_TEST(TestTruncatedMixedUpdate);
  RUN_TEST(TestConsecutiveUpdates);
  RUN_TEST(TestReuseAfterPartialDecodeFailure);
  RUN_TEST(TestUnorderedInstructionsEncodeInWireOrder);
  RUN_TEST(TestInvalidCountsAndDescriptors);
  RUN_TEST(TestInvalidActions);
  RUN_TEST(TestLiveValidation);
  RUN_TEST(TestMaximumUpdate);
  RUN_TEST(TestAllInstructionCombinations);

  return UNITY_END();
}

}  // namespace tests
