#include <array>
#include <cstdint>

#include <unity.h>

#include "animation/easing.hpp"
#include "control/bitmask.hpp"
#include "control/engine.hpp"
#include "control/instruction.hpp"
#include "control/live_mapping.hpp"
#include "control/operation.hpp"
#include "control/parameter_descriptor.hpp"
#include "control/profile.hpp"
#include "control/timeline.hpp"
#include "control/update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using control::MakeTimeline;
using control::Operation;

enum class Axis : std::uint16_t {
  None = 0,
  X = 1u << 0,
  Y = 1u << 1,
  All = X | Y,
};

// Field order deliberately differs from bit order.
struct Position {
  std::uint16_t y{900};
  std::uint16_t x{100};
};

struct AxisProfile {
  using Parameter = Axis;
  using State = Position;
  using Entry = control::ParameterDescriptor<Axis, Position>;

  static constexpr std::array kParameters{
    Entry{Axis::X, &Position::x, Operation::All},
    Entry{Axis::Y, &Position::y, Operation::All},
  };
};

static_assert(control::Profile<AxisProfile>);
static_assert((Axis::X | Axis::Y) == Axis::All);
static_assert((Axis::All & Axis::Y) == Axis::Y);
static_assert(control::Contains(Axis::All, Axis::X));
static_assert(!control::Contains(Axis::X, Axis::All));
static_assert(!control::IsValidMask(Axis::None));
static_assert(!control::IsValidMask(static_cast<Axis>(0x101)));
static_assert(control::IndexOf(Axis::Y) == 1);

using Engine = control::Engine<AxisProfile>;
using Update = control::Update<AxisProfile>;

constexpr control::LiveMapping kMapping{.signal_id = 7, .from = 200, .to = 800};

void TestResetIgnoresInactiveInstructions() {
  Update reused{};
  TEST_ASSERT_TRUE(reused.Assign(Axis::X, MakeTimeline({{.to = 42}})));
  reused.Reset();

  Update fresh{};
  TEST_ASSERT_TRUE(reused.mask() == Axis::None);
  TEST_ASSERT_TRUE(reused == fresh);

  TEST_ASSERT_TRUE(reused.Assign(Axis::Y, control::Hold{}));
  TEST_ASSERT_TRUE(reused != fresh);
  TEST_ASSERT_TRUE(fresh.Assign(Axis::Y, control::Hold{}));
  TEST_ASSERT_TRUE(reused == fresh);

  TEST_ASSERT_TRUE(reused.Assign(Axis::Y, MakeTimeline({{.to = 7}})));
  TEST_ASSERT_TRUE(reused != fresh);
  TEST_ASSERT_TRUE(fresh.Assign(Axis::Y, MakeTimeline({{.to = 7}})));
  TEST_ASSERT_TRUE(reused == fresh);
}

void TestProfileDefaultsAndPartialSet() {
  Engine engine;
  const auto initial = engine.StateAt(0);
  TEST_ASSERT_EQUAL_UINT16(100, initial.x);
  TEST_ASSERT_EQUAL_UINT16(900, initial.y);
  TEST_ASSERT_FALSE(engine.IsAnimating(0));

  Update update;
  TEST_ASSERT_TRUE(update.Assign(Axis::Y, MakeTimeline({{.to = 42}})));
  engine.Apply(update, 0);
  const auto state = engine.StateAt(0);
  TEST_ASSERT_EQUAL_UINT16(100, state.x);
  TEST_ASSERT_EQUAL_UINT16(42, state.y);
}

void TestUpdateReplacesOnlySelectedAxis() {
  Engine engine;
  Update update;
  TEST_ASSERT_TRUE(update.mask() == Axis::None);

  const auto fade = MakeTimeline({{.duration = 100, .to = 500}});
  TEST_ASSERT_TRUE(update.Assign(Axis::All, fade));
  TEST_ASSERT_TRUE(update.Assign(Axis::Y, MakeTimeline({{.to = 42}})));
  TEST_ASSERT_TRUE(update.mask() == Axis::All);

  engine.Apply(update, 10);
  const auto halfway = engine.StateAt(60);
  TEST_ASSERT_EQUAL_UINT16(300, halfway.x);
  TEST_ASSERT_EQUAL_UINT16(42, halfway.y);
  TEST_ASSERT_TRUE(engine.IsAnimating(60));
  TEST_ASSERT_EQUAL_UINT16(500, engine.StateAt(110).x);
  TEST_ASSERT_FALSE(engine.IsAnimating(110));
}

