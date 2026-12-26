#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "protocol/cue_key.hpp"
#include "protocol/header.hpp"

namespace protocol {

struct Go {
  static constexpr auto kCommandId{CommandId::Go};
  static constexpr std::size_t kPayloadLength{CueKey::kLength};

  CueKey key{};

  constexpr void Encode(
    std::span<std::uint8_t, kPayloadLength> bytes
  ) const noexcept {
    EncodeCueKey(bytes, key);
  }

  [[nodiscard]] static constexpr std::optional<Go> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    if (bytes.size() != kPayloadLength) {
      return std::nullopt;
    }
    const auto key{DecodeCueKey(bytes.first<CueKey::kLength>())};
    if (!key) {
      return std::nullopt;
    }
    return Go{*key};
  }

  constexpr bool operator==(const Go&) const = default;
};

}  // namespace protocol
