#pragma once

#include <array>
#include <cstdint>

#include "light/parameter.hpp"
#include "light/state.hpp"

namespace light::detail {

struct ParameterDescriptor {
  Parameter parameter;
  std::uint16_t State::* member;
};

inline constexpr std::array kParameters{
  ParameterDescriptor{Parameter::Red, &State::red},
  ParameterDescriptor{Parameter::Green, &State::green},
  ParameterDescriptor{Parameter::Blue, &State::blue},
  ParameterDescriptor{Parameter::White, &State::white},
  ParameterDescriptor{Parameter::Temperature, &State::temperature},
  ParameterDescriptor{Parameter::Brightness, &State::brightness},
};

}  // namespace light::detail
