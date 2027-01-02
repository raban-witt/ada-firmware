#include <array>
#include <cstdint>

#include <unity.h>

#include "protocol/header.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::CommandId;
using protocol::Header;

void TestEncodeHeader() {
  constexpr Header kDescriptor{0xABCD, 0xFF, CommandId::Direct};
  constexpr Header::Bytes kExpected{0xCD, 0xAB, 0xFF, 0x10};

  const auto header{kDescriptor.Encode()};

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), header.data(), header.size());
}

void TestDecodeHeader() {
  constexpr Header::Bytes kHeader{0x34, 0x12, 0x42, 0x10};

  const auto descriptor{Header::Decode(kHeader)};

  TEST_ASSERT_TRUE(descriptor.has_value());
  TEST_ASSERT_EQUAL_HEX16(0x1234, descriptor->packet_id);
  TEST_ASSERT_EQUAL_HEX8(0x42, descriptor->group_id);
  TEST_ASSERT_TRUE(descriptor->command_id == CommandId::Direct);
}

void TestGroupedRequest() {
  constexpr Header kRequest{0xFFFF, 7, CommandId::Go};

  TEST_ASSERT_FALSE(protocol::IsResponse(kRequest.command_id));
  TEST_ASSERT_TRUE(Header::Decode(kRequest.Encode()) == kRequest);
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

    const Header descriptor{0, protocol::kNoGroup, id};
    TEST_ASSERT_TRUE(Header::Decode(descriptor.Encode()) == descriptor);
  }
}

void TestRejectGroupedResponses() {
  for (const auto id : {0xF0, 0xF1, 0xF2, 0xF3}) {
    const Header::Bytes header{0, 0, 1, static_cast<std::uint8_t>(id)};
    TEST_ASSERT_FALSE(Header::Decode(header).has_value());
  }
}

void TestUnknownCommandPreservesHeader() {
  constexpr Header::Bytes kHeader{0x34, 0x12, 7, 0x99};
  const auto descriptor{Header::Decode(kHeader)};

  TEST_ASSERT_TRUE(descriptor.has_value());
  TEST_ASSERT_TRUE(descriptor->command_id == static_cast<CommandId>(0x99));
  TEST_ASSERT_FALSE(protocol::IsResponse(descriptor->command_id));
  TEST_ASSERT_TRUE(descriptor->Encode() == kHeader);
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
