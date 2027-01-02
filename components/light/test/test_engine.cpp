#include <unity.h>

#include "animation/easing.hpp"
#include "animation/timing.hpp"
#include "control/instruction.hpp"
#include "light/engine.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"
#include "light/update.hpp"
#include "light_fixture.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using light::Engine;
using light::Parameter;
using light::State;

constexpr animation::Timestamp kStart{1'000'000};
constexpr animation::Duration kSecond{1'000'000};

constexpr State kFrom{
  .red = 10000,
  .green = 20000,
  .blue = 30000,
  .white = 40000,
  .temperature = 3000,
  .brightness = 50000,
};

constexpr State kTo{
  .red = 50000,
  .green = 40000,
  .blue = 10000,
  .white = 0,
  .temperature = 6000,
  .brightness = 10000,
};

void TestInitialState() {
  Engine engine;
  const auto state{engine.StateAt(0)};

  TEST_ASSERT_EQUAL_UINT16(0, state.red);
  TEST_ASSERT_EQUAL_UINT16(0, state.green);
  TEST_ASSERT_EQUAL_UINT16(0, state.blue);
  TEST_ASSERT_EQUAL_UINT16(0, state.white);
  TEST_ASSERT_EQUAL_UINT16(3000, state.temperature);
  TEST_ASSERT_EQUAL_UINT16(65535, state.brightness);
  TEST_ASSERT_FALSE(engine.IsAnimating(0));
}

void TestSetAllStopsFades() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::All,
    kTo,
    kSecond,
    Easing::Linear,
    kFrom
  );

  TEST_ASSERT_TRUE(engine.IsAnimating(kStart));

  ApplyChannels(engine, kStart, Parameter::All, kFrom);

  TEST_ASSERT_FALSE(engine.IsAnimating(kStart));
  TEST_ASSERT_TRUE(engine.StateAt(kStart) == kFrom);
  TEST_ASSERT_TRUE(engine.StateAt(kStart + kSecond) == kFrom);
}

void TestSetAllValidMasks() {
  Engine engine;

  for (int bits{1}; bits <= 0x3F; ++bits) {
    ApplyChannels(engine, kStart, Parameter::All, kFrom);
    ApplyChannels(engine, kStart, static_cast<Parameter>(bits), kTo);

    const auto state{engine.StateAt(kStart)};

    TEST_ASSERT_EQUAL_UINT16((bits & 0x01) ? kTo.red : kFrom.red, state.red);

    TEST_ASSERT_EQUAL_UINT16(
      (bits & 0x02) ? kTo.green : kFrom.green,
      state.green
    );

    TEST_ASSERT_EQUAL_UINT16((bits & 0x04) ? kTo.blue : kFrom.blue, state.blue);

    TEST_ASSERT_EQUAL_UINT16(
      (bits & 0x08) ? kTo.white : kFrom.white,
      state.white
    );

    TEST_ASSERT_EQUAL_UINT16(
      (bits & 0x10) ? kTo.temperature : kFrom.temperature,
      state.temperature
    );

    TEST_ASSERT_EQUAL_UINT16(
      (bits & 0x20) ? kTo.brightness : kFrom.brightness,
      state.brightness
    );
  }
}

void TestToAllParameters() {
  Engine engine;
  ApplyChannels(engine, kStart, Parameter::All, kFrom);
  ApplyChannels(engine, kStart, Parameter::All, kTo, kSecond, Easing::QuadIn);

  constexpr State midpoint{
    .red = 20000,
    .green = 25000,
    .blue = 25000,
    .white = 30000,
    .temperature = 3750,
    .brightness = 40000,
  };

  const auto end{kStart + kSecond};

  TEST_ASSERT_TRUE(engine.StateAt(kStart) == kFrom);
  TEST_ASSERT_TRUE(engine.StateAt(kStart + kSecond / 2) == midpoint);
  TEST_ASSERT_TRUE(engine.IsAnimating(end - 1));
  TEST_ASSERT_FALSE(engine.IsAnimating(end));
  TEST_ASSERT_TRUE(engine.StateAt(end) == kTo);
}

