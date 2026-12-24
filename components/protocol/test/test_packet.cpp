#include <array>
#include <cstdint>

#include <unity.h>

#include "light/parameter.hpp"
#include "protocol/get.hpp"
#include "protocol/packet.hpp"
#include "protocol/set.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::EncodePacket;
using protocol::LightSet;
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
  constexpr LightSet kCommand{
    .mask = light::Parameter::Red,
    .state = {.red = 0x1234, .temperature = 3000, .brightness = 0xFFFF},
  };

  constexpr std::array<std::uint8_t, 17> kExpected{
    0x78,
    0x56,
    0x03,
    0x10,
    0x01,
    0x34,
    0x12,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0xB8,
    0x0B,
    0xFF,
    0xFF
  };

  std::array<std::uint8_t, 17> buffer{};
  buffer.fill(0xAA);

  const auto length{EncodePacket(buffer, 0x5678, 3, kCommand)};

  TEST_ASSERT_EQUAL_UINT32(kExpected.size(), length);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(
    kExpected.data(),
    buffer.data(),
    kExpected.size()
  );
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
  RUN_TEST(TestEncodePacketPreservesUnusedBytes);

  return UNITY_END();
}

}  // namespace tests
