#include <array>
#include <cstdint>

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
  constexpr HeaderDescriptor kDescriptor{0xABCD, 0xFF, CommandId::LightUpdate};
  constexpr Header kExpected{0xCD, 0xAB, 0xFF, 0x13};

  const auto header{EncodeHeader(kDescriptor)};

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), header.data(), header.size());
}

void TestDecodeHeader() {
  constexpr Header kHeader{0x34, 0x12, 0x42, 0x13};

  const auto descriptor{DecodeHeader(kHeader)};

  TEST_ASSERT_TRUE(descriptor.has_value());
  TEST_ASSERT_EQUAL_HEX16(0x1234, descriptor->packet_id);
  TEST_ASSERT_EQUAL_HEX8(0x42, descriptor->group_id);
  TEST_ASSERT_TRUE(descriptor->command_id == CommandId::LightUpdate);
  TEST_ASSERT_EQUAL_HEX8(0x42, protocol::ExtractGroupId(kHeader));
}

void TestGroupedRequest() {
  constexpr HeaderDescriptor kRequest{0xFFFF, 7, CommandId::Go};

  TEST_ASSERT_FALSE(protocol::IsResponse(kRequest.command_id));
  TEST_ASSERT_TRUE(DecodeHeader(EncodeHeader(kRequest)) == kRequest);
}

void TestResponseIds() {
  constexpr std::array kResponses{
    CommandId::ResponseOk,
    CommandId::ResponseUnsupported,
    CommandId::ResponseInvalidPayload,
    CommandId::ResponseConflict,
  };

  for (const auto id : kResponses) {
    TEST_ASSERT_TRUE(protocol::IsResponse(id));

    const HeaderDescriptor descriptor{0, protocol::kNoGroup, id};
    TEST_ASSERT_TRUE(DecodeHeader(EncodeHeader(descriptor)) == descriptor);
  }
}

void TestRejectGroupedResponses() {
  for (const auto id : {0xF0, 0xF1, 0xF2, 0xF3}) {
    const Header header{0, 0, 1, static_cast<std::uint8_t>(id)};
    TEST_ASSERT_FALSE(DecodeHeader(header).has_value());
  }
}

void TestUnknownCommandPreservesHeader() {
  constexpr Header kHeader{0x34, 0x12, 7, 0x99};
  const auto descriptor{DecodeHeader(kHeader)};

  TEST_ASSERT_TRUE(descriptor.has_value());
  TEST_ASSERT_TRUE(descriptor->command_id == static_cast<CommandId>(0x99));
  TEST_ASSERT_FALSE(protocol::IsResponse(descriptor->command_id));
  TEST_ASSERT_TRUE(EncodeHeader(*descriptor) == kHeader);
}

}  // namespace

int RunHeaderTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEncodeHeader);
  RUN_TEST(TestDecodeHeader);
  RUN_TEST(TestGroupedRequest);
  RUN_TEST(TestResponseIds);
  RUN_TEST(TestRejectGroupedResponses);
  RUN_TEST(TestUnknownCommandPreservesHeader);

  return UNITY_END();
}

}  // namespace tests
