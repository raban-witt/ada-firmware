#pragma once

#include "light/parameter.hpp"
#include "light/state.hpp"
#include "protocol/serialization.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace protocol {

struct LightSet {
  light::Parameter mask{};
  light::State state{};

  constexpr bool operator==(const LightSet &) const = default;
};

using LightSetPayload = std::array<std::uint8_t, 13>;

[[nodiscard]] constexpr bool
IsValidLightSetMask(light::Parameter mask) noexcept {
  return mask != light::Parameter::None &&
         light::Contains(light::Parameter::All, mask);
}

[[nodiscard]] constexpr LightSetPayload
EncodeLightSet(const LightSet &command) noexcept {
  const auto &[mask, state] = command;
  assert(IsValidLightSetMask(mask));

  LightSetPayload bytes{};
  bytes[0] = std::to_underlying(mask);
  WriteUint16LE(bytes, 1, state.red);
  WriteUint16LE(bytes, 3, state.green);
  WriteUint16LE(bytes, 5, state.blue);
  WriteUint16LE(bytes, 7, state.white);
  WriteUint16LE(bytes, 9, state.temperature);
  WriteUint16LE(bytes, 11, state.brightness);
  return bytes;
}

[[nodiscard]] constexpr std::optional<LightSet>
DecodeLightSet(std::span<const std::uint8_t> bytes) noexcept {
  if (bytes.size() != LightSetPayload{}.size()) {
    return std::nullopt;
  }

  const auto mask{static_cast<light::Parameter>(bytes[0])};
  if (!IsValidLightSetMask(mask)) {
    return std::nullopt;
  }

  return LightSet{
      .mask = mask,
      .state =
          {
              .red = ReadUint16LE(bytes, 1),
              .green = ReadUint16LE(bytes, 3),
              .blue = ReadUint16LE(bytes, 5),
              .white = ReadUint16LE(bytes, 7),
              .temperature = ReadUint16LE(bytes, 9),
              .brightness = ReadUint16LE(bytes, 11),
          },
  };
}

static_assert([] {
  constexpr LightSet command{
      .mask = light::Parameter::All,
      .state =
          {
              .red = 0x1234,
              .green = 0x5678,
              .blue = 0x9ABC,
              .white = 0xDEF0,
              .temperature = 3000,
              .brightness = 0xFFFF,
          },
  };
  constexpr auto bytes{EncodeLightSet(command)};
  return bytes == LightSetPayload{0x3F, 0x34, 0x12, 0x78, 0x56, 0xBC, 0x9A,
                                  0xF0, 0xDE, 0xB8, 0x0B, 0xFF, 0xFF} &&
         DecodeLightSet(bytes) == command;
}());

static_assert(!DecodeLightSet(LightSetPayload{}));
static_assert(!DecodeLightSet(LightSetPayload{0x41}));
static_assert(!DecodeLightSet(LightSetPayload{0x81}));
static_assert(!DecodeLightSet(std::array<std::uint8_t, 12>{1}));
static_assert(!DecodeLightSet(std::array<std::uint8_t, 14>{1}));

} // namespace protocol
