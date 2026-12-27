#include <array>
#include <cstdint>
#include <span>

#include <unity.h>

#include "light/parameter.hpp"
#include "protocol/get.hpp"
#include "protocol/packet.hpp"
#include "protocol/light_update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::EncodePacket;
using protocol::LightUpdate;
static_assert(protocol::kMaxPacketLength<LightUpdate> == 60);
using protocol::Ping;

void TestEncodePingPacket() {
  std::array<std::uint8_t, 4> buffer{};
  buffer.fill(0xFF);

  constexpr std::array<std::uint8_t, 4> kExpected{0xCD, 0xAB, 0x42, 0x00};

  const auto length{EncodePacket(buffer, 0xABCD, 0x42, Ping{})};

  TEST_ASSERT_EQUAL_UINT32(kExpected.size(), length);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(
    kExpected.data(),
    buffer.data(),
    kExpected.size()
  );
}

void TestEncodePacketWithPayload() {
  LightUpdate command;
  command.update.Set(light::Parameter::Red, {.red = 0x1234});
  constexpr std::array<std::uint8_t, 8> expected{
    0x78, 0x56, 3, 0x13, 1, 0, 0x34, 0x12
  };
  std::array<std::uint8_t, 8> bytes{};
  const auto size{EncodePacket(bytes, 0x5678, 3, command)};
  TEST_ASSERT_EQUAL_UINT32(expected.size(), size);
  TEST_ASSERT_TRUE(bytes == expected);
  TEST_ASSERT_TRUE(LightUpdate::Decode(std::span{bytes}.subspan(4)) == command);
}

void TestDirectUpdateRequiresExactLength() {
  constexpr std::array<std::uint8_t, 5> bytes{1, 0, 42, 0, 0};
  for (std::size_t n{}; n <= bytes.size(); ++n) {
    const auto decoded{LightUpdate::Decode(std::span{bytes}.first(n))};
    TEST_ASSERT_TRUE(decoded.has_value() == (n == 4));
  }
}

void TestInvalidUpdateLeavesPacketUntouched() {
  std::array<std::uint8_t, 7> bytes{};
  bytes.fill(0xAA);
  const auto before{bytes};
  LightUpdate command;
  TEST_ASSERT_EQUAL_UINT32(0, EncodePacket(bytes, 1, 0, command));
  command.update.Set(light::Parameter::White, {.white = 123});
  TEST_ASSERT_EQUAL_UINT32(0, EncodePacket(bytes, 1, 0, command));
  TEST_ASSERT_TRUE(bytes == before);
}

void TestEncodePacketPreservesUnusedBytes() {
  std::array<std::uint8_t, 6> buffer{};
  buffer.fill(0xAA);

  const auto length{EncodePacket(buffer, 0, protocol::kNoGroup, Ping{})};

  TEST_ASSERT_EQUAL_UINT32(4, length);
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
