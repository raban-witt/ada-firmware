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

  CueKey key{};

  constexpr bool operator==(const Go&) const = default;

  [[nodiscard]] constexpr std::optional<std::size_t> Encode(
    std::span<std::uint8_t> bytes
  ) const noexcept {
    return key.Encode(bytes);
  }

  [[nodiscard]] static constexpr std::optional<Go> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    const auto key{CueKey::Decode(bytes)};

    if (!key) {
      return std::nullopt;
    }

    return Go{*key};
  }
};

}  // namespace protocol
