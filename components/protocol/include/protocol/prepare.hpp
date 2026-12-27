#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "light/update.hpp"
#include "protocol/cue_key.hpp"
#include "protocol/fixed_light_update.hpp"
#include "protocol/header.hpp"

namespace protocol {

struct Prepare {
  CueKey key{};
  light::Update update{};

  static constexpr auto kCommandId{CommandId::Prepare};
  static constexpr std::size_t kPayloadLength{
    CueKey::kLength + fixed::kLightUpdateLength
  };

  constexpr bool operator==(const Prepare&) const = default;

  constexpr void Encode(
    std::span<std::uint8_t, kPayloadLength> bytes
  ) const noexcept {
    EncodeCueKey(bytes.first<CueKey::kLength>(), key);
    fixed::EncodeLightUpdate(bytes.last<fixed::kLightUpdateLength>(), update);
  }

  [[nodiscard]] static constexpr std::optional<Prepare> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    if (bytes.size() != kPayloadLength) {
      return std::nullopt;
    }

    const auto key{DecodeCueKey(bytes.first<CueKey::kLength>())};

    if (!key) {
      return std::nullopt;
    }

    const auto update{
      fixed::DecodeLightUpdate(bytes.last<fixed::kLightUpdateLength>())
    };

    if (!update) {
      return std::nullopt;
    }

    return Prepare{*key, *update};
  }
};

}  // namespace protocol
