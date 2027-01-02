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

  [[nodiscard]] constexpr bool IsValidAfter(
    animation::Duration previous_end
  ) const noexcept {
    constexpr auto max{std::numeric_limits<animation::Duration>::max()};

    return animation::IsValidEasing(easing) && start >= previous_end &&
           duration <= max - start;
  }

  [[nodiscard]] constexpr Operation RequiredOperation() const noexcept {
    return duration == 0 ? Operation::Set : Operation::Fade;
  }

  constexpr bool operator==(const Action&) const = default;
};

struct Timeline {
  std::array<Action, kMaxActions> actions{};
  std::uint8_t count{};

  [[nodiscard]] constexpr std::optional<std::size_t> ActionIndexAt(
    std::uint64_t elapsed
  ) const noexcept {
    assert(count <= actions.size());

    std::size_t i{count};

    while (i > 0) {
      --i;

      if (actions[i].start <= elapsed) {
        return i;
      }
    }

    return std::nullopt;
  }

  [[nodiscard]] constexpr animation::Duration Duration() const noexcept {
    assert(count > 0 && count <= actions.size());

    const auto& last{actions[count - 1]};

    return last.start + last.duration;
  }

  // Returns the required operations, or None on invalid input.
  // On failure, discard the partially normalized timeline.
  [[nodiscard]] constexpr Operation Normalize() noexcept {
    if (count == 0 || count > actions.size()) {
      return Operation::None;
    }

    constexpr auto max_duration{
      std::numeric_limits<animation::Duration>::max()
    };
    Operation operations{Operation::None};
    animation::Duration previous_end{};

    for (std::size_t i{}; i < count; ++i) {
      auto& action{actions[i]};

      if (!animation::IsValidEasing(action.easing) ||
          action.start < previous_end ||
          action.duration > max_duration - action.start) {
        return Operation::None;
      }

      if (action.duration == 0) {
        action.from.reset();
        action.easing = animation::Easing::Linear;
      }

      operations = operations | action.RequiredOperation();
      previous_end = action.start + action.duration;
    }
    return operations;
  }

  [[nodiscard]] constexpr bool RequiresInitialValue() const noexcept {
    assert(count > 0 && count <= actions.size());

    const auto& first{actions.front()};

    return first.start != 0 || (first.duration != 0 && !first.from);
  }

  constexpr bool operator==(const Timeline& other) const noexcept {
    return count == other.count && count <= actions.size() &&
           std::equal(
             actions.begin(),
             actions.begin() + count,
             other.actions.begin()
           );
  }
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
