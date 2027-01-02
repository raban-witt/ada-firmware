#pragma once

#include <variant>

#include "animation/easing.hpp"
#include "animation/timing.hpp"
#include "control/live_mapping.hpp"
#include "control/timeline.hpp"

namespace control {

struct Hold {
  constexpr bool operator==(const Hold&) const = default;
};

struct LiveTransition {
  LiveMapping mapping{};
  animation::Duration duration{};
  animation::Easing easing{animation::Easing::Linear};

  [[nodiscard]] constexpr bool IsValid() const noexcept {
    return mapping.IsValid() && animation::IsValidEasing(easing);
  }

  constexpr bool operator==(const LiveTransition&) const = default;
};

using Instruction = std::variant<Timeline, Hold, LiveTransition>;

}  // namespace control
