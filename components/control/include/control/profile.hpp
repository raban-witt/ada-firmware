#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <limits>
#include <type_traits>
#include <utility>

#include "control/parameter_descriptor.hpp"
#include "control/profile.hpp"

namespace control {

namespace detail {

template <typename T>
using ParameterTable = std::array<
  ParameterDescriptor<typename T::Parameter, typename T::State>,
  T::kParameters.size()>;

template <typename Expected, auto Value>
inline constexpr bool kConstantOf = std::same_as<decltype(Value), Expected>;

}  // namespace detail

template <typename T>
concept Profile =
  Parameter<typename T::Parameter> && State<typename T::State> &&
  detail::kConstantOf<detail::ParameterTable<T>, T::kParameters>;

template <Profile T>
[[nodiscard]] consteval bool IsValidProfile() {
  using Parameter = typename T::Parameter;
  using Mask = std::underlying_type_t<Parameter>;

  constexpr auto& parameters = T::kParameters;
  constexpr auto count = parameters.size();

  // D1 reserves four bits for the parameter index.
  constexpr std::size_t kMaxParameters{16};

  if (count < 1 || count > kMaxParameters) {
    return false;
  }

  if (count > std::numeric_limits<Mask>::digits) {
    return false;
  }

  if (std::to_underlying(Parameter::None) != 0) {
    return false;
  }

  Mask all{};
  for (std::size_t i{}; i < count; ++i) {
    const auto& descriptor = parameters[i];
    const auto bit = std::to_underlying(descriptor.parameter);

    if (bit != (1u << i)) {
      return false;
    }

    if (descriptor.member == nullptr) {
      return false;
    }

    for (std::size_t j{}; j < i; ++j) {
      if (parameters[j].member == descriptor.member) {
        return false;
      }
    }

    all |= bit;
  }

  return all == std::to_underlying(Parameter::All);
}

}  // namespace control
