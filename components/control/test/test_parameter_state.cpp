#include <unity.h>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "animation/timing.hpp"
#include "control/instruction.hpp"
#include "control/live_mapping.hpp"
#include "control/parameter_state.hpp"
#include "control/signal_store.hpp"
#include "control/timeline.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using control::Hold;
using control::LiveTransition;
using control::SignalId;
using control::MakeTimeline;

constexpr LiveTransition Live(SignalId id, animation::Duration duration = 0) {
  return {
    .mapping = {.signal_id = id, .input_max = 100, .to = 8000},
    .duration = duration
  };
}

struct Fixture {
  control::ParameterState parameter{};
  control::SignalStore signals{};
  animation::EasingCache cache{};

  void Apply(const control::Instruction& instruction, animation::Timestamp now) {
    parameter.Apply(instruction, now, signals, cache);
  }

  void Signal(SignalId id, control::SignalValue value, animation::Timestamp now) {
    if (signals.Set(id, value)) {
      parameter.OnFirstSignal(id, now);
    }
  }

  auto ValueAt(animation::Timestamp now) {
    return parameter.ValueAt(now, signals, cache);
  }
};

void TestLateTargetKeepsOriginalDeadline() {
  Fixture f;
  f.Apply(MakeTimeline({{.to = 2000}}), 0);
  f.Apply(Live(0, 200), 100);
  f.Signal(1, 50, 150);
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(150, f.signals));
  TEST_ASSERT_EQUAL_UINT16(2000, f.ValueAt(150));

  f.Signal(0, 100, 200);
  TEST_ASSERT_TRUE(f.parameter.IsAnimating(200, f.signals));
  TEST_ASSERT_EQUAL_UINT16(2000, f.ValueAt(200));
  TEST_ASSERT_EQUAL_UINT16(5000, f.ValueAt(250));
  TEST_ASSERT_EQUAL_UINT16(8000, f.ValueAt(300));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(300, f.signals));
}

void TestSignalAtDeadlineAppliesImmediately() {
  Fixture f;
  f.Apply(Live(2, 100), 10);
  f.Signal(2, 50, 110);
  TEST_ASSERT_EQUAL_UINT16(4000, f.ValueAt(110));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(110, f.signals));
}

void TestWaitingKeepsLiveSourcePastDeadline() {
  Fixture f;
  f.Signal(1, 25, 0);
  f.Apply(Live(1), 0);
  f.Apply(Live(2, 100), 10);
  f.Signal(1, 75, 200);
  TEST_ASSERT_EQUAL_UINT16(6000, f.ValueAt(200));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(200, f.signals));
  f.Signal(2, 0, 210);
  TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(210));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(210, f.signals));
}

void TestImmediateLiveWaitsForFirstValue() {
  Fixture f;
  f.Apply(MakeTimeline({{.to = 123}}), 0);
  f.Apply(Live(4), 10);
  TEST_ASSERT_EQUAL_UINT16(123, f.ValueAt(10));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(10, f.signals));
  f.Signal(4, 25, 20);
  TEST_ASSERT_EQUAL_UINT16(2000, f.ValueAt(20));
}

void TestInterruptedLiveBlendTakesSnapshotAtApplyTime() {
  Fixture f;
  f.Signal(1, 0, 0);
  f.Signal(2, 100, 0);
  f.Apply(Live(1), 0);
  f.Apply(Live(2, 200), 100);
  f.Signal(1, 50, 150);
  // No frame was sampled before the interruption.
  f.Apply(MakeTimeline({{.duration = 100, .to = 0}}), 200);
  TEST_ASSERT_EQUAL_UINT16(6000, f.ValueAt(200));
  f.Signal(1, 0, 210);
  f.Signal(2, 0, 220);
  TEST_ASSERT_EQUAL_UINT16(3000, f.ValueAt(250));
  TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(300));
}

void TestCompletedLiveSourceStaysDynamicDuringFadeOut() {
  Fixture f;
  f.Signal(1, 100, 0);
  f.Apply(Live(1, 100), 0);
  f.Apply(MakeTimeline({{.duration = 100, .to = 0}}), 100);
  f.Signal(1, 50, 150);
  TEST_ASSERT_EQUAL_UINT16(2000, f.ValueAt(150));
  TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(200));
}

void TestReplacingExpiredWaitPreservesLiveSource() {
  Fixture f;
  f.Signal(1, 25, 0);
  f.Apply(Live(1), 0);
  f.Apply(Live(2, 100), 10);
  f.Apply(Live(3, 200), 150);
  f.Signal(2, 100, 175);
  f.Signal(1, 50, 180);
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(180, f.signals));
  TEST_ASSERT_EQUAL_UINT16(4000, f.ValueAt(180));
  f.Signal(3, 100, 250);
  TEST_ASSERT_EQUAL_UINT16(6000, f.ValueAt(300));
}

