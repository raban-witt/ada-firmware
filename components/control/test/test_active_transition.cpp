#include <optional>

#include <unity.h>

#include "animation/easing.hpp"
#include "animation/easing_cache.hpp"
#include "animation/timeline.hpp"
#include "control/active_transition.hpp"
#include "control/live_mapping.hpp"
#include "control/value_source.hpp"
#include "tests.hpp"

namespace tests {
namespace {

using animation::Easing;
using animation::EasingCache;
using animation::ResolveEasing;
using control::ActiveTransition;
using control::LiveMapping;
using control::SignalId;
using control::SignalValue;
using control::ValueSource;

constexpr animation::Timeline kTimeline{.start = 100, .duration = 200};
constexpr ValueSource kFrom{
  LiveMapping{.signal_id = 1, .input_max = 100, .to = 10000}
};
constexpr ValueSource kTo{
  LiveMapping{.signal_id = 2, .input_max = 100, .to = 10000}
};
constexpr ActiveTransition kLive{.timeline = kTimeline, .from = kFrom, .to = kTo};

struct Signals {
  std::optional<SignalValue> first{};
  std::optional<SignalValue> second{};
  mutable int first_calls{};
  mutable int second_calls{};

  std::optional<SignalValue> operator()(SignalId id) const noexcept {
    if (id == 1) {
      ++first_calls;
      return first;
    }
    if (id == 2) {
      ++second_calls;
      return second;
    }
    return std::nullopt;
  }
};

void TestStaticTransition() {
  const ActiveTransition transition{
    .timeline = kTimeline, .from = ValueSource{9000}, .to = ValueSource{1000}
  };
  EasingCache cache{};
  const Signals signals{};

  TEST_ASSERT_TRUE(transition.ValueAt(100, signals, cache) == 9000);
  TEST_ASSERT_TRUE(transition.ValueAt(150, signals, cache) == 7000);
  TEST_ASSERT_TRUE(transition.ValueAt(300, signals, cache) == 1000);
  TEST_ASSERT_EQUAL_INT(0, signals.first_calls + signals.second_calls);
}

void TestInstantTransitionUsesOnlyTarget() {
  const ActiveTransition transition{
    .timeline = {.start = 100}, .from = kFrom, .to = kTo
  };
  EasingCache cache{};
  Signals signals{.second = 75};

  TEST_ASSERT_TRUE(transition.ValueAt(99, signals, cache) == 7500);
  TEST_ASSERT_TRUE(transition.ValueAt(100, signals, cache) == 7500);
  signals.second.reset();
  TEST_ASSERT_FALSE(transition.ValueAt(101, signals, cache).has_value());
  TEST_ASSERT_EQUAL_INT(0, signals.first_calls);
}

void TestBeforeAndAtStartSkipTarget() {
  EasingCache cache{};
  Signals signals{.first = 25};

  TEST_ASSERT_TRUE(kLive.ValueAt(99, signals, cache) == 2500);
  signals.first = 0;
  TEST_ASSERT_TRUE(kLive.ValueAt(100, signals, cache) == 0);
  TEST_ASSERT_EQUAL_INT(0, signals.second_calls);
}

void TestFinishedTransitionKeepsTrackingTarget() {
  EasingCache cache{};
  Signals signals{.second = 50};

  TEST_ASSERT_TRUE(kLive.ValueAt(300, signals, cache) == 5000);
  signals.second = 75;
  TEST_ASSERT_TRUE(kLive.ValueAt(400, signals, cache) == 7500);
  TEST_ASSERT_EQUAL_INT(0, signals.first_calls);
}

void TestMissingStartSkipsTargetDuringBlend() {
  EasingCache cache{};
  const Signals signals{.second = 100};

  TEST_ASSERT_FALSE(kLive.ValueAt(200, signals, cache).has_value());
  TEST_ASSERT_EQUAL_INT(0, signals.second_calls);
}

void TestMissingTargetDuringBlend() {
  EasingCache cache{};
  Signals signals{.first = 100};

  TEST_ASSERT_FALSE(kLive.ValueAt(200, signals, cache).has_value());
  signals.second = 0;
  TEST_ASSERT_TRUE(kLive.ValueAt(200, signals, cache) == 5000);
}

void TestStaticToLive() {
  const ActiveTransition transition{
    .timeline = kTimeline, .from = ValueSource{2000}, .to = kTo
  };
  EasingCache cache{};
  Signals signals{.second = 100};

  TEST_ASSERT_TRUE(transition.ValueAt(150, signals, cache) == 4000);
  signals.second = 50;
  TEST_ASSERT_TRUE(transition.ValueAt(200, signals, cache) == 3500);
}

void TestLiveToStatic() {
  const ActiveTransition transition{
    .timeline = kTimeline, .from = kFrom, .to = ValueSource{2000}
  };
  EasingCache cache{};
  Signals signals{.first = 100};

  TEST_ASSERT_TRUE(transition.ValueAt(150, signals, cache) == 8000);
  signals.first = 50;
  TEST_ASSERT_TRUE(transition.ValueAt(200, signals, cache) == 3500);
}

void TestLiveBlendResamplesBothSources() {
  EasingCache cache{};
  Signals signals{.first = 0, .second = 100};

  TEST_ASSERT_TRUE(kLive.ValueAt(150, signals, cache) == 2500);
  signals.first = 50;
  TEST_ASSERT_TRUE(kLive.ValueAt(150, signals, cache) == 6250);
  signals.second = 0;
  TEST_ASSERT_TRUE(kLive.ValueAt(150, signals, cache) == 3750);
}

void TestMappingAndTimelineEasingsShareCache() {
  const ActiveTransition transition{
    .timeline = {.duration = 100, .easing = ResolveEasing(Easing::CubicIn)},
    .from = ValueSource{LiveMapping{
      .signal_id = 1, .input_max = 100, .to = 8000, .easing = Easing::QuadIn
    }},
    .to = ValueSource{LiveMapping{
      .signal_id = 2, .input_max = 100, .to = 8000, .easing = Easing::QuadOut
    }}
  };
  EasingCache cache{};
  const Signals signals{.first = 50, .second = 50};

  // All three inputs are 50%. Blend 2000 to 6000 at 12.5%.
  TEST_ASSERT_TRUE(transition.ValueAt(50, signals, cache) == 2500);
}

}  // namespace

int RunActiveTransitionTests() {
  UNITY_BEGIN();

  RUN_TEST(TestStaticTransition);
  RUN_TEST(TestInstantTransitionUsesOnlyTarget);
  RUN_TEST(TestBeforeAndAtStartSkipTarget);
  RUN_TEST(TestFinishedTransitionKeepsTrackingTarget);
  RUN_TEST(TestMissingStartSkipsTargetDuringBlend);
  RUN_TEST(TestMissingTargetDuringBlend);
  RUN_TEST(TestStaticToLive);
  RUN_TEST(TestLiveToStatic);
  RUN_TEST(TestLiveBlendResamplesBothSources);
  RUN_TEST(TestMappingAndTimelineEasingsShareCache);

  return UNITY_END();
}

}  // namespace tests
