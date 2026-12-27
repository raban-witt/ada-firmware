#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "protocol/header.hpp"

namespace protocol {

struct Ping {
  static constexpr auto kCommandId{CommandId::Ping};
  static constexpr std::size_t kMaxPayloadLength{0};
  using Payload = std::array<std::uint8_t, kMaxPayloadLength>;

  [[nodiscard]] constexpr std::size_t Encode(
    std::span<std::uint8_t>
  ) const noexcept {
    return 0;
  }

  [[nodiscard]] static constexpr std::optional<Ping> Decode(
    std::span<const std::uint8_t> bytes
  ) noexcept {
    if (!bytes.empty()) {
      return std::nullopt;
    }
    return Ping{};
  }

  constexpr bool operator==(const Ping&) const = default;
};

}  // namespace protocol
