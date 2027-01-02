#include <array>
#include <cstdint>

#include <unity.h>

#include "protocol/ping.hpp"
#include "tests.hpp"

namespace tests {
namespace {

void TestPingAcceptsEmptyPayload() {
  TEST_ASSERT_TRUE(protocol::Ping::Decode({}).has_value());
}

void TestPingRejectsNonEmptyPayload() {
  constexpr std::array<std::uint8_t, 1> kSingleByte{0};
  constexpr std::array<std::uint8_t, 2> kTwoBytes{0x12, 0x34};

  TEST_ASSERT_FALSE(protocol::Ping::Decode(kSingleByte).has_value());
  TEST_ASSERT_FALSE(protocol::Ping::Decode(kTwoBytes).has_value());
}

}  // namespace

int RunPingTests() {
  UNITY_BEGIN();

  RUN_TEST(TestPingAcceptsEmptyPayload);
  RUN_TEST(TestPingRejectsNonEmptyPayload);

  return UNITY_END();
}

}  // namespace tests
