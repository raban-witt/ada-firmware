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
