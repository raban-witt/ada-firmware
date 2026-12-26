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
  TEST_ASSERT_TRUE(update.Mask() == Parameter::None);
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
  TEST_ASSERT_TRUE(update.Mask() == Parameter::Rgbw);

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

  RUN_TEST(TestEmptyUpdatePreservesRunningFade);
  RUN_TEST(TestSetReplacesOnlySelectedTransitions);
  RUN_TEST(TestToReplacesExplicitStartDurationAndEasing);
  RUN_TEST(TestFromToReplacesImplicitStartWithExplicitZero);
  RUN_TEST(TestMixedTransitionsShareStartTime);
  RUN_TEST(TestToSamplesRunningFadeAtApplyTime);

  return UNITY_END();
}

}  // namespace tests
