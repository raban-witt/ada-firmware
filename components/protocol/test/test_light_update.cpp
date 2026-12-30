#include <array>
#include <cstdint>
#include <span>

#include <unity.h>

#include "control/instruction.hpp"
#include "protocol/light_update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using light::Parameter;
using Buffer = std::array<std::uint8_t, protocol::kMaxLightUpdateLength>;
static_assert(protocol::kMaxLightUpdateLength == 56);

constexpr light::Update MixedUpdate() {
  light::Update update;
  update.FromTo(
    Parameter::Red, {}, {.red = 0x1234}, 0x12345678, animation::Easing::QuadIn
  );
  update.Set(Parameter::Green, {.green = 0xABCD});
  update.To(
    Parameter::Brightness, {.brightness = 42}, 500, animation::Easing::Linear
  );
  return update;
}

// Red: explicit zero start, green: set, brightness: implicit start.
constexpr std::array<std::uint8_t, 20> kMixed{
  0x07, 0x08,
  0, 0, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12, 1,
  0xCD, 0xAB,
  42, 0, 0xF4, 1, 0, 0, 0,
};

// Defer constant evaluation until Clang has instantiated Update::AssignEach.
template <const auto& Bytes>
light::Update DecodeAtCompileTime() {
  constexpr auto decoded{protocol::DecodeLightUpdate(Bytes)};
  static_assert(decoded && decoded->consumed == Bytes.size());
  return decoded->update;
}

void TestCompactUpdateWireOrder() {
  std::array<std::uint8_t, kMixed.size()> bytes{};
  TEST_ASSERT_EQUAL_UINT32(
    bytes.size(), protocol::EncodeLightUpdate(bytes, MixedUpdate())
  );
  TEST_ASSERT_TRUE(bytes == kMixed);
  TEST_ASSERT_TRUE(DecodeAtCompileTime<kMixed>() == MixedUpdate());
}

void TestCompactUpdateMinimumAndZeroDuration() {
  light::Update update;
  update.FromTo(
    Parameter::Brightness, {.brightness = 123}, {.brightness = 0x4321},
    0, animation::Easing::QuadIn
  );
  Buffer bytes{};
  bytes.fill(0xAA);
  constexpr std::array<std::uint8_t, 4> expected{0, 4, 0x21, 0x43};
  const auto size{protocol::EncodeLightUpdate(bytes, update)};
  TEST_ASSERT_EQUAL_UINT32(expected.size(), size);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), bytes.data(), size);
  TEST_ASSERT_EQUAL_HEX8(0xAA, bytes[size]);
  const auto decoded{protocol::DecodeLightUpdate(expected)};
  TEST_ASSERT_TRUE(decoded && decoded->update == update);
}

void TestCompactUpdateMaximum() {
  light::Update update;
  update.FromTo(
    Parameter::All, {}, {.red = 0xFFFF}, 0xFFFFFFFF,
    animation::Easing::ElasticInOut
  );
  Buffer bytes{};
  TEST_ASSERT_EQUAL_UINT32(
    bytes.size(), protocol::EncodeLightUpdate(bytes, update)
  );
  TEST_ASSERT_EQUAL_HEX8(0xFF, bytes[0]);
  TEST_ASSERT_EQUAL_HEX8(0x0F, bytes[1]);
  const auto decoded{protocol::DecodeLightUpdate(bytes)};
  TEST_ASSERT_TRUE(decoded && decoded->update == update);
  TEST_ASSERT_EQUAL_UINT32(bytes.size(), decoded->consumed);
}

void TestCompactUpdateRejectsEmptyAndReservedBits() {
  Buffer bytes{};
  TEST_ASSERT_FALSE(protocol::DecodeLightUpdate(bytes).has_value());
  bytes[0] = 1;
  for (unsigned bit{4}; bit < 8; ++bit) {
    bytes[1] = static_cast<std::uint8_t>(1u << bit);
    TEST_ASSERT_FALSE(protocol::DecodeLightUpdate(bytes).has_value());
  }
}

void TestCompactUpdateRejectsTruncation() {
  for (std::size_t n{}; n < kMixed.size(); ++n) {
    const auto prefix{std::span{kMixed}.first(n)};
    TEST_ASSERT_FALSE(protocol::DecodeLightUpdate(prefix).has_value());
  }
}

void TestCompactUpdateNoPartialWrites() {
  Buffer bytes{};
  bytes.fill(0xAA);
  const auto original{bytes};
  TEST_ASSERT_EQUAL_UINT32(0, protocol::EncodeLightUpdate(bytes, {}));
  for (std::size_t n{}; n < kMixed.size(); ++n) {
    const auto prefix{std::span{bytes}.first(n)};
    TEST_ASSERT_EQUAL_UINT32(0, protocol::EncodeLightUpdate(prefix, MixedUpdate()));
  }
  TEST_ASSERT_TRUE(bytes == original);
}

void TestCompactUpdateRejectsInvalidFades() {
  for (const auto offset : {10, 19}) {
    auto bytes{kMixed};
    bytes[offset] = 0xFF;
    TEST_ASSERT_FALSE(protocol::DecodeLightUpdate(bytes).has_value());
    bytes = kMixed;
    for (int i{offset - 4}; i < offset; ++i) {
      bytes[i] = 0;
    }
    TEST_ASSERT_FALSE(protocol::DecodeLightUpdate(bytes).has_value());
  }
}

