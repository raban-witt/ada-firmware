#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "light/update.hpp"
#include "protocol/cue_key.hpp"
#include "protocol/header.hpp"
#include "protocol/light_update.hpp"

namespace protocol {

struct Prepare {
  CueKey key{};
  light::Update update{};

  static constexpr auto kCommandId{CommandId::Prepare};
  static constexpr std::size_t kPayloadLength{
    CueKey::kLength + kLightUpdateLength
  };

  constexpr bool operator==(const Prepare&) const = default;

  constexpr void Encode(
    std::span<std::uint8_t, kPayloadLength> bytes
  ) const noexcept {
    EncodeCueKey(bytes.first<CueKey::kLength>(), key);
    EncodeLightUpdate(bytes.last<kLightUpdateLength>(), update);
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

    const auto update{DecodeLightUpdate(bytes.last<kLightUpdateLength>())};

    if (!update) {
      return std::nullopt;
    }

    return Prepare{*key, *update};
  }
};

}  // namespace protocol
