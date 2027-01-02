#include <cstdint>
#include <expected>

#include <unity.h>

#include "control/timeline.hpp"
#include "cue_slot.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using protocol::CueKey;
using receiver::CueSlot;
using receiver::GoError;
using receiver::PrepareResult;

constexpr CueKey kKey{5, 42};
constexpr CueKey kNext{5, 43};

constexpr light::Update Red(std::uint16_t intensity) {
  light::Update update;
  const auto timeline = control::MakeTimeline({{.to = intensity}});
  if (!update.Assign(light::Parameter::Red, timeline)) {
    return light::Update{};
  }
  return update;
}

void TestSlotInitiallyEmpty() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Find({}) == std::unexpected{GoError::Unknown});
  TEST_ASSERT_TRUE(slot.Find(kKey) == std::unexpected{GoError::Unknown});
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Find(kKey).has_value());
  TEST_ASSERT_TRUE(**slot.Find(kKey) == Red(1));
}

void TestRetryAfterLostAck() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Duplicate);
  TEST_ASSERT_TRUE(slot.Find(kKey).has_value());
}

void TestConflictPreservesOriginal() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(2)) == PrepareResult::Conflict);
  TEST_ASSERT_TRUE(slot.Find(kKey).has_value());
  TEST_ASSERT_TRUE(**slot.Find(kKey) == Red(1));
}

void TestNewerCueSupersedesAndRejectsLateRetry() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Prepare(kNext, Red(2)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Conflict);
  TEST_ASSERT_TRUE(slot.Find(kKey) == std::unexpected{GoError::Unknown});
  TEST_ASSERT_TRUE(slot.Find(kNext).has_value());
}

void TestNewSessionSupersedesHigherCueNumber() {
  CueSlot slot;
  constexpr CueKey boot{6, 1};
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Prepare(boot, Red(2)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Prepare(kNext, Red(3)) == PrepareResult::Conflict);
  TEST_ASSERT_TRUE(slot.Find(boot).has_value());
  TEST_ASSERT_TRUE(slot.Find(kKey) == std::unexpected{GoError::Unknown});
}

void TestWrongGoDoesNotConsume() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Find(kNext) == std::unexpected{GoError::Unknown});
  slot.Consume(kNext);
  TEST_ASSERT_TRUE(slot.Find(kKey).has_value());
}

void TestConsumptionPreventsRearming() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(slot.Find(kKey).has_value());
  slot.Consume(kKey);
  TEST_ASSERT_TRUE(slot.Find(kKey) == std::unexpected{GoError::Consumed});
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Conflict);
  TEST_ASSERT_TRUE(slot.Find(kKey) == std::unexpected{GoError::Consumed});
  TEST_ASSERT_TRUE(slot.Prepare(kNext, Red(1)) == PrepareResult::Stored);
}

void TestInvalidPrepareDoesNotAdvanceSlot() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Prepare(kNext, {}) == PrepareResult::Conflict);
  TEST_ASSERT_TRUE(slot.Prepare({6, 0}, Red(1)) == PrepareResult::Conflict);
  TEST_ASSERT_TRUE(slot.Prepare(kKey, Red(1)) == PrepareResult::Stored);
}

}  // namespace

int RunCueSlotTests() {
  UNITY_BEGIN();

  RUN_TEST(TestSlotInitiallyEmpty);
  RUN_TEST(TestRetryAfterLostAck);
  RUN_TEST(TestConflictPreservesOriginal);
  RUN_TEST(TestNewerCueSupersedesAndRejectsLateRetry);
  RUN_TEST(TestNewSessionSupersedesHigherCueNumber);
  RUN_TEST(TestWrongGoDoesNotConsume);
  RUN_TEST(TestConsumptionPreventsRearming);
  RUN_TEST(TestInvalidPrepareDoesNotAdvanceSlot);

  return UNITY_END();
}

}  // namespace tests
