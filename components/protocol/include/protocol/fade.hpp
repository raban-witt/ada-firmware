#pragma once

#include "animation/easing.hpp"
#include "animation/fade.hpp"
#include "light/parameter.hpp"
#include "light/state.hpp"
#include "protocol/header.hpp"
#include "protocol/light_state.hpp"
#include "protocol/serialization.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace protocol {

struct LightFadeTo {
  static constexpr auto kCommandId{CommandId::LIGHT_FADE_TO};
  static constexpr std::size_t kDurationOffset{1 + kLightStateLength};
  static constexpr std::size_t kEasingOffset{kDurationOffset + 4};
  static constexpr std::size_t kPayloadLength{kEasingOffset + 1};

  using Payload = std::array<std::uint8_t, kPayloadLength>;

  light::Parameter mask{};
  light::State to{};
  animation::Duration duration{};
  animation::Easing easing{};

  constexpr void
  Encode(std::span<std::uint8_t, kPayloadLength> bytes) const noexcept {
    assert(light::IsValidMask(mask));
    assert(animation::IsValidEasing(easing));

    bytes[0] = std::to_underlying(mask);
    EncodeLightState(bytes.subspan<1, kLightStateLength>(), to);
    WriteUint32LE(bytes, kDurationOffset, duration);
    bytes[kEasingOffset] = std::to_underlying(easing);
  }

  [[nodiscard]] static constexpr std::optional<LightFadeTo>
  Decode(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != kPayloadLength) {
      return std::nullopt;
    }

    const auto mask{static_cast<light::Parameter>(bytes[0])};
    const auto easing{static_cast<animation::Easing>(bytes[kEasingOffset])};

    if (!light::IsValidMask(mask) || !animation::IsValidEasing(easing)) {
      return std::nullopt;
    }

    return LightFadeTo{
        .mask = mask,
        .to = DecodeLightState(bytes.subspan<1, kLightStateLength>()),
        .duration = ReadUint32LE(bytes, kDurationOffset),
        .easing = easing,
    };
  }

  constexpr bool operator==(const LightFadeTo &) const = default;
};

struct LightFadeFromTo {
  static constexpr auto kCommandId{CommandId::LIGHT_FADE_FROM_TO};
  static constexpr std::size_t kPayloadLength{LightFadeTo::kPayloadLength +
                                              kLightStateLength};

  using Payload = std::array<std::uint8_t, kPayloadLength>;

  light::Parameter mask{};
  light::State from{};
  light::State to{};
  animation::Duration duration{};
  animation::Easing easing{};

  constexpr void
  Encode(std::span<std::uint8_t, kPayloadLength> bytes) const noexcept {
    const LightFadeTo prefix{
        .mask = mask,
        .to = to,
        .duration = duration,
        .easing = easing,
    };

    prefix.Encode(bytes.first<LightFadeTo::kPayloadLength>());
    EncodeLightState(bytes.last<kLightStateLength>(), from);
  }

  [[nodiscard]] static constexpr std::optional<LightFadeFromTo>
  Decode(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() != kPayloadLength) {
      return std::nullopt;
    }

    const auto prefix{
        LightFadeTo::Decode(bytes.first<LightFadeTo::kPayloadLength>())};

    if (!prefix) {
      return std::nullopt;
    }

    return LightFadeFromTo{
        .mask = prefix->mask,
        .from = DecodeLightState(bytes.last<kLightStateLength>()),
        .to = prefix->to,
        .duration = prefix->duration,
        .easing = prefix->easing,
    };
  }

  constexpr bool operator==(const LightFadeFromTo &) const = default;
};

} // namespace protocol
