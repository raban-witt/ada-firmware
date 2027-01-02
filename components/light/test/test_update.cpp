#include <cstdint>
#include <initializer_list>
#include <type_traits>
#include <variant>

#include <unity.h>

#include "control/instruction.hpp"
#include "control/live_mapping.hpp"
#include "control/timeline.hpp"
#include "light/engine.hpp"
#include "light/update.hpp"
#include "light_fixture.hpp"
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
  const auto expected = control::MakeTimeline({{.to = value}});
  TEST_ASSERT_TRUE(
    update.instruction(parameter) == control::Instruction{expected}
  );
}

void TestGetByParameter() {
  Update update;
  AssignChannels(update, Parameter::All, State{1, 2, 3, 4, 5000, 6});

  CheckSet(update, Parameter::Red, 1);
  CheckSet(update, Parameter::Green, 2);
  CheckSet(update, Parameter::Blue, 3);
  CheckSet(update, Parameter::White, 4);
  CheckSet(update, Parameter::Temperature, 5000);
  CheckSet(update, Parameter::Brightness, 6);
}

void TestAssignReplacesOneTimeline() {
  Update update;
  const auto fade = control::MakeTimeline({{
    .duration = kSecond,
    .from = 0,
    .to = 8000,
    .easing = Easing::QuadIn,
  }});
  TEST_ASSERT_TRUE(update.Assign(Parameter::Red, fade));
  TEST_ASSERT_TRUE(update.Assign(Parameter::Brightness, fade));
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Red,
    control::MakeTimeline({{.duration = 0, .from = 15, .to = 42}})
  ));

  const auto immediate = control::MakeTimeline({{.to = 42}});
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
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red,
    State{.red = 4000},
    kSecond,
    Easing::Linear
  );

  const Update update{};
  TEST_ASSERT_TRUE(update.mask() == Parameter::None);
  engine.Apply(update, kStart + kSecond / 2);

  TEST_ASSERT_EQUAL_UINT16(3000, engine.StateAt(kStart + 3 * kSecond / 4).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart + kSecond));
}

void TestSetReplacesOnlySelectedTransitions() {
  Update update;
  AssignChannels(
    update,
    Parameter::Rgb,
    State{.red = 8000, .green = 6000, .blue = 4000},
    kSecond,
    Easing::Linear
  );
  AssignChannels(
    update,
    Parameter::Red | Parameter::White,
    State{.red = 1, .white = 2}
  );
  TEST_ASSERT_TRUE(update.mask() == Parameter::Rgbw);

  Engine engine;
  engine.Apply(update, kStart);
  const State expected{.red = 1, .green = 3000, .blue = 2000, .white = 2};
  TEST_ASSERT_TRUE(engine.StateAt(kStart + kSecond / 2) == expected);
}

void TestToReplacesExplicitStartDurationAndEasing() {
  Update update;
  AssignChannels(
    update,
    Parameter::Red,
    State{.red = 10000},
    2 * kSecond,
    Easing::QuadIn,
    State{.red = 8000}
  );
  AssignChannels(
    update,
    Parameter::Red,
    State{.red = 5000},
    kSecond,
    Easing::Linear
  );

  Engine engine;
  ApplyChannels(engine, 0, Parameter::Red, State{.red = 2000});
  engine.Apply(update, kStart);

  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(kStart).red);
  TEST_ASSERT_EQUAL_UINT16(3500, engine.StateAt(kStart + kSecond / 2).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart + kSecond));
}

void TestFromToReplacesImplicitStartWithExplicitZero() {
  Update update;
  AssignChannels(update, Parameter::Blue, State{}, kSecond, Easing::Linear);
  AssignChannels(
    update,
    Parameter::Blue,
    State{.blue = 8000},
    kSecond,
    Easing::QuadIn,
    State{}
  );

  Engine engine;
  ApplyChannels(engine, 0, Parameter::Blue, State{.blue = 5000});
  engine.Apply(update, kStart);

  TEST_ASSERT_EQUAL_UINT16(0, engine.StateAt(kStart).blue);
  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(kStart + kSecond / 2).blue);
}

