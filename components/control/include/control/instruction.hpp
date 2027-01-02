#pragma once

#include <variant>

#include "animation/easing.hpp"
#include "animation/timing.hpp"
#include "control/live_mapping.hpp"
#include "control/operation.hpp"
#include "control/timeline.hpp"

namespace control {

struct Hold {
  [[nodiscard]] constexpr Operation Normalize() const noexcept {
    return Operation::Hold;
  }

  constexpr bool operator==(const Hold&) const = default;
};

struct LiveTransition {
  LiveMapping mapping{};
  animation::Duration duration{};
  animation::Easing easing{animation::Easing::Linear};

  [[nodiscard]] constexpr Operation Normalize() noexcept {
    if (!mapping.IsValid() || !animation::IsValidEasing(easing)) {
      return Operation::None;
    }

    if (duration == 0) {
      easing = animation::Easing::Linear;
    }

    return Operation::Live;
  }

  constexpr bool operator==(const LiveTransition&) const = default;
};

using Instruction = std::variant<Timeline, Hold, LiveTransition>;

}  // namespace control