void TestHoldFreezesOnlyOneAxis() {
  Engine engine;
  Update update;
  const auto x = MakeTimeline({{.duration = 100, .from = 200, .to = 600}});
  const auto y = MakeTimeline({{.duration = 100, .from = 800, .to = 300}});
  TEST_ASSERT_TRUE(update.Assign(Axis::X, x));
  TEST_ASSERT_TRUE(update.Assign(Axis::Y, y));
  engine.Apply(update, 10);

  Update hold;
  TEST_ASSERT_TRUE(hold.Assign(Axis::X, control::Hold{}));
  engine.Apply(hold, 60);
  TEST_ASSERT_TRUE(engine.IsAnimating(60));

  const auto end = engine.StateAt(110);
  TEST_ASSERT_EQUAL_UINT16(400, end.x);
  TEST_ASSERT_EQUAL_UINT16(300, end.y);
  TEST_ASSERT_FALSE(engine.IsAnimating(110));
}

void TestLiveMappingSurvivesOtherAxisFadeUntilHold() {
  Engine engine;
  Update live;
  TEST_ASSERT_TRUE(live.Assign(Axis::X, control::LiveTransition{kMapping}));
  engine.Apply(live, 0);
  TEST_ASSERT_EQUAL_UINT16(100, engine.StateAt(0).x);

  engine.SetSignal(kMapping.signal_id, 0, 10);
  TEST_ASSERT_EQUAL_UINT16(200, engine.StateAt(10).x);
  Update fade;
  TEST_ASSERT_TRUE(fade.Assign(
    Axis::Y, MakeTimeline({{.duration = 100, .to = 100}})
  ));
  engine.Apply(fade, 10);
  engine.SetSignal(kMapping.signal_id, control::kMaxSignalValue, 60);
  const auto halfway = engine.StateAt(60);
  TEST_ASSERT_EQUAL_UINT16(800, halfway.x);
  TEST_ASSERT_EQUAL_UINT16(500, halfway.y);

  Update hold;
  TEST_ASSERT_TRUE(hold.Assign(Axis::X, control::Hold{}));
  engine.Apply(hold, 60);
  engine.SetSignal(kMapping.signal_id, 0, 70);
  const auto end = engine.StateAt(110);
  TEST_ASSERT_EQUAL_UINT16(800, end.x);
  TEST_ASSERT_EQUAL_UINT16(100, end.y);
}

void TestEnginesKeepSignalsAndStateIndependent() {
  Engine first;
  Engine second;
  Update live;
  TEST_ASSERT_TRUE(live.Assign(Axis::X, control::LiveTransition{kMapping}));

  first.SetSignal(kMapping.signal_id, control::kMaxSignalValue, 0);
  first.Apply(live, 10);
  second.Apply(live, 10);
  TEST_ASSERT_EQUAL_UINT16(800, first.StateAt(10).x);
  TEST_ASSERT_EQUAL_UINT16(100, second.StateAt(10).x);

  second.SetSignal(kMapping.signal_id, 0, 20);
  Update update;
  TEST_ASSERT_TRUE(update.Assign(Axis::Y, MakeTimeline({{.to = 55}})));
  second.Apply(update, 20);
  const auto a = first.StateAt(20);
  const auto b = second.StateAt(20);
  TEST_ASSERT_EQUAL_UINT16(800, a.x);
  TEST_ASSERT_EQUAL_UINT16(900, a.y);
  TEST_ASSERT_EQUAL_UINT16(200, b.x);
  TEST_ASSERT_EQUAL_UINT16(55, b.y);
}

// X accepts transitions but no direct Set. Y accepts only Set.
struct Restricted : AxisProfile {
  static constexpr std::array kParameters{
    Entry{Axis::X, &Position::x, Operation::Fade | Operation::Hold},
    Entry{Axis::Y, &Position::y, Operation::Set},
  };
};

using RestrictedUpdate = control::Update<Restricted>;
constexpr auto kSet = MakeTimeline({{.to = 23}});
constexpr auto kFade = MakeTimeline({{.duration = 100, .to = 500}});

void TestMixedMaskRejectsTheWholeWrite() {
  RestrictedUpdate update;
  TEST_ASSERT_TRUE(update.Assign(Axis::X, control::Hold{}));
  const auto original = update;

  TEST_ASSERT_FALSE(update.Assign(Axis::All, kFade));
  TEST_ASSERT_FALSE(update.Assign(Axis::All, control::Hold{}));
  TEST_ASSERT_FALSE(update.Assign(Axis::All, kSet));
  TEST_ASSERT_FALSE(update.Assign(Axis::None, kSet));
  TEST_ASSERT_FALSE(update.Assign(static_cast<Axis>(0x102), kSet));
  TEST_ASSERT_TRUE(update == original);
}

