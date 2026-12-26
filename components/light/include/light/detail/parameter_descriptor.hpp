#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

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

// Every valid bit must address exactly one entry, even with NDEBUG.
static_assert([] {
  for (std::size_t i{}; i < kParameters.size(); ++i) {
    if (std::to_underlying(kParameters[i].parameter) != (1u << i)) {
      return false;
    }
  }
  return std::to_underlying(Parameter::All) == (1u << kParameters.size()) - 1u;
}());

}  // namespace light::detail
