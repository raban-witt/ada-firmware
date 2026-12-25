#include <unity.h>

#include "athom/output.hpp"
#include "athom_test.hpp"
#include "light/engine.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using athom_test::Action;
using athom_test::kFade;
using athom_test::kOff;
using athom_test::kShorten;
using athom_test::Parse;

void StartFade(light::Engine& engine) {
  engine.FromTo(
    kFade.mask, kFade.from, kFade.to, kFade.duration, kFade.easing, 0
  );
}

void TestManualCommands() {
  TEST_ASSERT_TRUE(Parse("ping") == Action::Ping);
  TEST_ASSERT_TRUE(Parse("fade") == Action::Fade);
  TEST_ASSERT_TRUE(Parse("cut") == Action::Cut);
  TEST_ASSERT_TRUE(Parse("to") == Action::Shorten);
  TEST_ASSERT_TRUE(Parse("") == Action::Invalid);
  TEST_ASSERT_TRUE(Parse("fade 2") == Action::Invalid);
  TEST_ASSERT_TRUE(Parse("on") == Action::Invalid);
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

  RUN_TEST(TestManualCommands);
  RUN_TEST(TestRedFadeWithoutFollowUp);
  RUN_TEST(TestSetInterruptsFade);
  RUN_TEST(TestFadeToContinuesFromCurrentLevel);
  RUN_TEST(TestFollowUpsCannotLightDarkReceiver);

  return UNITY_END();
}

}  // namespace tests
