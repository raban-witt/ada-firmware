#include <unity.h>

#include "controller/serial.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using controller::serial::Reader;

void Feed(Reader& reader, std::string_view input) {
  for (char c : input) {
    TEST_ASSERT_FALSE(reader.Push(c).has_value());
  }
}

void TestManualLine() {
  Reader reader;
  Feed(reader, "\r\nfade");
  const auto request{reader.Push('\r')};
  TEST_ASSERT_TRUE(request && request->tag.empty());
  TEST_ASSERT_TRUE(request->command == "fade");
  Feed(reader, "\n");
}

void TestTaggedLine() {
  Reader reader;
  Feed(reader, "@0123abcd ");
  Feed(reader, "ping");
  const auto request{reader.Push('\n')};
  TEST_ASSERT_TRUE(request && request->tag == "@0123abcd");
  TEST_ASSERT_TRUE(request->command == "ping");
}

void TestInvalidTags() {
  Reader reader;
  Feed(reader, "@123 cut\n@1234567z to\n@12345678fade\n@12345678 \n");
}

void TestDiscardOverflowUntilDelimiter() {
  Reader reader;
  Feed(reader, "@12345678 012345678901234567890123456789fade\nping");
  const auto request{reader.Push('\n')};
  TEST_ASSERT_TRUE(request && request->command == "ping");
}

}  // namespace

int RunSerialTests() {
  UNITY_BEGIN();
  RUN_TEST(TestManualLine);
  RUN_TEST(TestTaggedLine);
  RUN_TEST(TestInvalidTags);
  RUN_TEST(TestDiscardOverflowUntilDelimiter);
  return UNITY_END();
}

}  // namespace tests