void TestCompactUpdateReadsOnePrefix() {
  Buffer bytes{};
  const auto first{protocol::EncodeLightUpdate(bytes, MixedUpdate())};
  light::Update update;
  update.Set(Parameter::White, {.white = 17});
  const auto second{
    protocol::EncodeLightUpdate(std::span{bytes}.subspan(first), update)
  };
  const auto input{std::span{bytes}.first(first + second)};
  const auto a{protocol::DecodeLightUpdate(input)};
  TEST_ASSERT_TRUE(a && a->update == MixedUpdate() && a->consumed == first);
  const auto b{protocol::DecodeLightUpdate(input.subspan(a->consumed))};
  TEST_ASSERT_TRUE(b && b->update == update && b->consumed == second);
}

void TestCompactUpdateAllOperationCombinations() {
  for (unsigned bits{1}; bits < 4096; ++bits) {
    light::Update update;
    std::size_t size{2};
    for (unsigned i{}; i < 6; ++i) {
      const auto parameter{static_cast<Parameter>(1u << i)};
      const auto op{(bits >> (2 * i)) & 3u};
      if (op == 0) {
        continue;
      }
      control::Transition value{};
      value.to = static_cast<std::uint16_t>(i + 1);
      size += 2;
      if (op >= 2) {
        value.duration = 100 + i;
        value.easing = animation::Easing::SineIn;
        size += 5;
      }
      if (op == 3) {
        value.from = static_cast<std::uint16_t>(i);
        size += 2;
      }
      update.Assign(parameter, value);
    }
    Buffer bytes{};
    const auto written{protocol::EncodeLightUpdate(bytes, update)};
    TEST_ASSERT_EQUAL_UINT32(size, written);
    TEST_ASSERT_EQUAL_UINT32(bits, protocol::ReadUint16LE(bytes, 0));
    const auto decoded{
      protocol::DecodeLightUpdate(std::span{bytes}.first(written))
    };
    TEST_ASSERT_TRUE(decoded && decoded->update == update);
    TEST_ASSERT_EQUAL_UINT32(size, decoded->consumed);
  }
}

void CheckRejectedWithoutWriting(const light::Update& update) {
  Buffer bytes{};
  bytes.fill(0xA5);
  const auto before{bytes};
  TEST_ASSERT_EQUAL_UINT32(0, protocol::EncodeLightUpdate(bytes, update));
  TEST_ASSERT_TRUE(bytes == before);
}

void TestCompactUpdateRejectsHold() {
  light::Update update;
  update.Hold(Parameter::All);
  CheckRejectedWithoutWriting(update);
}

void TestCompactUpdateRejectsMixedHold() {
  // Brightness comes last, after encodable operations in wire order.
  auto update{MixedUpdate()};
  update.Hold(Parameter::Brightness);
  CheckRejectedWithoutWriting(update);

  // A later Set replaces Hold and makes the whole update encodable again.
  update.Set(Parameter::Brightness, {.brightness = 42});
  Buffer bytes{};
  const auto size{protocol::EncodeLightUpdate(bytes, update)};
  TEST_ASSERT_TRUE(size > 0 && size <= bytes.size());
  const auto decoded{protocol::DecodeLightUpdate(std::span{bytes}.first(size))};
  TEST_ASSERT_TRUE(decoded && decoded->update == update);
}

void TestCompactUpdateRejectsLiveWithoutWriting() {
  light::Update update;
  update.Live(Parameter::Brightness, {.signal_id = 1, .to = 5000});
  CheckRejectedWithoutWriting(update);

  update.Set(Parameter::Red, {.red = 42});
  CheckRejectedWithoutWriting(update);

  update.Set(Parameter::Brightness, {.brightness = 123});
  Buffer bytes{};
  const auto size{protocol::EncodeLightUpdate(bytes, update)};
  TEST_ASSERT_TRUE(size > 0 && size <= bytes.size());
  const auto decoded{protocol::DecodeLightUpdate(std::span{bytes}.first(size))};
  TEST_ASSERT_TRUE(decoded && decoded->update == update);
}

}  // namespace

int RunLightUpdateTests() {
  UNITY_BEGIN();

  RUN_TEST(TestCompactUpdateWireOrder);
  RUN_TEST(TestCompactUpdateMinimumAndZeroDuration);
  RUN_TEST(TestCompactUpdateMaximum);
  RUN_TEST(TestCompactUpdateRejectsEmptyAndReservedBits);
  RUN_TEST(TestCompactUpdateRejectsTruncation);
  RUN_TEST(TestCompactUpdateNoPartialWrites);
  RUN_TEST(TestCompactUpdateRejectsInvalidFades);
  RUN_TEST(TestCompactUpdateReadsOnePrefix);
  RUN_TEST(TestCompactUpdateAllOperationCombinations);

  RUN_TEST(TestCompactUpdateRejectsHold);
  RUN_TEST(TestCompactUpdateRejectsMixedHold);

  RUN_TEST(TestCompactUpdateRejectsLiveWithoutWriting);

  return UNITY_END();
}

}  // namespace tests
