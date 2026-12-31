#pragma once

#include <array>

#include "control/operation.hpp"
#include "control/parameter_descriptor.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"

namespace light {

struct Profile {
  using Parameter = light::Parameter;
  using State = light::State;
  using Descriptor = control::ParameterDescriptor<Parameter, State>;
  using Operation = control::Operation;

  static constexpr std::array kParameters{
    Descriptor{Parameter::Red, &State::red, Operation::All},
    Descriptor{Parameter::Green, &State::green, Operation::All},
    Descriptor{Parameter::Blue, &State::blue, Operation::All},
    Descriptor{Parameter::White, &State::white, Operation::All},
    Descriptor{Parameter::Temperature, &State::temperature, Operation::All},
    Descriptor{Parameter::Brightness, &State::brightness, Operation::All},
  };
};

}  // namespace light
