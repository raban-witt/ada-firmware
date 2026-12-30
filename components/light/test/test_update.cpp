#include <cstdint>
#include <initializer_list>
#include <type_traits>
#include <variant>

#include <unity.h>

#include "control/instruction.hpp"
#include "control/live_mapping.hpp"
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

void CheckSet(const Update& update, Parameter parameter, std::uint16_t value) {
  TEST_ASSERT_TRUE(light::Contains(update.mask(), parameter));
  const control::Transition expected{.to = value};
  TEST_ASSERT_TRUE(
    update.instruction(parameter) == control::Instruction{expected}
  );
}

void TestGetByParameter() {
  Update update;
  update.Set(Parameter::All, State{1, 2, 3, 4, 5000, 6});

  CheckSet(update, Parameter::Red, 1);
  CheckSet(update, Parameter::Green, 2);
  CheckSet(update, Parameter::Blue, 3);
  CheckSet(update, Parameter::White, 4);
  CheckSet(update, Parameter::Temperature, 5000);
  CheckSet(update, Parameter::Brightness, 6);
}

void TestAssignReplacesOneTransition() {
  Update update;
  const control::Transition fade{
    .duration = kSecond,
    .from = 0,
    .to = 8000,
    .easing = Easing::QuadIn,
  };
  update.Assign(Parameter::Red, fade);
  update.Assign(Parameter::Brightness, fade);
  update.Assign(
    Parameter::Red, control::Transition{.duration = 0, .from = 15, .to = 42}
  );

  const control::Transition immediate{.to = 42};
  TEST_ASSERT_TRUE(update.mask() == (Parameter::Red | Parameter::Brightness));
  TEST_ASSERT_TRUE(
    update.instruction(Parameter::Red) == control::Instruction{immediate}
  );
  TEST_ASSERT_TRUE(
    update.instruction(Parameter::Brightness) == control::Instruction{fade}
  );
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

void TestInstructionContainsTransition() {
  Update update;
  update.To(Parameter::Red, {.red = 8000}, kSecond, Easing::QuadIn);
  const control::Transition expected{
    .duration = kSecond, .to = 8000, .easing = Easing::QuadIn
  };
  TEST_ASSERT_TRUE(
    update.instruction(Parameter::Red) == control::Instruction{expected}
  );
}

void TestInstructionContainsHold() {
  Update update;
  update.Hold(Parameter::Red | Parameter::Brightness);
  TEST_ASSERT_TRUE(update.mask() == (Parameter::Red | Parameter::Brightness));
  for (const auto parameter : {Parameter::Red, Parameter::Brightness}) {
    TEST_ASSERT_TRUE(
    std::holds_alternative<control::Hold>(update.instruction(parameter))
  );
  }
}

void TestHoldReplacesTransition() {
  Update update;
  update.To(Parameter::Rgb, {.green = 900}, kSecond, Easing::Linear);
  update.Hold(Parameter::Green);
  TEST_ASSERT_TRUE(update.mask() == Parameter::Rgb);
  TEST_ASSERT_TRUE(
    std::holds_alternative<control::Hold>(update.instruction(Parameter::Green))
  );
  TEST_ASSERT_TRUE(
    std::holds_alternative<control::Transition>(update.instruction(Parameter::Red))
  );
}

void TestTransitionReplacesHold() {
  Update update;
  update.Hold(Parameter::All);
  update.Set(Parameter::Blue, {.blue = 42});
  TEST_ASSERT_TRUE(update.mask() == Parameter::All);
  CheckSet(update, Parameter::Blue, 42);
  TEST_ASSERT_TRUE(
    std::holds_alternative<control::Hold>(update.instruction(Parameter::Red))
  );
}

void TestHoldPreservesStaticValue() {
  Engine engine;
  engine.Set(Parameter::Brightness, {.brightness = 1234});
  Update update;
  update.Hold(Parameter::Brightness);
  engine.Apply(update, kStart);
  TEST_ASSERT_EQUAL_UINT16(1234, engine.StateAt(kStart + kSecond).brightness);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart));
}

void TestHoldFreezesLinearFade() {
  Engine engine;
  engine.FromTo(Parameter::Red, {.red = 8000}, {.red = 4000},
                kSecond, Easing::Linear, kStart);
  Update update;
  update.Hold(Parameter::Red);
  const auto now{kStart + kSecond / 4};
  engine.Apply(update, now);
  TEST_ASSERT_EQUAL_UINT16(7000, engine.StateAt(now).red);
  TEST_ASSERT_EQUAL_UINT16(7000, engine.StateAt(kStart + 2 * kSecond).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(now));
}

void TestHoldFreezesEasedFade() {
  Engine engine;
  engine.To(Parameter::Blue, {.blue = 8000}, kSecond, Easing::QuadIn, kStart);
  Update update;
  update.Hold(Parameter::Blue);
  engine.Apply(update, kStart + kSecond / 2);
  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(kStart + kSecond).blue);
}

void TestHoldAfterFadeEndKeepsTarget() {
  Engine engine;
  engine.To(Parameter::White, {.white = 6000}, kSecond, Easing::Linear, kStart);
  Update update;
  update.Hold(Parameter::White);
  engine.Apply(update, kStart + 2 * kSecond);
  TEST_ASSERT_EQUAL_UINT16(6000, engine.StateAt(kStart + 3 * kSecond).white);
}

