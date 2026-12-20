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
  static constexpr std::size_t kPayloadLength{0};
  using Payload = std::array<std::uint8_t, kPayloadLength>;

  constexpr void Encode(
    std::span<std::uint8_t, kPayloadLength>
  ) const noexcept {}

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

static_assert(Ping::Decode({}) == Ping{});
static_assert(!Ping::Decode(std::array<std::uint8_t, 1>{0}));

}  // namespace protocol
