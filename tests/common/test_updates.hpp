#pragma once

#include <optional>

#include "animation/timing.hpp"
#include "control/timeline.hpp"
#include "light/profile.hpp"
#include "light/state.hpp"
#include "light/update.hpp"

namespace tests::updates {

constexpr light::Update ToDefaults(
  animation::Duration duration,
  std::optional<light::State> from = std::nullopt
) {
  light::Update update;
  constexpr light::State target{};
  for (const auto& descriptor : light::Profile::kParameters) {
    control::Action action{
      .duration = duration,
      .to = target.*descriptor.member,
    };
    if (from) {
      action.from = (*from).*descriptor.member;
    }
    if (!update.Assign(descriptor.parameter, control::MakeTimeline({action}))) {
      return {};
    }
  }
  return update;
}

inline constexpr auto kFade = ToDefaults(500'000, light::State{.red = 256});
inline constexpr auto kOff = ToDefaults(0);
inline constexpr auto kShorten = ToDefaults(150'000);

static_assert(kFade.mask() == light::Parameter::All);
static_assert(kOff.mask() == light::Parameter::All);
static_assert(kShorten.mask() == light::Parameter::All);

}  // namespace tests::updates