void TestHoldPreservesOtherParameters() {
  Engine engine;
  engine.To(Parameter::Rgb, {.red = 8000, .green = 6000, .blue = 4000},
            kSecond, Easing::Linear, kStart);
  Update update;
  update.Hold(Parameter::Red);
  update.Set(Parameter::Blue, {.blue = 42});
  engine.Apply(update, kStart + kSecond / 2);
  const auto now{kStart + 3 * kSecond / 4};
  TEST_ASSERT_TRUE(engine.IsAnimating(now));
  const State expected{.red = 4000, .green = 4500, .blue = 42};
  TEST_ASSERT_TRUE(engine.StateAt(now) == expected);
}

void TestHoldAllStopsAnimation() {
  Engine engine;
  engine.To(Parameter::All, State{200, 400, 600, 800, 5000, 1},
            kSecond, Easing::Linear, kStart);
  Update update;
  update.Hold(Parameter::All);
  const auto now{kStart + kSecond / 2};
  engine.Apply(update, now);
  const State expected{100, 200, 300, 400, 4000, 32768};
  TEST_ASSERT_TRUE(engine.StateAt(now) == expected);
  TEST_ASSERT_TRUE(engine.StateAt(now + kSecond) == expected);
  TEST_ASSERT_FALSE(engine.IsAnimating(now));
}

void TestToStartsFromHeldValue() {
  Engine engine;
  engine.To(Parameter::Red, {.red = 8000}, kSecond, Easing::Linear, kStart);
  Update hold;
  hold.Hold(Parameter::Red);
  engine.Apply(hold, kStart + kSecond / 4);
  const auto next{kStart + 2 * kSecond};
  engine.To(Parameter::Red, {.red = 6000}, kSecond, Easing::Linear, next);
  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(next).red);
  TEST_ASSERT_EQUAL_UINT16(4000, engine.StateAt(next + kSecond / 2).red);
  TEST_ASSERT_EQUAL_UINT16(6000, engine.StateAt(next + kSecond).red);
}

void TestImmediateLiveNormalizesOnlyTransitionEasing() {
  const control::LiveMapping mapping{
    .signal_id = 7, .from = 8000, .to = 1000, .easing = Easing::QuadIn
  };
  Update update;
  update.Live(Parameter::Rgb, mapping, 0, Easing::QuadOut);

  const control::Instruction expected{control::LiveTransition{.mapping = mapping}};
  TEST_ASSERT_TRUE(update.mask() == Parameter::Rgb);
  for (const auto p : {Parameter::Red, Parameter::Green, Parameter::Blue}) {
    TEST_ASSERT_TRUE(update.instruction(p) == expected);
  }
}

void TestLiveRetainsDurationAndIndependentEasings() {
  const control::LiveMapping mapping{
    .signal_id = 2, .to = 5000, .easing = Easing::QuadIn
  };
  Update update;
  update.Live(Parameter::Brightness, mapping, kSecond, Easing::CubicIn);
  const control::Instruction expected{control::LiveTransition{
    .mapping = mapping, .duration = kSecond, .easing = Easing::CubicIn
  }};
  TEST_ASSERT_TRUE(update.instruction(Parameter::Brightness) == expected);
}

void TestAssignMaskAndPartialReplacement() {
  Update update;
  update.Assign(Parameter::Rgb, control::Transition{.from = 5, .to = 42});
  CheckSet(update, Parameter::Red, 42);
  CheckSet(update, Parameter::Green, 42);
  update.Hold(Parameter::Rgb);
  update.Live(Parameter::Red | Parameter::Blue, {.signal_id = 2, .to = 5000});
  update.Set(Parameter::Blue, {.blue = 100});
  TEST_ASSERT_TRUE(update.mask() == Parameter::Rgb);
  TEST_ASSERT_TRUE(std::holds_alternative<control::LiveTransition>(
    update.instruction(Parameter::Red)
  ));
  TEST_ASSERT_TRUE(std::holds_alternative<control::Hold>(
    update.instruction(Parameter::Green)
  ));
  CheckSet(update, Parameter::Blue, 100);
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

  RUN_TEST(TestInstructionContainsTransition);
  RUN_TEST(TestInstructionContainsHold);
  RUN_TEST(TestHoldReplacesTransition);
  RUN_TEST(TestTransitionReplacesHold);
  RUN_TEST(TestHoldPreservesStaticValue);
  RUN_TEST(TestHoldFreezesLinearFade);
  RUN_TEST(TestHoldFreezesEasedFade);
  RUN_TEST(TestHoldAfterFadeEndKeepsTarget);
  RUN_TEST(TestHoldPreservesOtherParameters);
  RUN_TEST(TestHoldAllStopsAnimation);
  RUN_TEST(TestToStartsFromHeldValue);

  RUN_TEST(TestImmediateLiveNormalizesOnlyTransitionEasing);
  RUN_TEST(TestLiveRetainsDurationAndIndependentEasings);
  RUN_TEST(TestAssignMaskAndPartialReplacement);

  return UNITY_END();
}

}  // namespace tests
