#pragma once

#include <bit>
#include <cassert>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace control {

template <typename T>
concept Parameter =
  std::is_scoped_enum_v<T> && requires(std::underlying_type_t<T> bits) {
    T::None;
    T::All;
    std::has_single_bit(bits);
    std::countr_zero(bits);
  };

}  // namespace control

template <control::Parameter P>
[[nodiscard]] constexpr P operator|(P a, P b) noexcept {
  return static_cast<P>(std::to_underlying(a) | std::to_underlying(b));
}

template <control::Parameter P>
[[nodiscard]] constexpr P operator&(P a, P b) noexcept {
  return static_cast<P>(std::to_underlying(a) & std::to_underlying(b));
}

namespace control {

template <Parameter P>
[[nodiscard]] constexpr bool Contains(P mask, P parameters) noexcept {
  return (mask & parameters) == parameters;
}

template <Parameter P>
[[nodiscard]] constexpr bool IsValidMask(P mask) noexcept {
  return mask != P::None && Contains(P::All, mask);
}

// Requires one parameter, never a combined mask.
template <Parameter P>
[[nodiscard]] constexpr std::size_t IndexOf(P parameter) noexcept {
  const auto bits{std::to_underlying(parameter)};
  assert(IsValidMask(parameter) && std::has_single_bit(bits));
  return static_cast<std::size_t>(std::countr_zero(bits));
}

}  // namespace control