void TestHoldCancelsWaitAndFreezesCurrentSource() {
  Fixture f;
  f.Signal(1, 25, 0);
  f.Apply(Live(1), 0);
  f.Apply(Live(2, 200), 10);
  f.Signal(1, 50, 20);
  f.Apply(Hold{}, 30);
  f.Signal(1, 100, 40);
  f.Signal(2, 100, 50);
  TEST_ASSERT_EQUAL_UINT16(4000, f.ValueAt(250));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(50, f.signals));
}

void TestHoldFreezesLiveBlendWithoutPriorFrame() {
  Fixture f;
  f.Signal(1, 25, 0);
  f.Signal(2, 75, 0);
  f.Apply(Live(1), 0);
  f.Apply(Live(2, 100), 10);
  f.Apply(Hold{}, 35);
  f.Signal(1, 100, 40);
  f.Signal(2, 0, 40);
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(40, f.signals));
  TEST_ASSERT_EQUAL_UINT16(3000, f.ValueAt(110));
}

void TestExplicitStartOverridesLiveBlendSnapshot() {
  Fixture f;
  f.Signal(1, 100, 0);
  f.Apply(Live(1, 100), 0);
  f.Apply(MakeTimeline({{.duration = 100, .from = 0, .to = 2000}}), 50);
  TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(50));
  f.Signal(1, 50, 75);
  TEST_ASSERT_EQUAL_UINT16(1000, f.ValueAt(100));
}

void TestResetStopsLiveBlend() {
  Fixture f;
  f.Signal(1, 100, 0);
  f.Apply(Live(1, 100), 0);
  TEST_ASSERT_TRUE(f.parameter.IsAnimating(50, f.signals));

  f.parameter.Reset(321);
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(50, f.signals));
  TEST_ASSERT_EQUAL_UINT16(321, f.ValueAt(50));
  f.Signal(1, 0, 60);
  TEST_ASSERT_EQUAL_UINT16(321, f.ValueAt(100));
}

void TestResetCancelsWait() {
  Fixture f;
  f.Apply(Live(1, 100), 0);
  f.parameter.Reset(456);
  TEST_ASSERT_EQUAL_UINT16(456, f.ValueAt(10));

  f.Signal(1, 100, 20);
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(20, f.signals));
  TEST_ASSERT_EQUAL_UINT16(456, f.ValueAt(100));
}

void TestSetCancelsWait() {
  Fixture f;
  f.Apply(Live(1, 100), 0);
  f.Apply(MakeTimeline({{.to = 123}}), 10);
  f.Signal(1, 100, 20);
  TEST_ASSERT_EQUAL_UINT16(123, f.ValueAt(100));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(100, f.signals));
}

void TestDelayedFadeUsesCurrentLiveValue() {
  Fixture f;
  f.Signal(1, 25, 0);
  f.Apply(Live(1), 0);
  f.Apply(MakeTimeline({{.start = 100, .duration = 100, .to = 0}}), 10);
  f.Signal(1, 50, 90);
  TEST_ASSERT_EQUAL_UINT16(4000, f.ValueAt(110));
  f.Signal(1, 100, 160);
  TEST_ASSERT_EQUAL_UINT16(4000, f.ValueAt(160));
  TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(210));
}

void TestInterruptedSecondActionWithoutPriorFrame() {
  Fixture f;
  f.Apply(MakeTimeline({
    {.duration = 100, .from = 0, .to = 8000},
    {.start = 200, .duration = 100, .to = 0, .easing = animation::Easing::QuadIn},
  }), 10);
  f.Apply(MakeTimeline({{.duration = 100, .to = 0}}), 260);
  TEST_ASSERT_EQUAL_UINT16(6000, f.ValueAt(260));
  TEST_ASSERT_EQUAL_UINT16(3000, f.ValueAt(310));
}

void TestSkippedFramesAndDelayedSet() {
  Fixture f;
  f.parameter.Reset(200);
  f.Apply(MakeTimeline({
    {.start = 10, .duration = 40, .to = 1000},
    {.start = 80, .duration = 40, .to = 200},
    {.start = 150, .to = 70},
  }), 100);

  TEST_ASSERT_TRUE(f.parameter.IsAnimating(101, f.signals));
  TEST_ASSERT_EQUAL_UINT16(600, f.ValueAt(200));
  TEST_ASSERT_TRUE(f.parameter.IsAnimating(249, f.signals));
  TEST_ASSERT_EQUAL_UINT16(200, f.ValueAt(249));
  TEST_ASSERT_EQUAL_UINT16(70, f.ValueAt(250));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(250, f.signals));
}