void TestFromToPreservesUnmaskedParameters() {
  Engine engine;
  ApplyChannels(engine, 0, Parameter::All, kTo);
  ApplyChannels(
    engine,
    kStart,
    Parameter::Rgb,
    kTo,
    kSecond,
    Easing::Linear,
    kFrom
  );

  auto expected{kTo};
  expected.red = kFrom.red;
  expected.green = kFrom.green;
  expected.blue = kFrom.blue;

  TEST_ASSERT_TRUE(engine.StateAt(kStart) == expected);

  expected.red = 30000;
  expected.green = 30000;
  expected.blue = 20000;

  TEST_ASSERT_TRUE(engine.StateAt(kStart + kSecond / 2) == expected);
  TEST_ASSERT_TRUE(engine.StateAt(kStart + kSecond) == kTo);
}

void TestIndependentFades() {
  Engine engine;
  ApplyChannels(engine, kStart, Parameter::All, kFrom);
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red,
    kTo,
    2 * kSecond,
    Easing::Linear
  );
  ApplyChannels(engine, kStart, Parameter::Green, kTo, kSecond, Easing::QuadIn);

  const auto midpoint{engine.StateAt(kStart + kSecond / 2)};

  TEST_ASSERT_EQUAL_UINT16(20000, midpoint.red);
  TEST_ASSERT_EQUAL_UINT16(25000, midpoint.green);

  const auto first_end{engine.StateAt(kStart + kSecond)};

  TEST_ASSERT_EQUAL_UINT16(30000, first_end.red);
  TEST_ASSERT_EQUAL_UINT16(40000, first_end.green);
  TEST_ASSERT_TRUE(engine.IsAnimating(kStart + kSecond));

  const auto end{kStart + 2 * kSecond};

  TEST_ASSERT_EQUAL_UINT16(50000, engine.StateAt(end).red);
  TEST_ASSERT_EQUAL_UINT16(40000, engine.StateAt(end).green);
  TEST_ASSERT_FALSE(engine.IsAnimating(end));
}

void TestPartialSetInterruptsFade() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::Rgb,
    kTo,
    kSecond,
    Easing::Linear,
    kFrom
  );

  const auto now{kStart + kSecond / 2};

  TEST_ASSERT_EQUAL_UINT16(30000, engine.StateAt(now).red);

  ApplyChannels(engine, now, Parameter::Red, State{.red = 1234});

  TEST_ASSERT_EQUAL_UINT16(1234, engine.StateAt(now).red);
  TEST_ASSERT_TRUE(engine.IsAnimating(now));

  const auto end{engine.StateAt(kStart + kSecond)};

  TEST_ASSERT_EQUAL_UINT16(1234, end.red);
  TEST_ASSERT_EQUAL_UINT16(kTo.green, end.green);
  TEST_ASSERT_EQUAL_UINT16(kTo.blue, end.blue);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart + kSecond));
}

void TestToContinuesFromCurrentValue() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red,
    kTo,
    kSecond,
    Easing::QuadIn,
    kFrom
  );

  const auto now{kStart + kSecond / 2};

  ApplyChannels(engine, now, Parameter::Red, kFrom, kSecond, Easing::Linear);

  TEST_ASSERT_EQUAL_UINT16(20000, engine.StateAt(now).red);
  TEST_ASSERT_EQUAL_UINT16(15000, engine.StateAt(now + kSecond / 2).red);
  TEST_ASSERT_EQUAL_UINT16(10000, engine.StateAt(now + kSecond).red);
}

void TestFromToReplacesCurrentValue() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red,
    kTo,
    kSecond,
    Easing::QuadIn,
    kFrom
  );

  const auto now{kStart + kSecond / 2};

  TEST_ASSERT_EQUAL_UINT16(20000, engine.StateAt(now).red);

  ApplyChannels(
    engine,
    now,
    Parameter::Red,
    kFrom,
    kSecond,
    Easing::Linear,
    kTo
  );

  TEST_ASSERT_EQUAL_UINT16(50000, engine.StateAt(now).red);
  TEST_ASSERT_EQUAL_UINT16(30000, engine.StateAt(now + kSecond / 2).red);
  TEST_ASSERT_EQUAL_UINT16(10000, engine.StateAt(now + kSecond).red);
}

