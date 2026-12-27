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
  static constexpr std::size_t kMaxPayloadLength{CueKey::kLength};

  CueKey key{};

  [[nodiscard]] constexpr std::size_t Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    if (!IsValid(key) || bytes.size() < CueKey::kLength) {
      return 0;
    }
    EncodeCueKey(bytes.first<CueKey::kLength>(), key);
    return CueKey::kLength;
  }

  [[nodiscard]] static constexpr std::optional<Go> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    if (bytes.size() != kMaxPayloadLength) {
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
