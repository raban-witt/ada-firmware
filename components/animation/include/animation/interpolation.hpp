#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

namespace animation {

[[nodiscard]] constexpr std::uint16_t
Interpolate(std::uint16_t from, std::uint16_t to, float p) noexcept {
  constexpr float max{std::numeric_limits<std::uint16_t>::max()};

  const float start{static_cast<float>(from)};
  const float end{static_cast<float>(to)};

  const float value{start + (end - start) * p};

  return static_cast<std::uint16_t>(std::clamp(value, 0.0f, max) + 0.5f);
}

}  // namespace animation