void TestZeroDurationTo() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red,
    kTo,
    kSecond,
    Easing::Linear,
    kFrom
  );

  const auto now{kStart + kSecond / 2};

  ApplyChannels(engine, now, Parameter::Red, kFrom, 0, Easing::QuadIn);

  TEST_ASSERT_EQUAL_UINT16(kFrom.red, engine.StateAt(now).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(now));
}

void TestZeroDurationFromTo() {
  Engine engine;
  ApplyChannels(
    engine,
    kStart,
    Parameter::All,
    kTo,
    0,
    Easing::ElasticOut,
    kFrom
  );

  TEST_ASSERT_TRUE(engine.StateAt(kStart) == kTo);
  TEST_ASSERT_FALSE(engine.IsAnimating(kStart));
}

void TestStaggeredTemperatureAndBrightness() {
  Engine engine;
  ApplyChannels(engine, kStart, Parameter::All, kFrom);

  ApplyChannels(
    engine,
    kStart,
    Parameter::Temperature,
    kTo,
    2 * kSecond,
    Easing::Linear
  );

  const auto now{kStart + kSecond};

  ApplyChannels(
    engine,
    now,
    Parameter::Brightness,
    kTo,
    2 * kSecond,
    Easing::Linear
  );

  auto expected{kFrom};
  expected.temperature = 6000;
  expected.brightness = 30000;

  TEST_ASSERT_TRUE(engine.StateAt(now + kSecond) == expected);
  TEST_ASSERT_TRUE(engine.IsAnimating(now + kSecond));

  expected.brightness = 10000;

  TEST_ASSERT_TRUE(engine.StateAt(now + 2 * kSecond) == expected);
  TEST_ASSERT_FALSE(engine.IsAnimating(now + 2 * kSecond));
}

void TestSameTimestampCommands() {
  Engine engine;
  ApplyChannels(engine, kStart, Parameter::All, kFrom);
  ApplyChannels(engine, kStart, Parameter::Rgb, kTo, kSecond, Easing::Linear);
  ApplyChannels(
    engine,
    kStart,
    Parameter::Red,
    State{},
    kSecond,
    Easing::Linear
  );

  const auto midpoint{engine.StateAt(kStart + kSecond / 2)};

  TEST_ASSERT_EQUAL_UINT16(5000, midpoint.red);
  TEST_ASSERT_EQUAL_UINT16(30000, midpoint.green);
  TEST_ASSERT_EQUAL_UINT16(20000, midpoint.blue);
}

void TestFrameTimerTracksAnyRunningTransition() {
  Engine engine;
  TEST_ASSERT_FALSE(engine.IsAnimating(0));
  ApplyChannels(engine, 0, Parameter::All, kTo, 100, Easing::Linear);
  TEST_ASSERT_TRUE(engine.IsAnimating(0));
  TEST_ASSERT_TRUE(engine.IsAnimating(99));
  ApplyChannels(engine, 99, Parameter::Red, {}, 100, Easing::Linear);
  TEST_ASSERT_TRUE(engine.IsAnimating(100));
  TEST_ASSERT_FALSE(engine.IsAnimating(199));
}

void TestFirstSignalActivatesAllWaitingParameters() {
  Engine engine;
  light::Update update;
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::All,
    control::LiveTransition{
      .mapping = {.signal_id = 0, .input_max = 100, .to = 8000},
      .duration = 200,
    }
  ));
  engine.Apply(update, 100);
  TEST_ASSERT_FALSE(engine.IsAnimating(100));
  engine.SetSignal(1, 100, 125);
  TEST_ASSERT_FALSE(engine.IsAnimating(125));
  engine.SetSignal(0, 0, 200);
  TEST_ASSERT_TRUE(engine.IsAnimating(200));
  engine.SetSignal(0, 100, 250);
  TEST_ASSERT_EQUAL_UINT16(4000, engine.StateAt(250).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(300));
  const State expected{8000, 8000, 8000, 8000, 8000, 8000};
  TEST_ASSERT_TRUE(engine.StateAt(300) == expected);
  engine.SetSignal(0, 50, 350);
  TEST_ASSERT_EQUAL_UINT16(4000, engine.StateAt(350).brightness);
  TEST_ASSERT_FALSE(engine.IsAnimating(350));
}

