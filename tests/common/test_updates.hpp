#pragma once

#include "light/update.hpp"

namespace tests::updates {

inline constexpr auto kFade{[] {
  light::Update update;
  update.FromTo(
    light::Parameter::All, {.red = 256}, {}, 500'000, animation::Easing::Linear
  );
  return update;
}()};

inline constexpr auto kOff{[] {
  light::Update update;
  update.Set(light::Parameter::All, {});
  return update;
}()};

inline constexpr auto kShorten{[] {
  light::Update update;
  update.To(light::Parameter::All, {}, 150'000, animation::Easing::Linear);
  return update;
}()};

}  // namespace tests::updates
