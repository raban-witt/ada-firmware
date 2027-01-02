#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "protocol/header.hpp"

namespace protocol {

struct Ping {
  static constexpr auto kCommandId{CommandId::Ping};

  constexpr bool operator==(const Ping&) const = default;

  [[nodiscard]] constexpr std::optional<std::size_t> Encode(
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
};

}  // namespace protocol
