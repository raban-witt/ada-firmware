#include <unity.h>

#include "athom/output.hpp"
#include "control/timeline.hpp"
#include "test_updates.hpp"
#include "light/engine.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using updates::kFade;
using updates::kOff;
using updates::kShorten;
void StartFade(light::Engine& engine) {
  engine.Apply(kFade, 0);
}

void TestRedFadeWithoutFollowUp() {
  light::Engine engine{};
  light::Update initial;
  TEST_ASSERT_TRUE(initial.Assign(
    light::Parameter::Green | light::Parameter::White,
    control::MakeTimeline({{.to = 65535}})
  ));
  engine.Apply(initial, 0);
  StartFade(engine);
  const auto start{athom::ReferenceProfile::Apply(engine.StateAt(0))};
  TEST_ASSERT_EQUAL_UINT32(32, start[0]);
  auto previous{start[0]};
  for (int us{}; us <= 500'000; us += 2000) {
    const auto duties{athom::ReferenceProfile::Apply(engine.StateAt(us))};
    TEST_ASSERT_TRUE(duties[0] <= previous);
    TEST_ASSERT_EQUAL_UINT32(0, duties[1] + duties[2] + duties[3] + duties[4]);
    previous = duties[0];
  }
  TEST_ASSERT_EQUAL_UINT32(0, previous);
  TEST_ASSERT_FALSE(engine.IsAnimating(500'000));
  TEST_ASSERT_TRUE(engine.StateAt(1'000'000) == light::State{});
}

void TestSetInterruptsFade() {
  light::Engine engine{};
  StartFade(engine);
  TEST_ASSERT_TRUE(engine.StateAt(150'000).red > 0);
  engine.Apply(kOff, 150'000);
  TEST_ASSERT_TRUE(engine.StateAt(150'000) == light::State{});
  TEST_ASSERT_FALSE(engine.IsAnimating(150'000));
}

void TestFadeToContinuesFromCurrentLevel() {
  light::Engine engine{};
  StartFade(engine);
  const auto before{engine.StateAt(150'000)};
  engine.Apply(kShorten, 150'000);
  TEST_ASSERT_TRUE(engine.StateAt(150'000) == before);
  TEST_ASSERT_TRUE(engine.StateAt(225'000).red < before.red);
  TEST_ASSERT_TRUE(engine.StateAt(225'000).red > 0);
  TEST_ASSERT_TRUE(engine.StateAt(300'000) == light::State{});
}

void TestFollowUpsCannotLightDarkReceiver() {
  light::Engine engine{};
  engine.Apply(kShorten, 0);
  TEST_ASSERT_TRUE(engine.StateAt(75'000) == light::State{});
  engine.Apply(kOff, 150'000);
  TEST_ASSERT_TRUE(engine.StateAt(150'000) == light::State{});
}

}  // namespace

int RunAthomCommandTests() {
  UNITY_BEGIN();

  RUN_TEST(TestRedFadeWithoutFollowUp);
  RUN_TEST(TestSetInterruptsFade);
  RUN_TEST(TestFadeToContinuesFromCurrentLevel);
  RUN_TEST(TestFollowUpsCannotLightDarkReceiver);

  return UNITY_END();
}

}  // namespace tests
