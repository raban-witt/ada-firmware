#include <array>
#include <cstdint>
#include <utility>

#include <unity.h>

#include "protocol/header.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::CommandId;
using protocol::DecodeHeader;
using protocol::EncodeHeader;
using protocol::Header;
using protocol::HeaderDescriptor;

void TestEncodeHeader() {
  constexpr HeaderDescriptor kDescriptor{0xABCD, 0xFF, CommandId::LightSet};
  constexpr Header kExpected{0xCD, 0xAB, 0xFF, 0x10};

  const auto header{EncodeHeader(kDescriptor)};

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), header.data(), header.size());
}

void TestDecodeHeader() {
  constexpr Header kHeader{0x34, 0x12, 0x42, 0x11};

  const auto descriptor{DecodeHeader(kHeader)};

  TEST_ASSERT_TRUE(descriptor.has_value());
  TEST_ASSERT_EQUAL_HEX16(0x1234, descriptor->packet_id);
  TEST_ASSERT_EQUAL_HEX8(0x42, descriptor->group_id);
  TEST_ASSERT_TRUE(descriptor->command_id == CommandId::LightFadeTo);
  TEST_ASSERT_EQUAL_HEX8(0x42, protocol::ExtractGroupId(kHeader));
}

void TestRequestIds() {
  constexpr std::array kRequests{
    CommandId::Ping,
    CommandId::GetState,
    CommandId::GetConfig,
    CommandId::GetInfo,
    CommandId::LightSet,
    CommandId::LightFadeTo,
    CommandId::LightFadeFromTo,
  };

  for (const auto id : kRequests) {
    TEST_ASSERT_TRUE(protocol::IsKnownCommand(id));
    TEST_ASSERT_FALSE(protocol::IsResponse(id));

    const HeaderDescriptor descriptor{0xFFFF, 1, id};
    TEST_ASSERT_TRUE(DecodeHeader(EncodeHeader(descriptor)) == descriptor);
  }
}

void TestResponseIds() {
  constexpr std::array kResponses{
    CommandId::ResponseOk,
    CommandId::ResponseUnsupported,
    CommandId::ResponseInvalidPayload,
  };

  for (const auto id : kResponses) {
    TEST_ASSERT_TRUE(protocol::IsKnownCommand(id));
    TEST_ASSERT_TRUE(protocol::IsResponse(id));

    const HeaderDescriptor descriptor{0, protocol::kNoGroup, id};
    TEST_ASSERT_TRUE(DecodeHeader(EncodeHeader(descriptor)) == descriptor);
  }
}

void TestRejectGroupedResponses() {
  for (const auto id : {0xF0, 0xF1, 0xF2}) {
    const Header header{0, 0, 1, static_cast<std::uint8_t>(id)};
    TEST_ASSERT_FALSE(DecodeHeader(header).has_value());
  }
}

void TestRejectUnknownCommands() {
  for (const auto value : {0x04, 0x0F, 0x13, 0xEF, 0xF3, 0xFF}) {
    const auto id{static_cast<CommandId>(value)};
    const Header header{0, 0, 0, std::to_underlying(id)};

    TEST_ASSERT_FALSE(protocol::IsKnownCommand(id));
    TEST_ASSERT_FALSE(protocol::IsResponse(id));
    TEST_ASSERT_FALSE(DecodeHeader(header).has_value());
  }
}

}  // namespace

int RunHeaderTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEncodeHeader);
  RUN_TEST(TestDecodeHeader);
  RUN_TEST(TestRequestIds);
  RUN_TEST(TestResponseIds);
  RUN_TEST(TestRejectGroupedResponses);
  RUN_TEST(TestRejectUnknownCommands);

  return UNITY_END();
}

}  // namespace tests
