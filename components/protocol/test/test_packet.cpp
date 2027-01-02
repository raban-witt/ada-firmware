#include <array>
#include <cstdint>
#include <span>

#include <unity.h>

#include "control/timeline.hpp"
#include "light/parameter.hpp"
#include "light/update.hpp"
#include "protocol/direct.hpp"
#include "protocol/packet.hpp"
#include "protocol/ping.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::Direct;
using protocol::EncodePacket;
using protocol::Ping;

static_assert(protocol::Command<Direct>);
static_assert(Ping{}.Encode({}) == 0);

void TestEncodePingPacket() {
  std::array<std::uint8_t, 4> buffer{};
  buffer.fill(0xFF);

  constexpr std::array<std::uint8_t, 4> kExpected{0xCD, 0xAB, 0x42, 0x00};

  const auto length{EncodePacket(buffer, 0xABCD, 0x42, Ping{})};

  TEST_ASSERT_TRUE(length == kExpected.size());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(
    kExpected.data(),
    buffer.data(),
    kExpected.size()
  );
}

void TestEncodePacketWithPayload() {
  light::Update update{};
  const Direct command{update};
  TEST_ASSERT_TRUE(update.Assign(
    light::Parameter::Red, control::MakeTimeline({{.to = 0x1234}})
  ));
  constexpr std::array<std::uint8_t, 10> expected{
    0x78, 0x56, 3, 0x10, 1, 0x01, 1, 0, 0x34, 0x12
  };
  std::array<std::uint8_t, 10> bytes{};
  const auto size{EncodePacket(bytes, 0x5678, 3, command)};
  TEST_ASSERT_TRUE(size == expected.size());
  TEST_ASSERT_TRUE(bytes == expected);
  light::Update decoded{};
  TEST_ASSERT_TRUE(Direct::DecodeInto(std::span{bytes}.subspan<4>(), decoded));
  TEST_ASSERT_TRUE(decoded == update);
}

void TestDirectUpdateRequiresExactLength() {
  constexpr std::array<std::uint8_t, 7> bytes{1, 0x01, 1, 0, 42, 0, 0};
  light::Update update{};
  for (std::size_t n{}; n <= bytes.size(); ++n) {
    const bool valid{Direct::DecodeInto(std::span{bytes}.first(n), update)};
    TEST_ASSERT_TRUE(valid == (n == 6));
  }
}

void TestInvalidUpdateLeavesPacketUntouched() {
  std::array<std::uint8_t, 10> bytes{};
  bytes.fill(0xAA);
  const auto before{bytes};
  light::Update update{};
  const Direct command{update};
  TEST_ASSERT_FALSE(EncodePacket(bytes, 1, 0, command).has_value());
  TEST_ASSERT_TRUE(bytes == before);
  TEST_ASSERT_TRUE(update.Assign(
    light::Parameter::White, control::MakeTimeline({{.to = 123}})
  ));
  for (std::size_t n{}; n < bytes.size(); ++n) {
    const auto output{std::span{bytes}.first(n)};
    TEST_ASSERT_FALSE(EncodePacket(output, 1, 0, command).has_value());
    TEST_ASSERT_TRUE(bytes == before);
  }
}

void TestEncodePacketPreservesUnusedBytes() {
  std::array<std::uint8_t, 6> buffer{};
  buffer.fill(0xAA);

  const auto length{EncodePacket(buffer, 0, protocol::kNoGroup, Ping{})};

  TEST_ASSERT_TRUE(length == 4);
  TEST_ASSERT_EQUAL_HEX8(0xAA, buffer[4]);
  TEST_ASSERT_EQUAL_HEX8(0xAA, buffer[5]);
}

}  // namespace

int RunPacketTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEncodePingPacket);
  RUN_TEST(TestEncodePacketWithPayload);
  RUN_TEST(TestDirectUpdateRequiresExactLength);
  RUN_TEST(TestInvalidUpdateLeavesPacketUntouched);
  RUN_TEST(TestEncodePacketPreservesUnusedBytes);

  return UNITY_END();
}

}  // namespace tests
