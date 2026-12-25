#pragma once

#include <cstdint>
#include <string_view>

#include "protocol.hpp"

namespace athom_test {

enum class Action { Invalid, Ping, Fade, Cut, Shorten };

[[nodiscard]] constexpr Action Parse(std::string_view input) noexcept {
  if (input == "ping") {
    return Action::Ping;
  }
  if (input == "fade") {
    return Action::Fade;
  }
  if (input == "cut") {
    return Action::Cut;
  }
  if (input == "to") {
    return Action::Shorten;
  }
  return Action::Invalid;
}

// Every nonzero command has its own dark endpoint on the receiver.
inline constexpr protocol::LightFadeFromTo kFade{
  .mask = light::Parameter::All,
  .from = {.red = 256},
  .to = {},
  .duration = 500'000,
  .easing = animation::Easing::Linear,
};

inline constexpr protocol::LightSet kOff{
  .mask = light::Parameter::All,
  .state = {},
};

inline constexpr protocol::LightFadeTo kShorten{
  .mask = light::Parameter::All,
  .to = {},
  .duration = 150'000,
  .easing = animation::Easing::Linear,
};

inline constexpr std::uint32_t kFollowUpMs{150};
inline constexpr std::int64_t kCooldownUs{3'000'000};

}  // namespace athom_test
