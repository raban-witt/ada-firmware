#pragma once

#include "light/state.hpp"
#include "protocol/serialization.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace protocol {

inline constexpr std::size_t kLightStateLength{12};

constexpr void
EncodeLightState(std::span<std::uint8_t, kLightStateLength> bytes,
                 const light::State &state) noexcept {
  WriteUint16LE(bytes, 0, state.red);
  WriteUint16LE(bytes, 2, state.green);
  WriteUint16LE(bytes, 4, state.blue);
  WriteUint16LE(bytes, 6, state.white);
  WriteUint16LE(bytes, 8, state.temperature);
  WriteUint16LE(bytes, 10, state.brightness);
}

[[nodiscard]] constexpr light::State DecodeLightState(
    std::span<const std::uint8_t, kLightStateLength> bytes) noexcept {
  return light::State{
      .red = ReadUint16LE(bytes, 0),
      .green = ReadUint16LE(bytes, 2),
      .blue = ReadUint16LE(bytes, 4),
      .white = ReadUint16LE(bytes, 6),
      .temperature = ReadUint16LE(bytes, 8),
      .brightness = ReadUint16LE(bytes, 10),
  };
}

} // namespace protocol
