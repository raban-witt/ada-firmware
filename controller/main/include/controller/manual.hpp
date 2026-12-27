#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <span>

#include "controller/serial.hpp"
#include "light/update.hpp"

namespace controller::manual {

// Every nonzero command has its own dark endpoint on the receiver.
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

inline constexpr std::uint32_t kFollowUpMs{150};
inline constexpr auto kCooldown{std::chrono::seconds{3}};

struct Step {
  std::uint32_t delay_ms;
  light::Update update;
};

inline constexpr std::array kSingle{Step{0, kFade}};
inline constexpr std::array kCut{Step{0, kFade}, Step{kFollowUpMs, kOff}};
inline constexpr std::array kTo{Step{0, kFade}, Step{kFollowUpMs, kShorten}};

[[nodiscard]] constexpr std::span<const Step>
Steps(serial::Command input) noexcept {
  if (input == serial::Command::Fade || input == serial::Command::FadeAll) {
    return kSingle;
  }
  if (input == serial::Command::Cut) {
    return kCut;
  }
  if (input == serial::Command::To) {
    return kTo;
  }
  return {};
}

}  // namespace controller::manual
