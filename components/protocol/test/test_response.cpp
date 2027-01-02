#include <unity.h>

#include "protocol/header.hpp"
#include "protocol/response.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::CommandId;
using protocol::EncodeResponse;
using protocol::Header;

void TestEncodeResponseOk() {
  constexpr Header::Bytes kExpected{0xCD, 0xAB, 0, 0xF0};

  const auto header{EncodeResponse(0xABCD, CommandId::ResponseOk)};

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), header.data(), header.size());
}

void TestEncodeResponseUnsupported() {
  constexpr Header::Bytes kExpected{0, 0, 0, 0xF1};

  const auto header{EncodeResponse(0, CommandId::ResponseUnsupported)};

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), header.data(), header.size());
}

void TestEncodeResponseInvalidPayload() {
  constexpr Header::Bytes kExpected{0xFF, 0xFF, 0, 0xF2};

  const auto header{EncodeResponse(0xFFFF, CommandId::ResponseInvalidPayload)};

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), header.data(), header.size());
}

}  // namespace

int RunResponseTests() {
  UNITY_BEGIN();

  RUN_TEST(TestEncodeResponseOk);
  RUN_TEST(TestEncodeResponseUnsupported);
  RUN_TEST(TestEncodeResponseInvalidPayload);

  return UNITY_END();
}

}  // namespace tests
