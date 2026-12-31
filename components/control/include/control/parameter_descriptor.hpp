#pragma once

#include <concepts>
#include <cstdint>
#include <type_traits>

#include "control/parameter.hpp"

namespace control {

template <typename T>
concept State = std::is_class_v<T> && std::default_initializable<T>;

template <Parameter P, State S>
struct ParameterDescriptor {
  P parameter;
  std::uint16_t S::* member;
};

}  // namespace control
