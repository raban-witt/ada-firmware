#pragma once

#include <hal/gpio_types.h>

#include "light_pwm.hpp"

namespace board {

// LB10-12W pinout verified with individual channel pulses.
inline constexpr light_pwm::RgbCctPins kLightPins{
  .red = GPIO_NUM_6,
  .green = GPIO_NUM_7,
  .blue = GPIO_NUM_5,
  .warm_white = GPIO_NUM_4,
  .cold_white = GPIO_NUM_3,
};

using LightDriver = light_pwm::Driver<kLightPins>;

}  // namespace board
