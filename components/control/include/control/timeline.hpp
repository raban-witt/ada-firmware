#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "animation/easing.hpp"
#include "animation/timing.hpp"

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

  constexpr bool operator==(const Action&) const = default;
};

struct Timeline {
  std::array<Action, kMaxActions> actions{};
  std::uint8_t count{};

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
