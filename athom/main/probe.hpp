#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "light/state.hpp"
#include "light_pwm/duty.hpp"
#include "protocol/get.hpp"
#include "protocol/set.hpp"

namespace probe {

inline constexpr protocol::PacketId kPingId{0xABCD};
inline constexpr protocol::PacketId kSetId{0xABCE};
inline constexpr light::Intensity kLevel{256};
inline constexpr std::uint32_t kDutyLimit{64};

[[nodiscard]] constexpr std::optional<light::State>
PulseState(std::string_view name) noexcept {
  if (name == "red") {
    return light::State{.red = kLevel};
  }
  if (name == "green") {
    return light::State{.green = kLevel};
  }
  if (name == "blue") {
    return light::State{.blue = kLevel};
  }
  if (name == "white3") {
    return light::State{.white = kLevel, .temperature = 6500};
  }
  if (name == "white4") {
    return light::State{.white = kLevel, .temperature = 3000};
  }
  return std::nullopt;
}

[[nodiscard]] constexpr bool IsSinglePulse(const light::State& state) noexcept {
  bool active{};
  for (const auto duty : light_pwm::RgbCctDuties(state)) {
    if (duty == 0) {
      continue;
    }
    if (active || duty > kDutyLimit) {
      return false;
    }
    active = true;
  }
  return active;
}

enum class Event { Ignore, Ping, Red };

[[nodiscard]] constexpr Event
Decode(std::span<const std::uint8_t> bytes) noexcept {
  if (bytes.size() < protocol::kHeaderLength) {
    return Event::Ignore;
  }
  const auto header{
    protocol::DecodeHeader(bytes.first<protocol::kHeaderLength>())
  };
  if (!header || header->group_id != protocol::kNoGroup) {
    return Event::Ignore;
  }

  const auto data{bytes.subspan(protocol::kHeaderLength)};
  if (header->command_id == protocol::CommandId::Ping &&
      header->packet_id == kPingId && protocol::Ping::Decode(data)) {
    return Event::Ping;
  }

  // Recognize only the current S3 smoke test. Never output the payload.
  constexpr protocol::LightSet kTest{
    .mask = light::Parameter::All,
    .state = {.red = 65535, .brightness = 8192},
  };
  if (header->command_id == protocol::CommandId::LightSet &&
      header->packet_id == kSetId &&
      protocol::LightSet::Decode(data) == kTest) {
    return Event::Red;
  }
  return Event::Ignore;
}

}  // namespace probe
