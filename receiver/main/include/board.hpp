#pragma once

#if defined(ADA_RECEIVER_ATHOM)

#include "athom_driver.hpp"

#else

#include <hal/gpio_types.h>

#include "light_pwm.hpp"

namespace board {

// RGBW breadboard and Wokwi receiver.
inline constexpr light_pwm::RgbwPins kLightPins{
  .red = GPIO_NUM_4,
  .green = GPIO_NUM_5,
  .blue = GPIO_NUM_6,
  .white = GPIO_NUM_7,
};

using LightDriver = light_pwm::Driver<kLightPins>;

}  // namespace board

#endif
