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
#include "control/update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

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

void TestProfileDefaultsAndPartialSet() {
  Engine engine;
  const auto initial = engine.StateAt(0);
  TEST_ASSERT_EQUAL_UINT16(100, initial.x);
  TEST_ASSERT_EQUAL_UINT16(900, initial.y);
  TEST_ASSERT_FALSE(engine.IsAnimating(0));

  engine.Set(Axis::Y, {.y = 42, .x = 999});
  const auto state = engine.StateAt(0);
  TEST_ASSERT_EQUAL_UINT16(100, state.x);
  TEST_ASSERT_EQUAL_UINT16(42, state.y);
}

void TestUpdateReplacesOnlySelectedAxis() {
  Engine engine;
  Update update;
  TEST_ASSERT_TRUE(update.mask() == Axis::None);

  update.To(
    Axis::X | Axis::Y,
    {.y = 100, .x = 500},
    100,
    animation::Easing::Linear
  );
  update.Set(Axis::Y, {.y = 42});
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
  engine.FromTo(
    Axis::All,
    {.y = 800, .x = 200},
    {.y = 300, .x = 600},
    100,
    animation::Easing::Linear,
    10
  );

  Update hold;
  hold.Hold(Axis::X);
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
  live.Live(Axis::X, kMapping);
  engine.Apply(live, 0);
  TEST_ASSERT_EQUAL_UINT16(100, engine.StateAt(0).x);

  engine.SetSignal(kMapping.signal_id, 0, 10);
  TEST_ASSERT_EQUAL_UINT16(200, engine.StateAt(10).x);
  engine.To(Axis::Y, {.y = 100}, 100, animation::Easing::Linear, 10);
  engine.SetSignal(kMapping.signal_id, control::kMaxSignalValue, 60);
  const auto halfway = engine.StateAt(60);
  TEST_ASSERT_EQUAL_UINT16(800, halfway.x);
  TEST_ASSERT_EQUAL_UINT16(500, halfway.y);

  Update hold;
  hold.Hold(Axis::X);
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
  live.Live(Axis::X, kMapping);

  first.SetSignal(kMapping.signal_id, control::kMaxSignalValue, 0);
  first.Apply(live, 10);
  second.Apply(live, 10);
  TEST_ASSERT_EQUAL_UINT16(800, first.StateAt(10).x);
  TEST_ASSERT_EQUAL_UINT16(100, second.StateAt(10).x);

  second.SetSignal(kMapping.signal_id, 0, 20);
  second.Set(Axis::Y, {.y = 55});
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
constexpr auto kLinear = animation::Easing::Linear;

void TestMixedMaskRejectsTheWholeWrite() {
  RestrictedUpdate update;
  TEST_ASSERT_TRUE(update.Hold(Axis::X));
  const auto original = update;

  // X is checked first and supports the fade, but Y does not.
  TEST_ASSERT_FALSE(update.To(Axis::All, {}, 100, kLinear));
  TEST_ASSERT_FALSE(update.FromTo(Axis::All, {}, {}, 100, kLinear));
  TEST_ASSERT_FALSE(update.Hold(Axis::All));
  TEST_ASSERT_FALSE(update.Set(Axis::All, {}));
  TEST_ASSERT_FALSE(update.Live(Axis::Y, kMapping));
  TEST_ASSERT_FALSE(update.Set(Axis::None, {}));
  TEST_ASSERT_FALSE(update.Set(static_cast<Axis>(0x102), {}));
  TEST_ASSERT_TRUE(update == original);
}

void TestDirectAssignChecksEveryInstruction() {
  RestrictedUpdate update;
  TEST_ASSERT_FALSE(update.Assign(Axis::X, control::Transition{}));
  TEST_ASSERT_FALSE(update.Assign(Axis::Y, control::Transition{.duration = 1}));
  TEST_ASSERT_FALSE(update.Assign(Axis::Y, control::Hold{}));
  TEST_ASSERT_FALSE(
    update.Assign(Axis::X, control::LiveTransition{.mapping = kMapping})
  );
  TEST_ASSERT_TRUE(update.mask() == Axis::None);
}

void TestZeroDurationRequiresSet() {
  RestrictedUpdate update;
  TEST_ASSERT_FALSE(update.To(Axis::X, {}, 0, kLinear));
  TEST_ASSERT_FALSE(update.FromTo(Axis::X, {}, {}, 0, kLinear));
  TEST_ASSERT_TRUE(update.FromTo(Axis::Y, {}, {.y = 23}, 0, kLinear));

  RestrictedUpdate expected;
  TEST_ASSERT_TRUE(expected.Set(Axis::Y, {.y = 23}));
  TEST_ASSERT_TRUE(update == expected);
}

void TestRestrictedEnginePreservesDefaultsAndRunningFade() {
  control::Engine<Restricted> engine;
  TEST_ASSERT_EQUAL_UINT16(100, engine.StateAt(0).x);
  TEST_ASSERT_EQUAL_UINT16(900, engine.StateAt(0).y);
  TEST_ASSERT_TRUE(engine.Set(Axis::Y, {.y = 42}));
  TEST_ASSERT_TRUE(engine.To(Axis::X, {.x = 500}, 100, kLinear, 0));
  TEST_ASSERT_FALSE(engine.Set(Axis::X, {}));
  TEST_ASSERT_FALSE(engine.To(Axis::All, {}, 100, kLinear, 50));
  TEST_ASSERT_FALSE(engine.FromTo(Axis::All, {}, {}, 100, kLinear, 50));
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
  TEST_ASSERT_TRUE(update.Live(Axis::X, kMapping, 100));
  const auto original = update;
  TEST_ASSERT_FALSE(update.Live(Axis::All, kMapping));
  TEST_ASSERT_FALSE(update.To(Axis::X, {}, 100, kLinear));
  TEST_ASSERT_FALSE(update.Live(Axis::X, {.input_max = 0}));
  TEST_ASSERT_FALSE(update.Live(Axis::X, {.easing = animation::Easing::Count}));
  TEST_ASSERT_FALSE(
    update.Live(Axis::X, kMapping, 1, animation::Easing::Count)
  );
  TEST_ASSERT_TRUE(update == original);
}

}  // namespace

int RunProfileEngineTests() {
  UNITY_BEGIN();

  RUN_TEST(TestProfileDefaultsAndPartialSet);
  RUN_TEST(TestUpdateReplacesOnlySelectedAxis);
  RUN_TEST(TestHoldFreezesOnlyOneAxis);
  RUN_TEST(TestLiveMappingSurvivesOtherAxisFadeUntilHold);
  RUN_TEST(TestEnginesKeepSignalsAndStateIndependent);

  RUN_TEST(TestMixedMaskRejectsTheWholeWrite);
  RUN_TEST(TestDirectAssignChecksEveryInstruction);
  RUN_TEST(TestZeroDurationRequiresSet);
  RUN_TEST(TestRestrictedEnginePreservesDefaultsAndRunningFade);
  RUN_TEST(TestTimedLiveIsIndependentOfFade);

  return UNITY_END();
}

}  // namespace tests
