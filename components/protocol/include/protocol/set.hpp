#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "light/parameter.hpp"
#include "light/state.hpp"
#include "protocol/header.hpp"
#include "protocol/light_state.hpp"

namespace protocol {

struct LightSet {
  static constexpr auto kCommandId{CommandId::LightSet};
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

}  // namespace protocol
