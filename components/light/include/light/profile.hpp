#pragma once

#include <array>

#include "control/parameter_descriptor.hpp"
#include "control/profile.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"

namespace light {

struct Profile {
  using Parameter = light::Parameter;
  using State = light::State;
  using Descriptor = control::ParameterDescriptor<Parameter, State>;

  static constexpr std::array kParameters{
    Descriptor{Parameter::Red, &State::red},
    Descriptor{Parameter::Green, &State::green},
    Descriptor{Parameter::Blue, &State::blue},
    Descriptor{Parameter::White, &State::white},
    Descriptor{Parameter::Temperature, &State::temperature},
    Descriptor{Parameter::Brightness, &State::brightness},
  };
};

static_assert(control::IsValidProfile<Profile>());

}  // namespace light