void TestColorCuePreservesLiveBrightnessUntilHold() {
  Engine engine;
  engine.SetSignal(7, 25, 0);
  light::Update live;
  TEST_ASSERT_TRUE(live.Assign(
    Parameter::Brightness,
    control::LiveTransition{
      .mapping = {.signal_id = 7, .input_max = 100, .to = 8000},
    }
  ));
  engine.Apply(live, 10);
  TEST_ASSERT_EQUAL_UINT16(2000, engine.StateAt(10).brightness);
  TEST_ASSERT_FALSE(engine.IsAnimating(10));

  ApplyChannels(engine, 20, Parameter::Red, {.red = 8000}, 100, Easing::Linear);
  engine.SetSignal(7, 75, 70);
  TEST_ASSERT_EQUAL_UINT16(6000, engine.StateAt(70).brightness);
  TEST_ASSERT_EQUAL_UINT16(4000, engine.StateAt(70).red);

  light::Update hold;
  TEST_ASSERT_TRUE(hold.Assign(Parameter::Brightness, control::Hold{}));
  engine.Apply(hold, 70);
  engine.SetSignal(7, 0, 80);
  TEST_ASSERT_TRUE(engine.IsAnimating(80));
  TEST_ASSERT_EQUAL_UINT16(6000, engine.StateAt(120).brightness);
  TEST_ASSERT_EQUAL_UINT16(8000, engine.StateAt(120).red);
  TEST_ASSERT_FALSE(engine.IsAnimating(120));
}

void TestMixedUpdateUsesIndependentMappingsForOneSignal() {
  Engine engine;
  light::Update update;
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Red,
    control::LiveTransition{
      .mapping = {.signal_id = 3, .input_max = 100, .to = 8000},
    }
  ));
  TEST_ASSERT_TRUE(update.Assign(
    Parameter::Blue,
    control::LiveTransition{
      .mapping = {
        .signal_id = 3, .input_max = 100, .from = 8000, .to = 0,
        .easing = Easing::QuadIn,
      },
    }
  ));
  AssignChannels(update, Parameter::Green, {.green = 42});
  engine.Apply(update, 0);
  engine.SetSignal(3, 50, 1);
  const auto state{engine.StateAt(1)};
  TEST_ASSERT_EQUAL_UINT16(4000, state.red);
  TEST_ASSERT_EQUAL_UINT16(6000, state.blue);
  TEST_ASSERT_EQUAL_UINT16(42, state.green);
  TEST_ASSERT_FALSE(engine.IsAnimating(1));
}

}  // namespace

int RunEngineTests() {
  UNITY_BEGIN();

  RUN_TEST(TestInitialState);
  RUN_TEST(TestSetAllStopsFades);
  RUN_TEST(TestSetAllValidMasks);
  RUN_TEST(TestToAllParameters);
  RUN_TEST(TestFromToPreservesUnmaskedParameters);
  RUN_TEST(TestIndependentFades);
  RUN_TEST(TestPartialSetInterruptsFade);
  RUN_TEST(TestToContinuesFromCurrentValue);
  RUN_TEST(TestFromToReplacesCurrentValue);
  RUN_TEST(TestZeroDurationTo);
  RUN_TEST(TestZeroDurationFromTo);
  RUN_TEST(TestStaggeredTemperatureAndBrightness);
  RUN_TEST(TestSameTimestampCommands);

  RUN_TEST(TestFrameTimerTracksAnyRunningTransition);
  RUN_TEST(TestFirstSignalActivatesAllWaitingParameters);
  RUN_TEST(TestColorCuePreservesLiveBrightnessUntilHold);
  RUN_TEST(TestMixedUpdateUsesIndependentMappingsForOneSignal);

  return UNITY_END();
}

}  // namespace tests