void TestMixedTransitionsShareStartTime() {
  Update update;
  AssignChannels(update, Parameter::White, State{.white = 700});
  AssignChannels(
    update,
    Parameter::Red,
    State{.red = 8000},
    kSecond,
    Easing::QuadIn
  );
  AssignChannels(
    update,
    Parameter::Brightness,
    State{.brightness = 12000},
    2 * kSecond,
    Easing::Linear,
    State{.brightness = 4000}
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
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red | Parameter::Temperature,
    State{.red = 8000, .temperature = 7000},
    2 * kSecond,
    Easing::Linear
  );

  Update update;
  AssignChannels(update, Parameter::Red, State{}, kSecond, Easing::Linear);
  const auto go{kStart + kSecond};
  engine.Apply(update, go);

  TEST_ASSERT_EQUAL_UINT16(4000, engine.StateAt(go).red);
  const auto midway{engine.StateAt(go + kSecond / 2)};
  TEST_ASSERT_EQUAL_UINT16(2000, midway.red);
  TEST_ASSERT_EQUAL_UINT16(6000, midway.temperature);
}

void TestInstructionContainsTimeline() {
  Update update;
  AssignChannels(
    update,
    Parameter::Red,
    {.red = 8000},
    kSecond,
    Easing::QuadIn
  );
  const auto expected = control::MakeTimeline({{
    .duration = kSecond, .to = 8000, .easing = Easing::QuadIn
  }});
  TEST_ASSERT_TRUE(
    update.instruction(Parameter::Red) == control::Instruction{expected}
  );
}

void TestInstructionContainsHold() {
  Update update;
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Red | Parameter::Brightness,
    control::Hold{}
  ));
  TEST_ASSERT_TRUE(update.mask() == (Parameter::Red | Parameter::Brightness));
  for (const auto parameter : {Parameter::Red, Parameter::Brightness}) {
    TEST_ASSERT_TRUE(
      std::holds_alternative<control::Hold>(update.instruction(parameter))
    );
  }
}

void TestHoldReplacesTimeline() {
  Update update;
  AssignChannels(
    update,
    Parameter::Rgb,
    {.green = 900},
    kSecond,
    Easing::Linear
  );
  TEST_ASSERT_TRUE(update.Assign(Parameter::Green, control::Hold{}));
  TEST_ASSERT_TRUE(update.mask() == Parameter::Rgb);
  TEST_ASSERT_TRUE(
    std::holds_alternative<control::Hold>(update.instruction(Parameter::Green))
  );
  TEST_ASSERT_TRUE(
    std::holds_alternative<control::Timeline>(update.instruction(Parameter::Red))
  );
}

void TestTimelineReplacesHold() {
  Update update;
  TEST_ASSERT_TRUE(update.Assign(Parameter::All, control::Hold{}));
  AssignChannels(update, Parameter::Blue, {.blue = 42});
  TEST_ASSERT_TRUE(update.mask() == Parameter::All);
  CheckSet(update, Parameter::Blue, 42);
  TEST_ASSERT_TRUE(
    std::holds_alternative<control::Hold>(update.instruction(Parameter::Red))
  );
}

void TestHoldPreservesStaticValue() {
  Engine engine;
  ApplyChannels(engine, 0, Parameter::Brightness, {.brightness = 1234});
  Update update;
  TEST_ASSERT_TRUE(update.Assign(Parameter::Brightness, control::Hold{}));
  engine.Apply(update, kStart);
  TEST_ASSERT_EQUAL_UINT16(1234, engine.StateAt(kStart + kSecond).brightness);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart));
}

void TestHoldFreezesLinearFade() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red,
    {.red = 4000},
    kSecond,
    Easing::Linear,
    State{.red = 8000}
  );
  Update update;
  TEST_ASSERT_TRUE(update.Assign(Parameter::Red, control::Hold{}));
  const auto now{kStart + kSecond / 4};
  engine.Apply(update, now);
  TEST_ASSERT_EQUAL_UINT16(7000, engine.StateAt(now).red);
  TEST_ASSERT_EQUAL_UINT16(7000, engine.StateAt(kStart + 2 * kSecond).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(now));
}

void TestHoldFreezesEasedFade() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::Blue,
    {.blue = 8000},
    kSecond,
    Easing::QuadIn
  );
  Update update;
  TEST_ASSERT_TRUE(update.Assign(Parameter::Blue, control::Hold{}));
  engine.Apply(update, kStart + kSecond / 2);
  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(kStart + kSecond).blue);
}

void TestHoldAfterFadeEndKeepsTarget() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::White,
    {.white = 6000},
    kSecond,
    Easing::Linear
  );
  Update update;
  TEST_ASSERT_TRUE(update.Assign(Parameter::White, control::Hold{}));
  engine.Apply(update, kStart + 2 * kSecond);
  TEST_ASSERT_EQUAL_UINT16(6000, engine.StateAt(kStart + 3 * kSecond).white);
}

