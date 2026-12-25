#pragma once

#include "athom/output.hpp"
#include "athom/pins.hpp"
#include "light_pwm.hpp"

namespace board {

using LightDriver = light_pwm::Driver<athom::kLightPins, athom::PulseProfile>;

}  // namespace board
