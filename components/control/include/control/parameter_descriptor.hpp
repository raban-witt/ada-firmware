#pragma once

#include <bit>
#include <concepts>
#include <cstdint>
#include <type_traits>

namespace control {

template <typename T>
concept Parameter =
  std::is_scoped_enum_v<T> && requires(std::underlying_type_t<T> bits) {
    T::None;
    T::All;
    std::has_single_bit(bits);
    std::countr_zero(bits);
  };

template <typename T>
concept State = std::is_class_v<T> && std::default_initializable<T>;

template <Parameter P, State S>
struct ParameterDescriptor {
  P parameter;
  std::uint16_t S::* member;
};

}  // namespace control
