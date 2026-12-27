#pragma once

#include <variant>

#include "light/update.hpp"
#include "protocol/fade.hpp"
#include "protocol/set.hpp"

namespace protocol {

using LightCommand = std::variant<LightSet, LightFadeTo, LightFadeFromTo>;

[[nodiscard]] constexpr light::Update ToUpdate(
  const LightSet& command
) noexcept {
  light::Update update{};
  update.Set(command.mask, command.state);
  return update;
}

[[nodiscard]] constexpr light::Update ToUpdate(
  const LightFadeTo& command
) noexcept {
  light::Update update{};
  update.To(command.mask, command.to, command.duration, command.easing);
  return update;
}

[[nodiscard]] constexpr light::Update ToUpdate(
  const LightFadeFromTo& command
) noexcept {
  light::Update update{};
  update.FromTo(
    command.mask,
    command.from,
    command.to,
    command.duration,
    command.easing
  );
  return update;
}

}  // namespace protocol