void TestDelayedExplicitStartAndHoldCancelFutureActions() {
  Fixture f;
  f.parameter.Reset(42);
  f.Apply(MakeTimeline({
    {.start = 10, .duration = 20, .from = 0, .to = 1000},
    {.start = 40, .to = 12},
  }), 100);
  TEST_ASSERT_EQUAL_UINT16(42, f.ValueAt(109));
  TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(110));
  f.Apply(Hold{}, 120);
  TEST_ASSERT_EQUAL_UINT16(500, f.ValueAt(150));
  TEST_ASSERT_FALSE(f.parameter.IsAnimating(150, f.signals));
}

void TestInterruptedDelayPreservesLiveSource() {
  Fixture f;
  f.Signal(1, 25, 0);
  f.Apply(Live(1), 0);
  f.Apply(MakeTimeline({{.start = 100, .to = 42}}), 10);
  f.Signal(1, 50, 20);
  TEST_ASSERT_EQUAL_UINT16(4000, f.ValueAt(20));
  f.Apply(MakeTimeline({{.duration = 100, .to = 0}}), 30);
  f.Signal(1, 100, 80);
  TEST_ASSERT_EQUAL_UINT16(4000, f.ValueAt(80));
  TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(130));
}

void TestLiveBlendResamplesBothSources() {
  Fixture f;
  f.Signal(1, 0, 0);
  f.Signal(2, 100, 0);
  f.Apply(Live(1), 0);
  auto live{Live(2, 100)};
  live.mapping.easing = animation::Easing::QuadIn;
  live.easing = animation::Easing::CubicIn;
  f.Apply(live, 10);
  f.Signal(1, 75, 50);
  f.Signal(2, 50, 60);
  TEST_ASSERT_EQUAL_UINT16(5500, f.ValueAt(60));
  TEST_ASSERT_EQUAL_UINT16(2000, f.ValueAt(110));
  f.Signal(2, 100, 111);
  TEST_ASSERT_EQUAL_UINT16(8000, f.ValueAt(111));
}

void TestLongDescendingFadeAtLargeTimestamp() {
  Fixture f;
  constexpr animation::Timestamp start{9'000'000'000};
  constexpr animation::Duration duration{1'200'000'000};
  f.Apply(MakeTimeline({{.duration = duration, .from = 50000, .to = 10000}}),
          start);
  TEST_ASSERT_EQUAL_UINT16(30000, f.ValueAt(start + duration / 2));
  TEST_ASSERT_EQUAL_UINT16(10000, f.ValueAt(start + duration));
  TEST_ASSERT_EQUAL_UINT16(10000, f.ValueAt(start + 5'000'000'000));
}

void TestFadeEndpointsAndOvershoot() {
  Fixture f;
  using animation::Easing;
  for (int id{}; id < static_cast<int>(Easing::Count); ++id) {
    const auto easing{static_cast<Easing>(id)};
    f.Apply(MakeTimeline({
      {.duration = 100, .from = 65535, .to = 0, .easing = easing},
    }), 0);
    TEST_ASSERT_EQUAL_UINT16(65535, f.ValueAt(0));
    if (easing == Easing::BackIn) {
      TEST_ASSERT_EQUAL_UINT16(65535, f.ValueAt(25));
    }
    if (easing == Easing::BackOut) {
      TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(75));
    }
    TEST_ASSERT_EQUAL_UINT16(0, f.ValueAt(100));
  }
}

}  // namespace

int RunParameterStateTests() {
  UNITY_BEGIN();

  RUN_TEST(TestLateTargetKeepsOriginalDeadline);
  RUN_TEST(TestSignalAtDeadlineAppliesImmediately);
  RUN_TEST(TestWaitingKeepsLiveSourcePastDeadline);
  RUN_TEST(TestImmediateLiveWaitsForFirstValue);
  RUN_TEST(TestInterruptedLiveBlendTakesSnapshotAtApplyTime);
  RUN_TEST(TestCompletedLiveSourceStaysDynamicDuringFadeOut);
  RUN_TEST(TestReplacingExpiredWaitPreservesLiveSource);
  RUN_TEST(TestHoldCancelsWaitAndFreezesCurrentSource);
  RUN_TEST(TestHoldFreezesLiveBlendWithoutPriorFrame);
  RUN_TEST(TestExplicitStartOverridesLiveBlendSnapshot);
  RUN_TEST(TestResetStopsLiveBlend);
  RUN_TEST(TestResetCancelsWait);
  RUN_TEST(TestSetCancelsWait);

  RUN_TEST(TestDelayedFadeUsesCurrentLiveValue);
  RUN_TEST(TestInterruptedSecondActionWithoutPriorFrame);
  RUN_TEST(TestSkippedFramesAndDelayedSet);
  RUN_TEST(TestDelayedExplicitStartAndHoldCancelFutureActions);
  RUN_TEST(TestInterruptedDelayPreservesLiveSource);
  RUN_TEST(TestLiveBlendResamplesBothSources);
  RUN_TEST(TestLongDescendingFadeAtLargeTimestamp);
  RUN_TEST(TestFadeEndpointsAndOvershoot);

  return UNITY_END();
}

}  // namespace tests
