#include <unity.h>

#include "athom/session.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using athom::CanReturn;
using athom::CanStart;
using athom::Phase;
using athom::Slot;
using athom::ValidLayout;

constexpr Slot kApp0{0x10000, 0x180000};
constexpr Slot kApp1{0x190000, 0x180000};

void TestAthomKnownMigration() {
  TEST_ASSERT_TRUE(ValidLayout(2, kApp0, kApp1, "ada_migration"));
  TEST_ASSERT_FALSE(ValidLayout(2, kApp0, kApp1, "ada_migration_old"));
  TEST_ASSERT_FALSE(ValidLayout(2, kApp0, kApp1, "ada_athom_rx"));
}

void TestAthomRejectsUnexpectedSlots() {
  TEST_ASSERT_FALSE(ValidLayout(3, kApp0, kApp1, "ada_migration"));
  TEST_ASSERT_FALSE(ValidLayout(2, kApp1, kApp0, "ada_migration"));
  TEST_ASSERT_FALSE(
    ValidLayout(2, {0x10000, 0x100000}, kApp1, "ada_migration")
  );
  TEST_ASSERT_FALSE(
    ValidLayout(2, kApp0, {0x180000, 0x180000}, "ada_migration")
  );
}

void TestAthomStartRequiresVerifiedReturn() {
  TEST_ASSERT_TRUE(CanStart(Phase::Ready, true, "start-receiver", 0));
  TEST_ASSERT_FALSE(CanStart(Phase::Ready, false, "start-receiver", 0));
  TEST_ASSERT_FALSE(CanStart(Phase::Locked, true, "start-receiver", 0));
}

void TestAthomStartIsOneShot() {
  TEST_ASSERT_FALSE(CanStart(Phase::Running, true, "start-receiver", 0));
  TEST_ASSERT_FALSE(CanStart(Phase::Failed, true, "start-receiver", 0));
}

void TestAthomStartRequiresExplicitAction() {
  TEST_ASSERT_FALSE(CanStart(Phase::Ready, true, "", 0));
  TEST_ASSERT_FALSE(CanStart(Phase::Ready, true, "return-to-migration", 0));
  TEST_ASSERT_FALSE(CanStart(Phase::Ready, true, "start-receiver", 1));
}

void TestAthomReturnRequiresExplicitAction() {
  TEST_ASSERT_TRUE(CanReturn("return-to-migration", 0));
  TEST_ASSERT_FALSE(CanReturn("return-to-migration", 1));
  TEST_ASSERT_FALSE(CanReturn("boot-other-slot", 0));
  TEST_ASSERT_FALSE(CanReturn("overwrite-other-slot", 0));
  TEST_ASSERT_FALSE(CanReturn("", 0));
}

}  // namespace

int RunAthomSessionTests() {
  UNITY_BEGIN();

  RUN_TEST(TestAthomKnownMigration);
  RUN_TEST(TestAthomRejectsUnexpectedSlots);
  RUN_TEST(TestAthomStartRequiresVerifiedReturn);
  RUN_TEST(TestAthomStartIsOneShot);
  RUN_TEST(TestAthomStartRequiresExplicitAction);
  RUN_TEST(TestAthomReturnRequiresExplicitAction);

  return UNITY_END();
}

}  // namespace tests
