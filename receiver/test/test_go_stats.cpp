#include <chrono>
#include <expected>
#include <type_traits>

#include <unity.h>

#include "control/timeline.hpp"
#include "cue_slot.hpp"
#include "output.hpp"
#include "stats.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using namespace std::chrono_literals;
using receiver::CueSlot;
using receiver::DispatchGo;
using receiver::GoError;
using receiver::PrepareResult;

constexpr protocol::CueKey kKey{5, 42};
constexpr protocol::CueKey kNext{5, 43};
constexpr auto kUpdate{[] {
  light::Update update;
  const auto timeline = control::MakeTimeline({{.to = 42}});
  if (!update.Assign(light::Parameter::Red, timeline)) {
    return light::Update{};
  }
  return update;
}()};

static_assert(std::is_trivially_copyable_v<output::ReceivedUpdate>);

void TestDoubleBroadcastSubmitsOnce() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Prepare(kKey, kUpdate) == PrepareResult::Stored);
  unsigned calls{};
  const auto submit{[&](const light::Update& update) {
    ++calls;
    return update == kUpdate;
  }};
  TEST_ASSERT_TRUE(DispatchGo(slot, kKey, submit).has_value());
  TEST_ASSERT_TRUE(DispatchGo(slot, kKey, submit) == std::unexpected{GoError::Consumed});
  TEST_ASSERT_EQUAL_UINT32(1, calls);
}

void TestFullOutputQueuePreservesCueForSecondBroadcast() {
  CueSlot slot;
  TEST_ASSERT_TRUE(slot.Prepare(kKey, kUpdate) == PrepareResult::Stored);
  unsigned calls{};
  const auto submit{[&](const light::Update&) { return ++calls == 2; }};
  TEST_ASSERT_TRUE(DispatchGo(slot, kKey, submit) == std::unexpected{GoError::OutputFull});
  TEST_ASSERT_TRUE(slot.Find(kKey).has_value());
  TEST_ASSERT_TRUE(DispatchGo(slot, kKey, submit).has_value());
  TEST_ASSERT_TRUE(slot.Find(kKey) == std::unexpected{GoError::Consumed});
  TEST_ASSERT_EQUAL_UINT32(2, calls);
}

void TestUnknownGoNeverSubmitsOrConsumes() {
  CueSlot slot;
  unsigned calls{};
  const auto submit{[&](const light::Update&) { ++calls; return true; }};
  TEST_ASSERT_TRUE(DispatchGo(slot, kKey, submit) == std::unexpected{GoError::Unknown});
  TEST_ASSERT_TRUE(slot.Prepare(kNext, kUpdate) == PrepareResult::Stored);
  TEST_ASSERT_TRUE(DispatchGo(slot, kKey, submit) == std::unexpected{GoError::Unknown});
  TEST_ASSERT_TRUE(slot.Find(kNext).has_value());
  TEST_ASSERT_EQUAL_UINT32(0, calls);
}

void TestGoErrorCounters() {
  receiver::GoStats stats{};
  receiver::RecordGoError(stats, GoError::Consumed);
  receiver::RecordGoError(stats, GoError::Unknown);
  receiver::RecordGoError(stats, GoError::Unknown);
  receiver::RecordGoError(stats, GoError::OutputFull);
  TEST_ASSERT_EQUAL_UINT32(1, stats.duplicates);
  TEST_ASSERT_EQUAL_UINT32(2, stats.unknown);
  TEST_ASSERT_EQUAL_UINT32(1, stats.output_full);
  TEST_ASSERT_EQUAL_UINT32(0, stats.processing.count);
  TEST_ASSERT_EQUAL_UINT32(0, stats.submitted);
  TEST_ASSERT_EQUAL_UINT32(0, stats.applied);
}

void TestGoApplicationIsIndependentOfSubmission() {
  receiver::GoStats stats{};
  protocol::CueKey last{};
  receiver::RecordSubmission(stats, 20us);
  TEST_ASSERT_EQUAL_UINT32(1, stats.submitted);
  TEST_ASSERT_EQUAL_UINT32(20, stats.processing.max_us);
  TEST_ASSERT_EQUAL_UINT32(0, stats.applied);
  receiver::RecordApplication(stats, last, kKey, 70us);
  TEST_ASSERT_EQUAL_UINT32(1, stats.applied);
  TEST_ASSERT_EQUAL_UINT32(0, stats.repeated_applications);
  TEST_ASSERT_EQUAL_UINT32(70, stats.application.max_us);
  TEST_ASSERT_TRUE(last == kKey);
}

void TestRepeatedApplicationUsesFullKey() {
  receiver::GoStats stats{};
  protocol::CueKey last{};
  receiver::RecordApplication(stats, last, kKey, 21us);
  receiver::RecordApplication(stats, last, kKey, 22us);
  receiver::RecordApplication(stats, last, kNext, 23us);
  receiver::RecordApplication(stats, last, {6, kNext.cue_id}, 24us);
  TEST_ASSERT_EQUAL_UINT32(4, stats.applied);
  TEST_ASSERT_EQUAL_UINT32(1, stats.repeated_applications);
  TEST_ASSERT_EQUAL_UINT32(4, stats.application.count);
  TEST_ASSERT_TRUE(stats.application.total_us == 90);
}

void TestDirectUpdateHasNoCueKey() {
  const output::ReceivedUpdate direct{kUpdate, {}};
  const output::ReceivedUpdate go{kUpdate, {}, kKey};
  TEST_ASSERT_FALSE(direct.cue_key.has_value());
  TEST_ASSERT_TRUE(go.cue_key == kKey);
}

}  // namespace

int RunGoStatsTests() {
  UNITY_BEGIN();
  RUN_TEST(TestDoubleBroadcastSubmitsOnce);
  RUN_TEST(TestFullOutputQueuePreservesCueForSecondBroadcast);
  RUN_TEST(TestUnknownGoNeverSubmitsOrConsumes);
  RUN_TEST(TestGoErrorCounters);
  RUN_TEST(TestGoApplicationIsIndependentOfSubmission);
  RUN_TEST(TestRepeatedApplicationUsesFullKey);
  RUN_TEST(TestDirectUpdateHasNoCueKey);
  return UNITY_END();
}

}  // namespace tests
