#pragma once

#include <optional>

#include <unity.h>

#include "animation/easing.hpp"
#include "animation/timing.hpp"
#include "control/timeline.hpp"
#include "light/engine.hpp"
#include "light/parameter.hpp"
#include "light/profile.hpp"
#include "light/state.hpp"
#include "light/update.hpp"

namespace tests {

// Build one action per selected channel from the test's reference states.
inline void AssignChannels(
  light::Update& update,
  light::Parameter mask,
  const light::State& to,
  animation::Duration duration = 0,
  animation::Easing easing = animation::Easing::Linear,
  const std::optional<light::State>& from = std::nullopt
) {
  for (const auto& descriptor : light::Profile::kParameters) {
    if (!light::Contains(mask, descriptor.parameter)) {
      continue;
    }

    control::Action action{
      .duration = duration, .to = to.*descriptor.member, .easing = easing
    };
    if (from) {
      action.from = (*from).*descriptor.member;
    }

    TEST_ASSERT_TRUE(update.Assign(
      descriptor.parameter, control::MakeTimeline({action})
    ));
  }
}

inline void ApplyChannels(
  light::Engine& engine,
  animation::Timestamp now,
  light::Parameter mask,
  const light::State& to,
  animation::Duration duration = 0,
  animation::Easing easing = animation::Easing::Linear,
  const std::optional<light::State>& from = std::nullopt
) {
  light::Update update;
  AssignChannels(update, mask, to, duration, easing, from);
  engine.Apply(update, now);
}

}  // namespace tests
