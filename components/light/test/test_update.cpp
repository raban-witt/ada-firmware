#include <type_traits>

#include <unity.h>

#include "light/engine.hpp"
#include "light/update.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using light::Engine;
using light::Parameter;
using light::State;
using light::Update;

static_assert(std::is_trivially_copyable_v<Update>);

constexpr animation::Timestamp kStart{1'000'000};
constexpr animation::Duration kSecond{1'000'000};

void TestGetByParameter() {
  Update update;
  update.Set(Parameter::All, State{1, 2, 3, 4, 5000, 6});

  TEST_ASSERT_EQUAL_UINT16(1, update.transition(Parameter::Red).to);
  TEST_ASSERT_EQUAL_UINT16(2, update.transition(Parameter::Green).to);
  TEST_ASSERT_EQUAL_UINT16(3, update.transition(Parameter::Blue).to);
  TEST_ASSERT_EQUAL_UINT16(4, update.transition(Parameter::White).to);
  TEST_ASSERT_EQUAL_UINT16(5000, update.transition(Parameter::Temperature).to);
  TEST_ASSERT_EQUAL_UINT16(6, update.transition(Parameter::Brightness).to);
}

void TestAssignReplacesOneTransition() {
  Update update;
  const light::Transition fade{
    .duration = kSecond,
    .from = 0,
    .to = 8000,
    .easing = Easing::QuadIn,
  };
  update.Assign(Parameter::Red, fade);
  update.Assign(Parameter::Brightness, fade);
  update.Assign(Parameter::Red, {.duration = 0, .from = 15, .to = 42});

  const light::Transition immediate{.to = 42};
  TEST_ASSERT_TRUE(update.mask() == (Parameter::Red | Parameter::Brightness));
  TEST_ASSERT_TRUE(update.transition(Parameter::Red) == immediate);
  TEST_ASSERT_TRUE(update.transition(Parameter::Brightness) == fade);
  Engine engine;
  engine.Apply(update, kStart);
  const auto state{engine.StateAt(kStart + kSecond / 2)};
  TEST_ASSERT_EQUAL_UINT16(42, state.red);
  TEST_ASSERT_EQUAL_UINT16(2000, state.brightness);
}

void TestEmptyUpdatePreservesRunningFade() {
  Engine engine;
  engine.To(
    Parameter::Red,
    State{.red = 4000},
    kSecond,
    Easing::Linear,
    kStart
  );

  const Update update{};
  TEST_ASSERT_TRUE(update.mask() == Parameter::None);
  engine.Apply(update, kStart + kSecond / 2);

  TEST_ASSERT_EQUAL_UINT16(3000, engine.StateAt(kStart + 3 * kSecond / 4).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart + kSecond));
}

void TestSetReplacesOnlySelectedTransitions() {
  Update update;
  update.To(
    Parameter::Rgb,
    State{.red = 8000, .green = 6000, .blue = 4000},
    kSecond,
    Easing::Linear
  );
  update.Set(Parameter::Red | Parameter::White, State{.red = 1, .white = 2});
  TEST_ASSERT_TRUE(update.mask() == Parameter::Rgbw);

  Engine engine;
  engine.Apply(update, kStart);
  const State expected{.red = 1, .green = 3000, .blue = 2000, .white = 2};
  TEST_ASSERT_TRUE(engine.StateAt(kStart + kSecond / 2) == expected);
}

void TestToReplacesExplicitStartDurationAndEasing() {
  Update update;
  update.FromTo(
    Parameter::Red,
    State{.red = 8000},
    State{.red = 10000},
    2 * kSecond,
    Easing::QuadIn
  );
  update.To(Parameter::Red, State{.red = 5000}, kSecond, Easing::Linear);

  Engine engine;
  engine.Set(Parameter::Red, State{.red = 2000});
  engine.Apply(update, kStart);

  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(kStart).red);
  TEST_ASSERT_EQUAL_UINT16(3500, engine.StateAt(kStart + kSecond / 2).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart + kSecond));
}

void TestFromToReplacesImplicitStartWithExplicitZero() {
  Update update;
  update.To(Parameter::Blue, State{}, kSecond, Easing::Linear);
  update.FromTo(
    Parameter::Blue,
    State{},
    State{.blue = 8000},
    kSecond,
    Easing::QuadIn
  );

  Engine engine;
  engine.Set(Parameter::Blue, State{.blue = 5000});
  engine.Apply(update, kStart);

  TEST_ASSERT_EQUAL_UINT16(0, engine.StateAt(kStart).blue);
  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(kStart + kSecond / 2).blue);
}

void TestMixedTransitionsShareStartTime() {
  Update update;
  update.Set(Parameter::White, State{.white = 700});
  update.To(Parameter::Red, State{.red = 8000}, kSecond, Easing::QuadIn);
  update.FromTo(
    Parameter::Brightness,
    State{.brightness = 4000},
    State{.brightness = 12000},
    2 * kSecond,
    Easing::Linear
  );

  Engine engine;
  engine.Apply(update, kStart);

  const State start{.white = 700, .brightness = 4000};
  const State half{.red = 2000, .white = 700, .brightness = 6000};
  const State end{.red = 8000, .white = 700, .brightness = 12000};
  TEST_ASSERT_TRUE(engine.StateAt(kStart) == start);
  TEST_ASSERT_TRUE(engine.StateAt(kStart + kSecond / 2) == half);
  TEST_ASSERT_TRUE(engine.IsAnimating(kStart + kSecond));
  TEST_ASSERT_TRUE(engine.StateAt(kStart + 2 * kSecond) == end);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart + 2 * kSecond));
}

void TestToSamplesRunningFadeAtApplyTime() {
  Engine engine;
  engine.To(
    Parameter::Red | Parameter::Temperature,
    State{.red = 8000, .temperature = 7000},
    2 * kSecond,
    Easing::Linear,
    kStart
  );

  Update update;
  update.To(Parameter::Red, State{}, kSecond, Easing::Linear);
  const auto go{kStart + kSecond};
  engine.Apply(update, go);

  TEST_ASSERT_EQUAL_UINT16(4000, engine.StateAt(go).red);
  const auto midway{engine.StateAt(go + kSecond / 2)};
  TEST_ASSERT_EQUAL_UINT16(2000, midway.red);
  TEST_ASSERT_EQUAL_UINT16(6000, midway.temperature);
}

}  // namespace

int RunUpdateTests() {
  UNITY_BEGIN();

  RUN_TEST(TestGetByParameter);
  RUN_TEST(TestAssignReplacesOneTransition);
  RUN_TEST(TestEmptyUpdatePreservesRunningFade);
  RUN_TEST(TestSetReplacesOnlySelectedTransitions);
  RUN_TEST(TestToReplacesExplicitStartDurationAndEasing);
  RUN_TEST(TestFromToReplacesImplicitStartWithExplicitZero);
  RUN_TEST(TestMixedTransitionsShareStartTime);
  RUN_TEST(TestToSamplesRunningFadeAtApplyTime);

  return UNITY_END();
}

}  // namespace tests
