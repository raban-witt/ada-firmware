#include <cstdint>

#include <unity.h>

#include "groups/membership.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using groups::Membership;

void TestDefaultMembershipIsEmpty() {
  const Membership membership{};
  constexpr Membership::Bitmap kEmpty{};

  TEST_ASSERT_EQUAL_HEX8_ARRAY(
    kEmpty.data(), membership.bitmap().data(), kEmpty.size()
  );
  for (int id{}; id <= 255; ++id) {
    TEST_ASSERT_FALSE(membership.Contains(static_cast<std::uint8_t>(id)));
  }
}

void TestRepeatedAddAndRemove() {
  Membership membership{};
  membership.Add(6);
  membership.Add(7);
  membership.Add(7);
  TEST_ASSERT_TRUE(membership.Contains(7));

  membership.Remove(7);
  TEST_ASSERT_FALSE(membership.Contains(7));
  membership.Remove(7);
  TEST_ASSERT_FALSE(membership.Contains(7));
  TEST_ASSERT_TRUE(membership.Contains(6));
}

void TestGroupZeroIsIgnored() {
  Membership membership{};
  membership.Add(1);
  membership.Add(7);
  membership.Add(255);
  const auto before{membership.bitmap()};

  membership.Add(0);
  TEST_ASSERT_FALSE(membership.Contains(0));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(
    before.data(), membership.bitmap().data(), before.size()
  );

  membership.Remove(0);
  TEST_ASSERT_FALSE(membership.Contains(0));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(
    before.data(), membership.bitmap().data(), before.size()
  );
}

void TestAllGroupIds() {
  Membership membership{};
  for (int id{1}; id <= 255; ++id) {
    const auto group{static_cast<std::uint8_t>(id)};
    TEST_ASSERT_FALSE(membership.Contains(group));
    membership.Add(group);
    TEST_ASSERT_TRUE(membership.Contains(group));
  }

  for (int id{1}; id <= 255; ++id) {
    const auto group{static_cast<std::uint8_t>(id)};
    TEST_ASSERT_TRUE(membership.Contains(group));
    membership.Remove(group);
    TEST_ASSERT_FALSE(membership.Contains(group));
    TEST_ASSERT_FALSE(membership.Contains(static_cast<std::uint8_t>(id - 1)));
    if (id < 255) {
      TEST_ASSERT_TRUE(membership.Contains(static_cast<std::uint8_t>(id + 1)));
    }
  }

  TEST_ASSERT_TRUE(membership.bitmap() == Membership::Bitmap{});
}

void TestBitmapEncoding() {
  Membership membership{};
  membership.Add(1);
  membership.Add(7);
  membership.Add(8);
  membership.Add(15);
  membership.Add(16);
  membership.Add(255);

  Membership::Bitmap expected{};
  expected[0] = 0x82;
  expected[1] = 0x81;
  expected[2] = 0x01;
  expected[31] = 0x80;
  TEST_ASSERT_EQUAL_HEX8_ARRAY(
    expected.data(), membership.bitmap().data(), expected.size()
  );
}

void TestClearRemovesAllGroups() {
  Membership::Bitmap full{};
  full.fill(0xFF);
  Membership membership{full};

  membership.Clear();

  TEST_ASSERT_TRUE(membership.bitmap() == Membership::Bitmap{});
  TEST_ASSERT_FALSE(membership.Contains(1));
  TEST_ASSERT_FALSE(membership.Contains(255));
}

void TestImportClearsOnlyGroupZero() {
  Membership::Bitmap input{};
  input.fill(0xFF);
  const auto before{input};
  auto expected{input};
  expected[0] = 0xFE;

  const Membership membership{input};

  TEST_ASSERT_EQUAL_HEX8_ARRAY(before.data(), input.data(), before.size());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(
    expected.data(), membership.bitmap().data(), expected.size()
  );
  TEST_ASSERT_FALSE(membership.Contains(0));
  for (int id{1}; id <= 255; ++id) {
    TEST_ASSERT_TRUE(membership.Contains(static_cast<std::uint8_t>(id)));
  }
}

void TestBitmapRoundTrip() {
  Membership original{};
  original.Add(1);
  original.Add(42);
  original.Add(255);

  const Membership restored{original.bitmap()};

  TEST_ASSERT_TRUE(restored.bitmap() == original.bitmap());
  TEST_ASSERT_TRUE(restored.Contains(1));
  TEST_ASSERT_TRUE(restored.Contains(42));
  TEST_ASSERT_TRUE(restored.Contains(255));
  TEST_ASSERT_FALSE(restored.Contains(43));
}

}  // namespace

int RunMembershipTests() {
  UNITY_BEGIN();

  RUN_TEST(TestDefaultMembershipIsEmpty);
  RUN_TEST(TestRepeatedAddAndRemove);
  RUN_TEST(TestGroupZeroIsIgnored);
  RUN_TEST(TestAllGroupIds);
  RUN_TEST(TestBitmapEncoding);
  RUN_TEST(TestClearRemovesAllGroups);
  RUN_TEST(TestImportClearsOnlyGroupZero);
  RUN_TEST(TestBitmapRoundTrip);

  return UNITY_END();
}

}  // namespace tests
