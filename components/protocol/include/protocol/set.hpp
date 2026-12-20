#pragma once

#include "light/parameter.hpp"
#include "light/state.hpp"
#include "protocol/header.hpp"
#include "protocol/light_state.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace protocol {

struct LightSet {
  static constexpr auto kCommandId{CommandId::LIGHT_SET};
  static constexpr std::size_t kPayloadLength{1 + kLightStateLength};

  using Payload = std::array<std::uint8_t, kPayloadLength>;

  light::Parameter mask{};
  light::State state{};

  constexpr void Encode(
    std::span<std::uint8_t, kPayloadLength> bytes
  ) const noexcept {
    assert(light::IsValidMask(mask));

    bytes[0] = std::to_underlying(mask);
    EncodeLightState(bytes.subspan<1, kLightStateLength>(), state);
  }

  [[nodiscard]] static constexpr std::optional<LightSet> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    if (bytes.size() != kPayloadLength) {
      return std::nullopt;
    }

    const auto mask{static_cast<light::Parameter>(bytes[0])};
    if (!light::IsValidMask(mask)) {
      return std::nullopt;
    }

    return LightSet{
      .mask = mask,
      .state = DecodeLightState(bytes.subspan<1, kLightStateLength>()),
    };
  }

  constexpr bool operator==(const LightSet&) const = default;
};

static_assert([] {
  constexpr LightSet command{
    .mask = light::Parameter::All,
    .state = {
      .red = 0x1234,
      .green = 0x5678,
      .blue = 0x9ABC,
      .white = 0xDEF0,
      .temperature = 3000,
      .brightness = 0xFFFF,
    },
  };
  LightSet::Payload bytes{};
  command.Encode(bytes);
  return bytes ==
           LightSet::Payload{
             0x3F,
             0x34,
             0x12,
             0x78,
             0x56,
             0xBC,
             0x9A,
             0xF0,
             0xDE,
             0xB8,
             0x0B,
             0xFF,
             0xFF
           } &&
         LightSet::Decode(bytes) == command;
}());

static_assert(!LightSet::Decode(LightSet::Payload{}));
static_assert(!LightSet::Decode(LightSet::Payload{0x41}));
static_assert(!LightSet::Decode(LightSet::Payload{0x81}));
static_assert(!LightSet::Decode(std::array<std::uint8_t, 12>{1}));
static_assert(!LightSet::Decode(std::array<std::uint8_t, 14>{1}));

}  // namespace protocol
