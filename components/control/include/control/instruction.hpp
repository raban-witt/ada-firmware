#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "animation/easing.hpp"
#include "animation/timeline.hpp"
#include "control/live_mapping.hpp"

namespace control {

struct Transition {
  animation::Duration duration{};
  std::optional<std::uint16_t> from{};
  std::uint16_t to{};
  animation::Easing easing{animation::Easing::Linear};

  constexpr bool operator==(const Transition&) const = default;
};

struct Hold {
  constexpr bool operator==(const Hold&) const = default;
};

struct LiveTransition {
  LiveMapping mapping{};
  animation::Duration duration{};
  animation::Easing easing{animation::Easing::Linear};

  constexpr bool operator==(const LiveTransition&) const = default;
};

using Instruction = std::variant<Transition, Hold, LiveTransition>;

}  // namespace control
