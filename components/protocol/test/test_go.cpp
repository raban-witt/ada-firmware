#include <array>
#include <cstdint>
#include <span>

#include <unity.h>

#include "protocol/go.hpp"
#include "protocol/packet.hpp"
#include "protocol/response.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::Go;

static_assert(protocol::Command<Go>);

void TestGroupedGoPacket() {
  constexpr Go go{{0x12345678, 0xABCDEF01}};
  constexpr std::array<std::uint8_t, 12> expected{
    0x34,
    0x12,
    7,
    0x21,
    0x78,
    0x56,
    0x34,
    0x12,
    1,
    0xEF,
    0xCD,
    0xAB,
  };
  std::array<std::uint8_t, 12> bytes{};
  const auto size{protocol::EncodePacket(bytes, 0x1234, 7, go)};
  TEST_ASSERT_TRUE(size == expected.size());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), bytes.data(), expected.size());
  TEST_ASSERT_TRUE(Go::Decode(std::span{bytes}.subspan(4)) == go);
}

void TestGoRejectsWrongLength() {
  std::array<std::uint8_t, 9> bytes{};
  bytes.fill(1);
  TEST_ASSERT_FALSE(Go::Decode(bytes).has_value());
  TEST_ASSERT_FALSE(Go::Decode(std::span{bytes}.first<7>()).has_value());
}

void TestGoRejectsZeroIds() {
  std::array<std::uint8_t, 8> bytes{};
  bytes[0] = 1;
  TEST_ASSERT_FALSE(Go::Decode(bytes).has_value());
  bytes[0] = 0;
  bytes[4] = 1;
  TEST_ASSERT_FALSE(Go::Decode(bytes).has_value());
}

void TestConflictResponseUsesRequestId() {
  const auto ack{
    protocol::EncodeResponse(0xABCD, protocol::CommandId::ResponseConflict)
  };
  constexpr protocol::Header::Bytes expected{0xCD, 0xAB, 0, 0xF3};
  TEST_ASSERT_TRUE(ack == expected);
}

}  // namespace

int RunGoTests() {
  UNITY_BEGIN();

  RUN_TEST(TestGroupedGoPacket);
  RUN_TEST(TestGoRejectsWrongLength);
  RUN_TEST(TestGoRejectsZeroIds);
  RUN_TEST(TestConflictResponseUsesRequestId);

  return UNITY_END();
}

}  // namespace tests
