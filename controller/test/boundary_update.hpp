#pragma once

#include <cstddef>
#include <cstdint>

#include "animation/timing.hpp"
#include "control/instruction.hpp"
#include "control/timeline.hpp"
#include "light/update.hpp"

namespace tests::updates {

// Two 86-byte timelines, one 58- or 72-byte timeline, one Hold and
// the instruction count. A second Hold adds exactly one byte.
constexpr light::Update BoundaryUpdate(std::uint8_t blue_actions, bool extra) {
  using light::Parameter;

  control::Timeline timeline{.count = 6};
  for (std::size_t i{}; i < timeline.count; ++i) {
    timeline.actions[i] = {
      .start = static_cast<animation::Duration>(i + 1),
      .duration = 1, .from = 0, .to = 42,
    };
  }

  light::Update update;
  if (!update.Assign(Parameter::Red | Parameter::Green, timeline)) {
    return {};
  }

  timeline.count = blue_actions;
  if (!update.Assign(Parameter::Blue, timeline) ||
      !update.Assign(Parameter::White, control::Hold{}) ||
      (extra && !update.Assign(Parameter::Temperature, control::Hold{}))) {
    return {};
  }

  return update;
}

inline constexpr auto kPrepareAtLimit = BoundaryUpdate(4, false);
inline constexpr auto kPrepareTooLarge = BoundaryUpdate(4, true);
inline constexpr auto kDirectAtLimit = BoundaryUpdate(5, false);
inline constexpr auto kDirectTooLarge = BoundaryUpdate(5, true);

}  // namespace tests::updates
