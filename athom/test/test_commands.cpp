#include <unity.h>

#include "athom/output.hpp"
#include "controller/manual.hpp"
#include "light/engine.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using controller::manual::kFade;
using controller::manual::kOff;
using controller::manual::kShorten;
using controller::manual::Steps;

void StartFade(light::Engine& engine) {
  engine.FromTo(
    kFade.mask, kFade.from, kFade.to, kFade.duration, kFade.easing, 0
  );
}

void TestManualCommandsRequireExactInput() {
  TEST_ASSERT_TRUE(Steps("fade 2").empty());
  TEST_ASSERT_TRUE(Steps("on").empty());
  TEST_ASSERT_TRUE(Steps("FADE").empty());
}

void TestNoImplicitLightCommand() {
  TEST_ASSERT_TRUE(Steps("").empty());
  TEST_ASSERT_TRUE(Steps("ping").empty());
  TEST_ASSERT_TRUE(Steps("unknown").empty());
}

void TestManualFadeStartsOnce() {
  const auto steps{Steps("fade")};
  TEST_ASSERT_EQUAL_UINT32(1, steps.size());
  TEST_ASSERT_EQUAL_UINT32(0, steps[0].delay_ms);
  TEST_ASSERT_TRUE(steps[0].command == protocol::LightCommand{kFade});
}

void TestBroadcastFadeIsOneBoundedStep() {
  const auto steps{Steps("fade all")};
  TEST_ASSERT_EQUAL_UINT32(1, steps.size());
  TEST_ASSERT_EQUAL_UINT32(0, steps[0].delay_ms);
  TEST_ASSERT_TRUE(steps[0].command == protocol::LightCommand{kFade});
  TEST_ASSERT_TRUE(kFade.to == light::State{});
  TEST_ASSERT_EQUAL_UINT32(500'000, kFade.duration);
}

void TestBroadcastRequiresExactCommand() {
  TEST_ASSERT_TRUE(Steps("ping all").empty());
  TEST_ASSERT_TRUE(Steps("fade  all").empty());
  TEST_ASSERT_TRUE(Steps("fade all!").empty());
  TEST_ASSERT_TRUE(Steps("cut all").empty());
  TEST_ASSERT_TRUE(Steps("to all").empty());
}

void TestManualCutSendsOff() {
  const auto steps{Steps("cut")};
  TEST_ASSERT_EQUAL_UINT32(2, steps.size());
  TEST_ASSERT_TRUE(steps[0].command == protocol::LightCommand{kFade});
  TEST_ASSERT_EQUAL_UINT32(150, steps[1].delay_ms);
  TEST_ASSERT_TRUE(steps[1].command == protocol::LightCommand{kOff});
}

void TestManualToShortensFade() {
  const auto steps{Steps("to")};
  TEST_ASSERT_EQUAL_UINT32(2, steps.size());
  TEST_ASSERT_TRUE(steps[0].command == protocol::LightCommand{kFade});
  TEST_ASSERT_EQUAL_UINT32(150, steps[1].delay_ms);
  TEST_ASSERT_TRUE(steps[1].command == protocol::LightCommand{kShorten});
}

void TestRedFadeWithoutFollowUp() {
  light::Engine engine{};
  engine.Set(light::Parameter::All, {.green = 65535, .white = 65535});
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
  engine.Set(kOff.mask, kOff.state);
  TEST_ASSERT_TRUE(engine.StateAt(150'000) == light::State{});
  TEST_ASSERT_FALSE(engine.IsAnimating(150'000));
}

void TestFadeToContinuesFromCurrentLevel() {
  light::Engine engine{};
  StartFade(engine);
  const auto before{engine.StateAt(150'000)};
  engine.To(
    kShorten.mask, kShorten.to, kShorten.duration, kShorten.easing, 150'000
  );
  TEST_ASSERT_TRUE(engine.StateAt(150'000) == before);
  TEST_ASSERT_TRUE(engine.StateAt(225'000).red < before.red);
  TEST_ASSERT_TRUE(engine.StateAt(225'000).red > 0);
  TEST_ASSERT_TRUE(engine.StateAt(300'000) == light::State{});
}

void TestFollowUpsCannotLightDarkReceiver() {
  light::Engine engine{};
  engine.To(kShorten.mask, kShorten.to, kShorten.duration, kShorten.easing, 0);
  TEST_ASSERT_TRUE(engine.StateAt(75'000) == light::State{});
  engine.Set(kOff.mask, kOff.state);
  TEST_ASSERT_TRUE(engine.StateAt(150'000) == light::State{});
}

}  // namespace

int RunAthomCommandTests() {
  UNITY_BEGIN();

  RUN_TEST(TestManualCommandsRequireExactInput);
  RUN_TEST(TestNoImplicitLightCommand);
  RUN_TEST(TestManualFadeStartsOnce);
  RUN_TEST(TestBroadcastFadeIsOneBoundedStep);
  RUN_TEST(TestBroadcastRequiresExactCommand);
  RUN_TEST(TestManualCutSendsOff);
  RUN_TEST(TestManualToShortensFade);
  RUN_TEST(TestRedFadeWithoutFollowUp);
  RUN_TEST(TestSetInterruptsFade);
  RUN_TEST(TestFadeToContinuesFromCurrentLevel);
  RUN_TEST(TestFollowUpsCannotLightDarkReceiver);

  return UNITY_END();
}

}  // namespace tests
