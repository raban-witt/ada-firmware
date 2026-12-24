#include <array>
#include <cstdint>

#include <unity.h>

#include "protocol/serialization.hpp"
#include "tests.hpp"

namespace tests {
namespace {

void TestReadUint16LE() {
  constexpr std::array<std::uint8_t, 3> kBytes{0x55, 0xCD, 0xAB};

  TEST_ASSERT_EQUAL_HEX16(0xABCD, protocol::ReadUint16LE(kBytes, 1));
}

void TestWriteUint16LE() {
  std::array<std::uint8_t, 4> bytes{0x55, 0, 0, 0xAA};
  constexpr std::array<std::uint8_t, 4> kExpected{0x55, 0xCD, 0xAB, 0xAA};

  protocol::WriteUint16LE(bytes, 1, 0xABCD);

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), bytes.data(), bytes.size());
}

void TestReadUint32LE() {
  constexpr std::array<std::uint8_t, 5> kBytes{0x55, 0xEF, 0xCD, 0xAB, 0x89};

  TEST_ASSERT_EQUAL_HEX32(0x89ABCDEFu, protocol::ReadUint32LE(kBytes, 1));
}

void TestWriteUint32LE() {
  std::array<std::uint8_t, 6> bytes{0x55, 0, 0, 0, 0, 0xAA};
  constexpr std::array<std::uint8_t, 6>
    kExpected{0x55, 0xEF, 0xCD, 0xAB, 0x89, 0xAA};

  protocol::WriteUint32LE(bytes, 1, 0x89ABCDEFu);

  TEST_ASSERT_EQUAL_HEX8_ARRAY(kExpected.data(), bytes.data(), bytes.size());
}

}  // namespace

int RunSerializationTests() {
  UNITY_BEGIN();

  RUN_TEST(TestReadUint16LE);
  RUN_TEST(TestWriteUint16LE);
  RUN_TEST(TestReadUint32LE);
  RUN_TEST(TestWriteUint32LE);

  return UNITY_END();
}

}  // namespace tests
