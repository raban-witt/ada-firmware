#pragma once

#include <bit>
#include <cassert>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace control {

template <typename T>
concept Bitmask =
  std::is_scoped_enum_v<T> && requires(std::underlying_type_t<T> bits) {
    T::None;
    T::All;
    std::has_single_bit(bits);
    std::countr_zero(bits);
  };

}  // namespace control

template <control::Bitmask M>
[[nodiscard]] constexpr M operator|(M a, M b) noexcept {
  return static_cast<M>(std::to_underlying(a) | std::to_underlying(b));
}

template <control::Bitmask M>
[[nodiscard]] constexpr M operator&(M a, M b) noexcept {
  return static_cast<M>(std::to_underlying(a) & std::to_underlying(b));
}

namespace control {

template <Bitmask M>
[[nodiscard]] constexpr bool Contains(M mask, M bits) noexcept {
  return (mask & bits) == bits;
}

template <Bitmask M>
[[nodiscard]] constexpr bool IsValidMask(M mask) noexcept {
  return mask != M::None && Contains(M::All, mask);
}

// Requires one bit, never a combined mask.
template <Bitmask M>
[[nodiscard]] constexpr std::size_t IndexOf(M flag) noexcept {
  const auto bits{std::to_underlying(flag)};
  assert(IsValidMask(flag) && std::has_single_bit(bits));
  return static_cast<std::size_t>(std::countr_zero(bits));
}

}  // namespace control
