#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "light/state.hpp"
#include "athom/output.hpp"
#include "protocol/header.hpp"
#include "protocol/ping.hpp"

namespace probe {

inline constexpr protocol::PacketId kPingId{0xABCD};
inline constexpr light::Intensity kLevel{256};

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
  return athom::PulseProfile::Apply(state) != athom::Duties{};
}

enum class Event { Ignore, Ping, Red };

[[nodiscard]] constexpr Event
Decode(std::span<const std::uint8_t> bytes) noexcept {
  if (bytes.size() < protocol::Header::kLength) {
    return Event::Ignore;
  }
  const auto header{
    protocol::Header::Decode(bytes.first<protocol::Header::kLength>())
  };
  if (!header || header->group_id != protocol::kNoGroup) {
    return Event::Ignore;
  }

  const auto data{bytes.subspan(protocol::Header::kLength)};
  if (header->command_id == protocol::CommandId::Ping &&
      header->packet_id == kPingId && protocol::Ping::Decode(data)) {
    return Event::Ping;
  }

  // Legacy factory probe only. Never apply values from the packet.
  constexpr std::array<std::uint8_t, 17> kRed{
    0xCE, 0xAB, 0, 0x10, 0x3F, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0xB8, 0x0B, 0, 0x20
  };
  if (std::ranges::equal(bytes, kRed)) {
    return Event::Red;
  }
  return Event::Ignore;
}

}  // namespace probe
