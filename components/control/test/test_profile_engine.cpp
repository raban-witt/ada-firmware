#include <array>
#include <cstdint>

#include <unity.h>

#include "animation/easing.hpp"
#include "control/engine.hpp"
#include "control/live_mapping.hpp"
#include "control/parameter.hpp"
#include "control/parameter_descriptor.hpp"
#include "control/profile.hpp"
#include "control/update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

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
    Entry{Axis::X, &Position::x},
    Entry{Axis::Y, &Position::y},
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

}  // namespace

int RunProfileEngineTests() {
  UNITY_BEGIN();

  RUN_TEST(TestProfileDefaultsAndPartialSet);
  RUN_TEST(TestUpdateReplacesOnlySelectedAxis);
  RUN_TEST(TestHoldFreezesOnlyOneAxis);
  RUN_TEST(TestLiveMappingSurvivesOtherAxisFadeUntilHold);
  RUN_TEST(TestEnginesKeepSignalsAndStateIndependent);

  return UNITY_END();
}

}  // namespace tests
