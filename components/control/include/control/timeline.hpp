#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

#include "animation/easing.hpp"
#include "animation/timing.hpp"
#include "control/operation.hpp"

namespace control {

inline constexpr std::size_t kMaxActions{6};

struct Action {
  // Microseconds from GO or Direct.
  animation::Duration start{};
  // Zero sets the target immediately at start.
  animation::Duration duration{};
  std::optional<std::uint16_t> from{};
  std::uint16_t to{};
  animation::Easing easing{animation::Easing::Linear};

  [[nodiscard]] constexpr Operation RequiredOperation() const noexcept {
    return duration == 0 ? Operation::Set : Operation::Fade;
  }

  constexpr bool operator==(const Action&) const = default;
};

struct Timeline {
  std::array<Action, kMaxActions> actions{};
  std::uint8_t count{};

  [[nodiscard]] constexpr bool IsValid() const noexcept {
    if (count == 0 || count > actions.size()) {
      return false;
    }

    constexpr auto max = std::numeric_limits<animation::Duration>::max();

    animation::Duration previous_end{};

    for (std::size_t i{}; i < count; ++i) {
      const auto& action = actions[i];

      if (!animation::IsValidEasing(action.easing)) {
        return false;
      }

      if (action.start < previous_end) {
        return false;
      }

      if (action.duration > max - action.start) {
        return false;
      }

      previous_end = action.start + action.duration;
    }

    return true;
  }

  [[nodiscard]] constexpr Operation RequiredOperations() const noexcept {
    assert(IsValid());

    Operation operations{Operation::None};

    for (std::size_t i{}; i < count; ++i) {
      operations = operations | actions[i].RequiredOperation();
    }

    return operations;
  }

  constexpr bool operator==(const Timeline&) const = default;
};

template <std::size_t N>
[[nodiscard]] constexpr Timeline MakeTimeline(
  const Action (&actions)[N]
) noexcept {
  static_assert(N <= kMaxActions, "Too many actions");

  Timeline timeline{.count = N};
  std::ranges::copy(actions, timeline.actions.begin());
  return timeline;
}

}  // namespace control
