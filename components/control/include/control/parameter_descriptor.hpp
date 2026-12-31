#pragma once

#include <concepts>
#include <cstdint>
#include <type_traits>

#include "control/bitmask.hpp"
#include "control/operation.hpp"

namespace control {

template <typename T>
concept State = std::is_class_v<T> && std::default_initializable<T>;

template <Bitmask P, State S>
struct ParameterDescriptor {
  P parameter;
  std::uint16_t S::* member;
  Operation operations{};

  [[nodiscard]] constexpr bool Supports(Operation requested) const noexcept {
    return IsValidMask(requested) && Contains(operations, requested);
  }
};

}  // namespace control