void TestHoldPreservesOtherParameters() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::Rgb,
    {.red = 8000, .green = 6000, .blue = 4000},
    kSecond,
    Easing::Linear
  );
  Update update;
  TEST_ASSERT_TRUE(update.Assign(Parameter::Red, control::Hold{}));
  AssignChannels(update, Parameter::Blue, {.blue = 42});
  engine.Apply(update, kStart + kSecond / 2);
  const auto now{kStart + 3 * kSecond / 4};
  TEST_ASSERT_TRUE(engine.IsAnimating(now));
  const State expected{.red = 4000, .green = 4500, .blue = 42};
  TEST_ASSERT_TRUE(engine.StateAt(now) == expected);
}

void TestHoldAllStopsAnimation() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::All,
    State{200, 400, 600, 800, 5000, 1},
    kSecond,
    Easing::Linear
  );
  Update update;
  TEST_ASSERT_TRUE(update.Assign(Parameter::All, control::Hold{}));
  const auto now{kStart + kSecond / 2};
  engine.Apply(update, now);
  const State expected{100, 200, 300, 400, 4000, 32768};
  TEST_ASSERT_TRUE(engine.StateAt(now) == expected);
  TEST_ASSERT_TRUE(engine.StateAt(now + kSecond) == expected);
  TEST_ASSERT_FALSE(engine.IsAnimating(now));
}

void TestToStartsFromHeldValue() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red,
    {.red = 8000},
    kSecond,
    Easing::Linear
  );
  Update hold;
  TEST_ASSERT_TRUE(hold.Assign(Parameter::Red, control::Hold{}));
  engine.Apply(hold, kStart + kSecond / 4);
  const auto next{kStart + 2 * kSecond};
  ApplyChannels(
    engine,
    next,
    Parameter::Red,
    {.red = 6000},
    kSecond,
    Easing::Linear
  );
  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(next).red);
  TEST_ASSERT_EQUAL_UINT16(4000, engine.StateAt(next + kSecond / 2).red);
  TEST_ASSERT_EQUAL_UINT16(6000, engine.StateAt(next + kSecond).red);
}

void TestImmediateLiveNormalizesOnlyTransitionEasing() {
  const control::LiveMapping mapping{
    .signal_id = 7, .from = 8000, .to = 1000, .easing = Easing::QuadIn
  };
  Update update;
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Rgb,
    control::LiveTransition{
      .mapping = mapping,
      .duration = 0,
      .easing = Easing::QuadOut,
    }
  ));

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
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Brightness,
    control::LiveTransition{
      .mapping = mapping,
      .duration = kSecond,
      .easing = Easing::CubicIn,
    }
  ));
  const control::Instruction expected{control::LiveTransition{
    .mapping = mapping, .duration = kSecond, .easing = Easing::CubicIn
  }};
  TEST_ASSERT_TRUE(update.instruction(Parameter::Brightness) == expected);
}

void TestAssignMaskAndPartialReplacement() {
  Update update;
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Rgb,
    control::MakeTimeline({{.from = 5, .to = 42}})
  ));
  CheckSet(update, Parameter::Red, 42);
  CheckSet(update, Parameter::Green, 42);
  TEST_ASSERT_TRUE(update.Assign(Parameter::Rgb, control::Hold{}));
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Red | Parameter::Blue,
    control::LiveTransition{.mapping = {.signal_id = 2, .to = 5000}}
  ));
  AssignChannels(update, Parameter::Blue, {.blue = 100});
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
  RUN_TEST(TestAssignReplacesOneTimeline);
  RUN_TEST(TestEmptyUpdatePreservesRunningFade);
  RUN_TEST(TestSetReplacesOnlySelectedTransitions);
  RUN_TEST(TestToReplacesExplicitStartDurationAndEasing);
  RUN_TEST(TestFromToReplacesImplicitStartWithExplicitZero);
  RUN_TEST(TestMixedTransitionsShareStartTime);
  RUN_TEST(TestToSamplesRunningFadeAtApplyTime);

  RUN_TEST(TestInstructionContainsTimeline);
  RUN_TEST(TestInstructionContainsHold);
  RUN_TEST(TestHoldReplacesTimeline);
  RUN_TEST(TestTimelineReplacesHold);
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