void TestCombinedOperationsRequireBothCapabilities() {
  const auto mixed = MakeTimeline({{.to = 3}, {.duration = 10, .to = 12}});
  RestrictedUpdate update;
  TEST_ASSERT_FALSE(update.Assign(Axis::X, mixed));
  TEST_ASSERT_FALSE(update.Assign(Axis::Y, mixed));
  TEST_ASSERT_FALSE(update.Assign(Axis::Y, control::Hold{}));
  TEST_ASSERT_FALSE(update.Assign(Axis::X, control::LiveTransition{kMapping}));
  TEST_ASSERT_TRUE(update.mask() == Axis::None);

  Update unrestricted;
  TEST_ASSERT_TRUE(unrestricted.Assign(Axis::All, mixed));
}

void TestZeroDurationRequiresSet() {
  RestrictedUpdate update;
  const auto instant = MakeTimeline({
    {.from = 1, .to = 23, .easing = animation::Easing::QuadIn},
  });
  TEST_ASSERT_FALSE(update.Assign(Axis::X, instant));
  TEST_ASSERT_TRUE(update.Assign(Axis::Y, instant));

  RestrictedUpdate expected;
  TEST_ASSERT_TRUE(expected.Assign(Axis::Y, kSet));
  TEST_ASSERT_TRUE(update == expected);
}

void TestRestrictedEnginePreservesDefaultsAndRunningFade() {
  control::Engine<Restricted> engine;
  TEST_ASSERT_EQUAL_UINT16(100, engine.StateAt(0).x);
  TEST_ASSERT_EQUAL_UINT16(900, engine.StateAt(0).y);

  RestrictedUpdate update;
  TEST_ASSERT_TRUE(update.Assign(Axis::Y, kSet));
  TEST_ASSERT_TRUE(update.Assign(Axis::X, kFade));
  engine.Apply(update, 0);

  RestrictedUpdate next;
  TEST_ASSERT_TRUE(next.Assign(Axis::Y, MakeTimeline({{.to = 42}})));
  TEST_ASSERT_FALSE(next.Assign(Axis::X, kSet));
  TEST_ASSERT_FALSE(next.Assign(Axis::All, kFade));
  engine.Apply(next, 50);
  TEST_ASSERT_EQUAL_UINT16(300, engine.StateAt(50).x);
  TEST_ASSERT_EQUAL_UINT16(500, engine.StateAt(100).x);
  TEST_ASSERT_EQUAL_UINT16(42, engine.StateAt(100).y);
}

struct LiveOnly : AxisProfile {
  static constexpr std::array kParameters{
    Entry{Axis::X, &Position::x, Operation::Live},
    Entry{Axis::Y, &Position::y, Operation::Set},
  };
};

void TestTimedLiveIsIndependentOfFade() {
  control::Update<LiveOnly> update;
  const control::LiveTransition live{.mapping = kMapping, .duration = 100};
  TEST_ASSERT_TRUE(update.Assign(Axis::X, live));
  const auto original = update;
  TEST_ASSERT_FALSE(update.Assign(Axis::All, live));
  TEST_ASSERT_FALSE(update.Assign(Axis::X, kFade));

  auto invalid{live};
  invalid.mapping.input_max = 0;
  TEST_ASSERT_FALSE(update.Assign(Axis::X, invalid));
  invalid = live;
  invalid.mapping.easing = animation::Easing::Count;
  TEST_ASSERT_FALSE(update.Assign(Axis::X, invalid));
  invalid = live;
  invalid.easing = animation::Easing::Count;
  TEST_ASSERT_FALSE(update.Assign(Axis::X, invalid));
  TEST_ASSERT_TRUE(update == original);
}

}  // namespace

int RunProfileEngineTests() {
  UNITY_BEGIN();

  RUN_TEST(TestResetIgnoresInactiveInstructions);
  RUN_TEST(TestProfileDefaultsAndPartialSet);
  RUN_TEST(TestUpdateReplacesOnlySelectedAxis);
  RUN_TEST(TestHoldFreezesOnlyOneAxis);
  RUN_TEST(TestLiveMappingSurvivesOtherAxisFadeUntilHold);
  RUN_TEST(TestEnginesKeepSignalsAndStateIndependent);

  RUN_TEST(TestMixedMaskRejectsTheWholeWrite);
  RUN_TEST(TestCombinedOperationsRequireBothCapabilities);
  RUN_TEST(TestZeroDurationRequiresSet);
  RUN_TEST(TestRestrictedEnginePreservesDefaultsAndRunningFade);
  RUN_TEST(TestTimedLiveIsIndependentOfFade);

  return UNITY_END();
}

}  // namespace tests
