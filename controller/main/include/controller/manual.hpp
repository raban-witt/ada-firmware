#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <span>
#include <string_view>

#include "light/update.hpp"
#include "protocol/light_command.hpp"

namespace controller::manual {

// Every nonzero command has its own dark endpoint on the receiver.
inline constexpr protocol::LightFadeFromTo kFade{
  .mask = light::Parameter::All,
  .from = {.red = 256},
  .to = {},
  .duration = 500'000,
  .easing = animation::Easing::Linear,
};

[[nodiscard]] constexpr light::Update FadeUpdate() noexcept {
  light::Update update{};
  update.FromTo(
    kFade.mask, kFade.from, kFade.to, kFade.duration, kFade.easing
  );
  return update;
}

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
inline constexpr auto kCooldown{std::chrono::seconds{3}};

struct Step {
  std::uint32_t delay_ms;
  protocol::LightCommand command;
};

inline constexpr std::string_view kFadeAll{"fade all"};

inline constexpr std::array kSingle{Step{0, kFade}};
inline constexpr std::array kCut{Step{0, kFade}, Step{kFollowUpMs, kOff}};
inline constexpr std::array kTo{Step{0, kFade}, Step{kFollowUpMs, kShorten}};

[[nodiscard]] constexpr std::span<const Step>
Steps(std::string_view input) noexcept {
  if (input == "fade" || input == kFadeAll) {
    return kSingle;
  }
  if (input == "cut") {
    return kCut;
  }
  if (input == "to") {
    return kTo;
  }
  return {};
}

}  // namespace controller::manual
